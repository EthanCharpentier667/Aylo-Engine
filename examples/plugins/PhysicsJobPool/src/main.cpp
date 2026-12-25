/*
** EPITECH PROJECT, 2026
** aylo
** File description:
** main
*/

// Measures whether the rooms of a server should share a pool of threads to step their physics, or keep stepping each
// on its own thread as the physics plugin does (JobSystemSingleThreaded). Every room is a Jolt world of its own, ticked
// flat out by a thread of its own, as on the server; with the pool, Jolt splits each step in jobs that the pool's
// threads and the room's own thread run.
//
// Two scenes: "arena", spheres bouncing between walls that hardly ever touch, as the bullets of PhysicsBenchmark, and
// "piles", stacks of boxes that rest on each other, where the solver has the most to do. For each, it prints the median
// and 99th percentile step of a room, and how many steps the whole machine does per second, all rooms together: a pool
// that only makes a room faster by taking the cores of the others does not raise that number.
// Build in release mode: xmake f -m release --PhysicsJobPool=y && xmake run PhysicsJobPool
//
// The pool is one written here (SharedPool), because Jolt's own is not made to be shared: its queue holds 1024 jobs, a
// job leaves it once every thread went past it, and a thread that finds it full waits. With 8 rooms, every thread ends
// up waiting for a place, for ever.
//
// Options: --steps N measured steps per run (300), --runs N (5), --threads N of the pool (the cores but one),
// --jolt-pool measures Jolt's own pool instead, which may never end.

#include <Jolt/Jolt.h>  // IWYU pragma: keep
// Jolt.h goes first.
#include <Jolt/Core/Color.h>
#include <Jolt/Core/Core.h>
#include <Jolt/Core/Factory.h>
#include <Jolt/Core/JobSystem.h>
#include <Jolt/Core/JobSystemSingleThreaded.h>
#include <Jolt/Core/JobSystemThreadPool.h>
#include <Jolt/Core/JobSystemWithBarrier.h>
#include <Jolt/Core/Memory.h>
#include <Jolt/Core/Reference.h>
#include <Jolt/Core/TempAllocator.h>
#include <Jolt/Math/Quat.h>
#include <Jolt/Math/Real.h>
#include <Jolt/Math/Vec3.h>
#include <Jolt/Physics/Body/BodyCreationSettings.h>
#include <Jolt/Physics/Body/BodyInterface.h>
#include <Jolt/Physics/Body/MotionType.h>
#include <Jolt/Physics/Collision/BroadPhase/BroadPhaseLayer.h>
#include <Jolt/Physics/Collision/ObjectLayer.h>
#include <Jolt/Physics/Collision/Shape/BoxShape.h>
#include <Jolt/Physics/Collision/Shape/SphereShape.h>
#include <Jolt/Physics/EActivation.h>
#include <Jolt/Physics/EPhysicsUpdateError.h>
#include <Jolt/Physics/PhysicsSettings.h>
#include <Jolt/Physics/PhysicsSystem.h>
#include <Jolt/RegisterTypes.h>

#include <algorithm>
#include <charconv>
#include <chrono>
#include <cmath>
#include <condition_variable>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <exception>
#include <format>
#include <iostream>
#include <latch>
#include <memory>
#include <mutex>
#include <random>
#include <ratio>
#include <span>
#include <string_view>
#include <thread>
#include <vector>

using Clock = std::chrono::steady_clock;

namespace {
constexpr float kDelta = 1.0F / 60.0F;
constexpr std::uint32_t kWarmup = 60;
constexpr JPH::ObjectLayer kStatic = 0;
constexpr JPH::ObjectLayer kMoving = 1;

// Two layers: what never moves, and the rest.
class Layers final : public JPH::BroadPhaseLayerInterface {
  public:
    [[nodiscard]] JPH::uint GetNumBroadPhaseLayers() const override { return 2; }
    [[nodiscard]] JPH::BroadPhaseLayer GetBroadPhaseLayer(JPH::ObjectLayer layer) const override {
        return JPH::BroadPhaseLayer{static_cast<JPH::BroadPhaseLayer::Type>(layer)};
    }
    [[nodiscard]] const char* GetBroadPhaseLayerName(JPH::BroadPhaseLayer /*layer*/) const override { return "layer"; }
};
class LayerVersusBroadPhase final : public JPH::ObjectVsBroadPhaseLayerFilter {
  public:
    [[nodiscard]] bool ShouldCollide(JPH::ObjectLayer layer, JPH::BroadPhaseLayer other) const override {
        return layer == kMoving || other.GetValue() == static_cast<JPH::BroadPhaseLayer::Type>(kMoving);
    }
};
class LayerPairs final : public JPH::ObjectLayerPairFilter {
  public:
    [[nodiscard]] bool ShouldCollide(JPH::ObjectLayer first, JPH::ObjectLayer second) const override {
        return first == kMoving || second == kMoving;
    }
};

// A pool of threads several worlds step on at once: a queue without a limit, behind a lock.
class SharedPool final : public JPH::JobSystemWithBarrier {
  public:
    SharedPool(JPH::uint barriers, std::uint32_t threads) : JobSystemWithBarrier{barriers} {
        for (std::uint32_t index = 0; index < threads; ++index) {
            _threads.emplace_back([this] { work(); });
        }
    }
    ~SharedPool() override {
        {
            const std::scoped_lock lock{_mutex};
            _stopped = true;
        }
        _wake.notify_all();
        for (std::thread& thread : _threads) {
            thread.join();
        }
    }
    SharedPool(const SharedPool&) = delete;
    SharedPool& operator=(const SharedPool&) = delete;
    SharedPool(SharedPool&&) = delete;
    SharedPool& operator=(SharedPool&&) = delete;

    [[nodiscard]] int GetMaxConcurrency() const override { return static_cast<int>(_threads.size()) + 1; }
    JobHandle CreateJob(const char* name, JPH::ColorArg color, const JobFunction& function,
                        JPH::uint32 dependencies) override {
        // NOLINTNEXTLINE(cppcoreguidelines-owning-memory): Jolt counts the references, FreeJob() ends it.
        Job* const job = new Job{name, color, this, function, dependencies};
        JobHandle handle{job};  // before it is queued: it may end at once
        if (dependencies == 0) {
            QueueJob(job);
        }
        return handle;
    }

  protected:
    void QueueJob(Job* job) override { QueueJobs(&job, 1); }
    void QueueJobs(Job** jobs, JPH::uint count) override {
        {
            const std::scoped_lock lock{_mutex};
            for (Job* const job : std::span{jobs, count}) {
                job->AddRef();
                _queue.push_back(job);
            }
        }
        if (count == 1) {
            _wake.notify_one();
        } else {
            _wake.notify_all();
        }
    }
    // NOLINTNEXTLINE(cppcoreguidelines-owning-memory): see CreateJob().
    void FreeJob(Job* job) override { delete job; }

  private:
    // A thread of the pool: runs the jobs in the order they came. One that the room's own thread ran does nothing.
    void work() {
        while (true) {
            Job* job = nullptr;
            {
                std::unique_lock lock{_mutex};
                _wake.wait(lock, [this] { return _stopped || !_queue.empty(); });
                if (_queue.empty()) {
                    return;
                }
                job = _queue.front();
                _queue.pop_front();
            }
            job->Execute();
            job->Release();
        }
    }

    std::mutex _mutex;
    std::condition_variable _wake;
    std::deque<Job*> _queue;
    bool _stopped = false;
    std::vector<std::thread> _threads;
};

enum class Scene : std::uint8_t { kArena, kPiles };

struct Scenario {
    Scene scene;
    std::uint32_t bodies;
    std::uint32_t rooms;
};

struct Options {
    std::uint32_t steps = 300;
    std::uint32_t runs = 5;
    std::uint32_t threads = std::max(2U, std::thread::hardware_concurrency()) - 1U;
    bool joltPool = false;
};

// One room's world.
class Room {
  public:
    Room(Scene scene, std::uint32_t bodies, std::uint32_t seed)
        : _scratch{std::size_t{16U + (bodies / 128U)} * 1024U * 1024U} {
        _system.Init(bodies + 8, 0, std::max(1024U, bodies * 8), std::max(1024U, bodies * 6), _layers, _versus, _pairs);
        _system.SetGravity(scene == Scene::kPiles ? JPH::Vec3{0.0F, -9.81F, 0.0F} : JPH::Vec3::sZero());
        if (scene == Scene::kPiles) {
            addPiles(bodies);
        } else {
            addArena(bodies, seed);
        }
        _system.OptimizeBroadPhase();
    }

    // One step, its jobs run by `jobs`.
    void step(JPH::JobSystem& jobs) {
        _dropped = _system.Update(kDelta, 1, &_scratch, &jobs) != JPH::EPhysicsUpdateError::None || _dropped;
    }
    [[nodiscard]] bool hasDroppedContacts() const noexcept { return _dropped; }

  private:
    void addWall(const JPH::Vec3& half, const JPH::RVec3& at) {
        JPH::BodyCreationSettings wall{new JPH::BoxShape{half}, at, JPH::Quat::sIdentity(), JPH::EMotionType::Static,
                                       kStatic};
        wall.mRestitution = 1.0F;
        wall.mFriction = 0.0F;
        _system.GetBodyInterface().CreateAndAddBody(wall, JPH::EActivation::DontActivate);
    }

    // Small balls flying in a closed box, a cubic metre and more each: few touch at once.
    void addArena(std::uint32_t bodies, std::uint32_t seed) {
        const float side = std::cbrt(static_cast<float>(bodies)) * 1.5F;
        for (const float sign : {-1.0F, 1.0F}) {
            addWall({1.0F, side, side}, {sign * (side + 1.0F), 0.0F, 0.0F});
            addWall({side, 1.0F, side}, {0.0F, sign * (side + 1.0F), 0.0F});
            addWall({side, side, 1.0F}, {0.0F, 0.0F, sign * (side + 1.0F)});
        }
        std::mt19937 random{seed};
        std::uniform_real_distribution<float> place{-0.95F, 0.95F};
        const JPH::RefConst<JPH::Shape> ball = new JPH::SphereShape{0.125F};
        for (std::uint32_t index = 0; index < bodies; ++index) {
            JPH::BodyCreationSettings settings{ball, JPH::RVec3{place(random), place(random), place(random)} * side,
                                               JPH::Quat::sIdentity(), JPH::EMotionType::Dynamic, kMoving};
            settings.mLinearVelocity = JPH::Vec3{place(random), place(random), place(random)} * 12.0F;
            settings.mLinearDamping = 0.0F;
            settings.mRestitution = 1.0F;
            settings.mFriction = 0.0F;
            _system.GetBodyInterface().CreateAndAddBody(settings, JPH::EActivation::Activate);
        }
    }

    // Towers of ten boxes, side by side on a floor. They never sleep, or the measure would be of nothing.
    void addPiles(std::uint32_t bodies) {
        constexpr std::uint32_t kHeight = 10;
        const std::uint32_t towers = (bodies + kHeight - 1) / kHeight;
        const auto row = static_cast<std::uint32_t>(std::ceil(std::sqrt(static_cast<float>(towers))));
        const float half = static_cast<float>(row) * 1.5F;
        addWall({half + 5.0F, 1.0F, half + 5.0F}, {half, -1.0F, half});
        const JPH::RefConst<JPH::Shape> box = new JPH::BoxShape{JPH::Vec3::sReplicate(0.5F)};
        for (std::uint32_t index = 0; index < bodies; ++index) {
            const std::uint32_t tower = index / kHeight;
            const std::uint32_t line = tower / row;
            const auto level = static_cast<float>(index % kHeight);
            // Every other box a little aside, so that the towers lean and the solver works.
            const float aside = index % 2 == 0 ? 0.1F : -0.1F;
            const JPH::RVec3 at{(static_cast<float>(tower % row) * 3.0F) + aside, 0.5F + level,
                                static_cast<float>(line) * 3.0F};
            JPH::BodyCreationSettings settings{box, at, JPH::Quat::sIdentity(), JPH::EMotionType::Dynamic, kMoving};
            settings.mAllowSleeping = false;
            _system.GetBodyInterface().CreateAndAddBody(settings, JPH::EActivation::Activate);
        }
    }

    Layers _layers;
    LayerVersusBroadPhase _versus;
    LayerPairs _pairs;
    JPH::TempAllocatorImpl _scratch;
    JPH::PhysicsSystem _system;  // Points to the ones above.
    bool _dropped = false;
};

// What a run measured.
struct Measure {
    double stepMs = 0.0;          // Median step, over the rooms.
    double slowStepMs = 0.0;      // 99th percentile.
    double stepsPerSecond = 0.0;  // Of all the rooms together.
    bool dropped = false;
};

// The value below which a fraction of the values lie, from 0 (the smallest) to 1 (the largest).
double percentileOf(std::vector<double> values, double fraction) {
    std::ranges::sort(values);
    return values.at(static_cast<std::size_t>(std::lround(fraction * static_cast<double>(values.size() - 1))));
}

// Steps every room of a scenario at once, each on its thread; their jobs go to `pool`, or stay on that thread.
Measure run(const Scenario& scenario, const Options& options, JPH::JobSystem* pool, std::uint32_t seed) {
    std::vector<std::unique_ptr<Room>> rooms;
    rooms.reserve(scenario.rooms);
    for (std::uint32_t room = 0; room < scenario.rooms; ++room) {
        rooms.push_back(std::make_unique<Room>(scenario.scene, scenario.bodies, seed + room));
    }
    std::vector<std::vector<double>> stepsMs(scenario.rooms);
    std::latch ready{static_cast<std::ptrdiff_t>(scenario.rooms) + 1};
    std::vector<std::thread> threads;
    threads.reserve(scenario.rooms);
    for (std::uint32_t index = 0; index < scenario.rooms; ++index) {
        threads.emplace_back([&, index] {
            JPH::JobSystemSingleThreaded own{JPH::cMaxPhysicsJobs};
            JPH::JobSystem& jobs = pool != nullptr ? *pool : own;
            Room& room = *rooms.at(index);
            for (std::uint32_t step = 0; step < kWarmup; ++step) {
                room.step(jobs);
            }
            ready.arrive_and_wait();
            for (std::uint32_t step = 0; step < options.steps; ++step) {
                const Clock::time_point start = Clock::now();
                room.step(jobs);
                stepsMs.at(index).push_back(std::chrono::duration<double, std::milli>{Clock::now() - start}.count());
            }
        });
    }
    ready.arrive_and_wait();
    const Clock::time_point start = Clock::now();
    for (std::thread& thread : threads) {
        thread.join();
    }
    const double seconds = std::chrono::duration<double>{Clock::now() - start}.count();
    std::vector<double> all;
    for (const std::vector<double>& room : stepsMs) {
        all.insert(all.end(), room.begin(), room.end());
    }
    return Measure{.stepMs = percentileOf(all, 0.5),
                   .slowStepMs = percentileOf(all, 0.99),
                   .stepsPerSecond = static_cast<double>(all.size()) / seconds,
                   .dropped = std::ranges::any_of(rooms, [](const auto& room) { return room->hasDroppedContacts(); })};
}

// The median of several runs of a scenario.
Measure measure(const Scenario& scenario, const Options& options, JPH::JobSystem* pool) {
    std::vector<double> steps;
    std::vector<double> slow;
    std::vector<double> throughput;
    bool dropped = false;
    for (std::uint32_t index = 0; index < options.runs; ++index) {
        const Measure one = run(scenario, options, pool, index * 1000U);
        steps.push_back(one.stepMs);
        slow.push_back(one.slowStepMs);
        throughput.push_back(one.stepsPerSecond);
        dropped = dropped || one.dropped;
    }
    return Measure{.stepMs = percentileOf(steps, 0.5),
                   .slowStepMs = percentileOf(slow, 0.5),
                   .stepsPerSecond = percentileOf(throughput, 0.5),
                   .dropped = dropped};
}

void benchmark(const Scenario& scenario, const Options& options, JPH::JobSystem& pool) {
    const Measure alone = measure(scenario, options, nullptr);
    const Measure shared = measure(scenario, options, &pool);
    std::cout << std::format(
                     "| {:<5} | {:>6} | {:>5} | {:>9.3f} | {:>9.3f} | {:>9.3f} | {:>9.3f} | {:>9.0f} | {:>9.0f} | "
                     "{:>5.2f} |{}\n",
                     scenario.scene == Scene::kArena ? "arena" : "piles", scenario.bodies, scenario.rooms, alone.stepMs,
                     shared.stepMs, alone.slowStepMs, shared.slowStepMs, alone.stepsPerSecond, shared.stepsPerSecond,
                     shared.stepsPerSecond / alone.stepsPerSecond,
                     alone.dropped || shared.dropped ? " contacts dropped" : "")
              << std::flush;
}

// Reads the number after an option; keeps `value` when it is not a positive one.
void readCount(std::string_view text, std::uint32_t& value) {
    std::uint32_t parsed = 0;
    std::from_chars(std::to_address(text.begin()), std::to_address(text.end()), parsed);
    value = parsed > 0 ? parsed : value;
}

Options readOptions(std::span<char*> arguments) {
    Options options;
    std::string_view previous;
    for (const char* const argument : arguments) {
        if (previous == "--steps") {
            readCount(argument, options.steps);
        } else if (previous == "--runs") {
            readCount(argument, options.runs);
        } else if (previous == "--threads") {
            readCount(argument, options.threads);
        }
        options.joltPool = options.joltPool || std::string_view{argument} == "--jolt-pool";
        previous = argument;
    }
    return options;
}

void runAll(const Options& options) {
#ifdef NDEBUG
    constexpr std::string_view kBuild = "release";
#else
    constexpr std::string_view kBuild = "debug: build in release mode for meaningful numbers";
#endif
    constexpr std::uint32_t kMostRooms = 8;
    std::cout << std::format(
        "Job pool: {} steps after {} of warm-up, median of {} runs, {} hardware threads, a pool "
        "of {}, {} build.\n\n",
        options.steps, kWarmup, options.runs, std::thread::hardware_concurrency(), options.threads, kBuild);
    std::cout << "|       |        |       | step (ms)            || p99 (ms)             || steps/s, all rooms   ||  "
                 "     |\n"
              << "| scene | bodies | rooms | alone     | pool      | alone     | pool      | alone     | pool      | "
                 "ratio |\n"
              << "|:------|-------:|------:|----------:|----------:|----------:|----------:|----------:|----------:|"
                 "------:|\n";
    std::unique_ptr<JPH::JobSystem> pool;
    if (options.joltPool) {
        pool = std::make_unique<JPH::JobSystemThreadPool>(JPH::cMaxPhysicsJobs * kMostRooms,
                                                          JPH::cMaxPhysicsBarriers * kMostRooms,
                                                          static_cast<int>(options.threads));
    } else {
        pool = std::make_unique<SharedPool>(JPH::cMaxPhysicsBarriers * kMostRooms, options.threads);
    }
    for (const Scene scene : {Scene::kArena, Scene::kPiles}) {
        for (const std::uint32_t bodies : {100U, 1000U, 5000U}) {
            for (const std::uint32_t rooms : {1U, 4U, kMostRooms}) {
                benchmark(Scenario{.scene = scene, .bodies = bodies, .rooms = rooms}, options, *pool);
            }
        }
    }
}
}  // namespace

int main(int argc, char** argv) {
    try {
        JPH::RegisterDefaultAllocator();
        const auto factory = std::make_unique<JPH::Factory>();
        JPH::Factory::sInstance = factory.get();
        JPH::RegisterTypes();
        runAll(readOptions(std::span{argv, static_cast<std::size_t>(argc)}));
        JPH::UnregisterTypes();
        JPH::Factory::sInstance = nullptr;
        return 0;
    } catch (const std::exception& error) {
        std::cerr << "PhysicsJobPool: " << error.what() << '\n';
    } catch (...) {
        std::cerr << "PhysicsJobPool: unknown error\n";
    }
    return 1;
}
