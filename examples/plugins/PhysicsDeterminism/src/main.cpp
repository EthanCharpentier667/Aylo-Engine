/*
** EPITECH PROJECT, 2026
** aylo
** File description:
** main
*/

// Measures how often a client's prediction is corrected because its machine does not compute as the server's does.
//
// A client predicts its character with moveAndSlide() and moveAndSlide3D(): it replays its inputs from the server's
// last state, and is corrected when a byte of the result is not the server's (ClientState::reconcile()). With the same
// inputs and the same scene, only floating point can differ: other instructions, another compiler, another C library.
//
//   PhysicsDeterminism record <file>    plays the server: walks characters over ramps, steps and boulders, drops boxes,
//                                       and writes every state to the file
//   PhysicsDeterminism replay <file>    plays a client, on another machine: takes each state of the file, applies the
//                                       same input, and counts the ticks whose result is not the file's next state;
//                                       then steps the boxes by itself and tells when they part from the file's
//
// Both take --name <machine>, for the table a replay prints. The scene and the inputs only use literals and operations
// IEEE 754 rounds the same way everywhere, so every difference comes from the physics.
// .github/workflows/physics-measures.yml runs it between Linux, Windows and macOS.

#include <algorithm>
#include <array>
#include <bit>
#include <cstddef>
#include <cstdint>
#include <exception>
#include <format>
#include <fstream>
#include <glm/ext/vector_float2.hpp>
#include <glm/ext/vector_float3.hpp>
#include <glm/ext/vector_float4.hpp>
#include <glm/geometric.hpp>
#include <iostream>
#include <memory>
#include <span>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

#include "aylo/ecs/app/App.hpp"
#include "aylo/ecs/component/Components.hpp"
#include "aylo/ecs/entity/Entity.hpp"
#include "aylo/ecs/schedule/Phase.hpp"
#include "aylo/ecs/schedule/RunMode.hpp"
#include "aylo/ecs/time/Time.hpp"
#include "plugins/physics/Collider.hpp"
#include "plugins/physics/Collider3D.hpp"
#include "plugins/physics/MoveAndSlide.hpp"
#include "plugins/physics/PhysicsPlugin.hpp"
#include "plugins/physics/PhysicsWorld.hpp"
#include "plugins/physics/QueryFilter.hpp"
#include "plugins/physics/RigidBody.hpp"
#include "plugins/transform/Transform.hpp"
#include "plugins/transform/TransformPlugin.hpp"

using namespace aylo::ecs;
using namespace aylo::plugins::physics;
using aylo::plugins::transform::Transform2D;
using aylo::plugins::transform::Transform3D;

namespace {
constexpr std::uint32_t kWalkers = 8;       // Characters of each family.
constexpr std::uint32_t kWalkTicks = 3600;  // One minute each.
constexpr std::uint32_t kBoxes = 150;
constexpr std::uint32_t kBoxTicks = 600;
constexpr float kTick = 1.0F / 60.0F;
constexpr float kFall = 0.1635F;  // What gravity adds to a speed in a tick, m/s.
constexpr float kJump = 5.0F;
constexpr std::uint32_t kScenery = 1U << 0;

// The state of a 3D character: all that a tick reads and writes.
struct Walker3D {
    glm::vec3 position{0.0F};
    float fallSpeed = 0.0F;
};
// Of a 2D one, in pixels.
struct Walker2D {
    glm::vec2 position{0.0F};
};

// What a machine computed: each character's states, tick after tick, then each tick's boxes.
struct Trace {
    std::vector<Walker3D> walkers3D;
    std::vector<Walker2D> walkers2D;
    std::vector<glm::vec3> boxes;
};

// A tick's input.
struct Input {
    std::uint32_t direction;
    bool jump;
};

// The same numbers on every machine: the standard library's distributions are not.
class Random {
  public:
    explicit Random(std::uint32_t seed) : _state{seed} {}
    std::uint32_t below(std::uint32_t limit) {
        _state ^= _state << 13U;
        _state ^= _state >> 17U;
        _state ^= _state << 5U;
        return (_state >> 8U) % limit;
    }

  private:
    std::uint32_t _state;
};

// A character's inputs: a direction kept for a while, a jump now and then.
std::vector<Input> makeInputs(std::uint32_t character) {
    Random random{0x9E3779B9U + (character * 7919U)};
    std::vector<Input> inputs;
    while (inputs.size() < kWalkTicks) {
        const std::uint32_t direction = random.below(8);
        const std::uint32_t ticks = 20 + random.below(60);
        for (std::uint32_t tick = 0; tick < ticks && inputs.size() < kWalkTicks; ++tick) {
            inputs.push_back(Input{.direction = direction, .jump = random.below(90) == 0});
        }
    }
    return inputs;
}

// The eight directions, 5 m/s and 200 px/s over a tick.
constexpr float kDiagonal = 0.70710677F;
constexpr std::array kDirections{glm::vec2{1.0F, 0.0F},  glm::vec2{kDiagonal, kDiagonal},
                                 glm::vec2{0.0F, 1.0F},  glm::vec2{-kDiagonal, kDiagonal},
                                 glm::vec2{-1.0F, 0.0F}, glm::vec2{-kDiagonal, -kDiagonal},
                                 glm::vec2{0.0F, -1.0F}, glm::vec2{kDiagonal, -kDiagonal}};
constexpr float kStep3D = 0.083333336F;
constexpr float kStep2D = 3.3333333F;

std::unique_ptr<App> makeApp() {
    auto app = std::make_unique<App>(RunMode::kServer);
    app->addPlugin(aylo::plugins::transform::TransformPlugin{});
    app->addPlugin(PhysicsPlugin{});
    app->insertResource(Time{.fixedDelta = kTick});
    return app;
}

Entity place3D(App& app, const glm::vec3& at, const glm::vec4& rotation, const Collider3D& collider) {
    const Entity entity = app.getWorld().spawn();
    app.getWorld().getComponents().add(entity, Transform3D{.position = at, .rotation = rotation});
    app.getWorld().getComponents().add(entity, collider);
    return entity;
}

void place2D(App& app, glm::vec2 at, float rotation, const Collider& collider) {
    const Entity entity = app.getWorld().spawn();
    app.getWorld().getComponents().add(entity, Transform2D{.position = at, .rotation = rotation});
    app.getWorld().getComponents().add(entity, collider);
}

constexpr glm::vec4 kStraight{0.0F, 0.0F, 0.0F, 1.0F};
constexpr glm::vec4 kGentle{0.0F, 0.0F, 0.13052619F, 0.99144486F};  // 15 degrees around Z.
constexpr glm::vec4 kSteep{0.0F, 0.0F, 0.25881905F, 0.96592583F};   // 30 degrees.
constexpr glm::vec4 kWall{0.5F, 0.0F, 0.0F, 0.8660254F};            // 60 degrees around X: too steep to climb.
constexpr glm::vec4 kTurned{0.0F, 0.31730466F, 0.0F, 0.94832366F};  // 37 degrees around Y.

// A closed yard with everything a character meets: slopes, a stair, turned boxes, boulders, pillars.
void buildYard(App& app) {
    const auto box = [&app](const glm::vec3& at, const glm::vec4& rotation, const glm::vec3& size) {
        place3D(app, at, rotation, Collider3D{.shape = Shape3DType::kBox, .size = size, .layer = kScenery});
    };
    box({0.0F, -0.5F, 0.0F}, kStraight, {40.0F, 1.0F, 40.0F});
    for (const float sign : {-1.0F, 1.0F}) {
        box({sign * 20.0F, 5.0F, 0.0F}, kStraight, {1.0F, 12.0F, 40.0F});
        box({0.0F, 5.0F, sign * 20.0F}, kStraight, {40.0F, 12.0F, 1.0F});
    }
    box({-10.0F, 0.0F, -10.0F}, kGentle, {8.0F, 1.0F, 6.0F});
    box({10.0F, 0.5F, -10.0F}, kSteep, {8.0F, 1.0F, 6.0F});
    box({10.0F, 1.0F, 10.0F}, kWall, {6.0F, 1.0F, 6.0F});
    box({0.0F, 1.0F, 8.0F}, kTurned, {3.0F, 2.0F, 3.0F});
    box({-3.0F, 0.75F, -4.0F}, kTurned, {1.5F, 1.5F, 5.0F});
    for (std::uint32_t step = 0; step < 6; ++step) {
        const auto index = static_cast<float>(step);
        box({-12.0F + (index * 0.5F), 0.125F * (index + 1.0F), 10.0F}, kStraight, {0.5F, 0.25F * (index + 1.0F), 5.0F});
    }
    for (const glm::vec3& at :
         {glm::vec3{5.0F, 0.25F, 0.0F}, glm::vec3{-6.0F, 0.5F, 3.0F}, glm::vec3{4.0F, 0.0F, -6.0F}}) {
        place3D(app, at, kStraight, Collider3D{.shape = Shape3DType::kSphere, .radius = 1.5F, .layer = kScenery});
    }
    for (const glm::vec3& at : {glm::vec3{12.0F, 1.0F, 0.0F}, glm::vec3{-14.0F, 1.0F, 0.0F}}) {
        place3D(app, at, kStraight,
                Collider3D{.shape = Shape3DType::kCapsule, .radius = 0.75F, .halfHeight = 1.0F, .layer = kScenery});
    }
    // The 2D room, in pixels: walls, turned blocks and round pillars.
    const auto block = [&app](glm::vec2 at, float rotation, glm::vec2 size) {
        place2D(app, at, rotation, Collider{.shape = ShapeType::kBox, .size = size, .layer = kScenery});
    };
    for (const float sign : {-1.0F, 1.0F}) {
        block({sign * 520.0F, 0.0F}, 0.0F, {40.0F, 1080.0F});
        block({0.0F, sign * 520.0F}, 0.0F, {1080.0F, 40.0F});
    }
    block({-200.0F, -150.0F}, 0.4F, {180.0F, 60.0F});
    block({220.0F, 180.0F}, 1.1F, {200.0F, 50.0F});
    block({120.0F, -260.0F}, 0.0F, {90.0F, 90.0F});
    for (const glm::vec2 at : {glm::vec2{-250.0F, 220.0F}, glm::vec2{300.0F, -100.0F}, glm::vec2{0.0F, 60.0F}}) {
        place2D(app, at, 0.0F, Collider{.shape = ShapeType::kCircle, .radius = 55.0F, .layer = kScenery});
    }
}

// A character's tick, as a game's predicted system: the same code on both sides.
Walker3D walk3D(const PhysicsWorld& world, const Walker3D& before, const Input& input) {
    static const Collider3D kShape{.shape = Shape3DType::kCapsule, .radius = 0.4F, .halfHeight = 0.5F};
    const glm::vec2 across = kDirections.at(input.direction) * kStep3D;
    float speed = before.fallSpeed - kFall;
    if (input.jump) {
        speed = kJump;
    }
    const Slide3DResult moved = moveAndSlide3D(world, kShape, before.position, {across.x, speed * kTick, across.y},
                                               QueryFilter{.mask = kScenery}, Slide3DSettings{.stepHeight = 0.3F});
    return Walker3D{.position = moved.position, .fallSpeed = moved.grounded && speed < 0.0F ? 0.0F : speed};
}

Walker2D walk2D(const PhysicsWorld& world, const Walker2D& before, const Input& input) {
    static const Collider kShape{.shape = ShapeType::kCapsule, .radius = 10.0F, .halfHeight = 14.0F};
    return Walker2D{.position = moveAndSlide(world, kShape, before.position, kDirections.at(input.direction) * kStep2D,
                                             QueryFilter{.mask = kScenery})};
}

// Where character `character` starts: apart from each other, over the floor.
Walker3D start3D(std::uint32_t character) {
    return Walker3D{.position = {-7.0F + (static_cast<float>(character) * 2.0F), 1.5F, 16.0F}};
}
Walker2D start2D(std::uint32_t character) {
    return Walker2D{.position = {-350.0F + (static_cast<float>(character) * 100.0F), 400.0F}};
}

// Boxes dropped in a heap on the yard's floor: their positions, tick after tick.
std::vector<glm::vec3> dropBoxes() {
    const std::unique_ptr<App> app = makeApp();
    buildYard(*app);
    Random random{12345};
    std::vector<Entity> boxes;
    for (std::uint32_t index = 0; index < kBoxes; ++index) {
        const glm::vec3 at{(static_cast<float>(random.below(64)) / 8.0F) - 4.0F,
                           3.0F + (static_cast<float>(index) * 0.5F),
                           (static_cast<float>(random.below(64)) / 8.0F) - 4.0F};
        const Entity box = place3D(*app, at, random.below(2) == 0 ? kTurned : kSteep,
                                   Collider3D{.shape = Shape3DType::kBox, .size = glm::vec3{0.8F}});
        app->getWorld().getComponents().add(box, RigidBody{});
        boxes.push_back(box);
    }
    std::vector<glm::vec3> positions;
    for (std::uint32_t tick = 0; tick < kBoxTicks; ++tick) {
        app->getSchedules().run(Phase::kFixedUpdate);
        for (const Entity box : boxes) {
            positions.push_back(app->getWorld().getComponents().get<Transform3D>(box)->position);
        }
    }
    return positions;
}

// The server's run: every state, each from the one before.
Trace record() {
    Trace trace;
    const std::unique_ptr<App> app = makeApp();
    buildYard(*app);
    app->getSchedules().run(Phase::kFixedUpdate);
    const auto& world = app->getWorld().getResources().require<PhysicsWorld>();
    for (std::uint32_t character = 0; character < kWalkers; ++character) {
        Walker3D walker3D = start3D(character);
        Walker2D walker2D = start2D(character);
        for (const Input& input : makeInputs(character)) {
            walker3D = walk3D(world, walker3D, input);
            walker2D = walk2D(world, walker2D, input);
            trace.walkers3D.push_back(walker3D);
            trace.walkers2D.push_back(walker2D);
        }
    }
    trace.boxes = dropBoxes();
    return trace;
}

// The bytes of a state, which has no padding: what the client compares.
template <typename State>
std::array<std::byte, sizeof(State)> toBytes(const State& state) {
    return std::bit_cast<std::array<std::byte, sizeof(State)>>(state);
}

// How far a client's ticks are from the server's.
struct Corrections {
    std::uint32_t count = 0;  // Ticks with a byte that differs.
    float largest = 0.0F;     // The largest distance between the two results.

    template <typename State>
    void compare(const State& client, const State& server) {
        if (toBytes(client) != toBytes(server)) {
            ++count;
            largest = std::max(largest, glm::distance(client.position, server.position));
        }
    }
};

// Applies each input of a character to the server's state before it, and compares with the server's state after it.
template <typename State, typename Walk>
void replayWalker(std::span<const State> server, State state, std::span<const Input> inputs, const Walk& walk,
                  Corrections& corrections) {
    for (std::size_t tick = 0; tick < inputs.size(); ++tick) {
        const State& expected = server.subspan(tick, 1).front();
        corrections.compare(walk(state, inputs.subspan(tick, 1).front()), expected);
        state = expected;
    }
}

// The client's run over the server's trace, as a row of a table.
void replay(const Trace& server, std::string_view serverName, std::string_view name) {
    const std::unique_ptr<App> app = makeApp();
    buildYard(*app);
    app->getSchedules().run(Phase::kFixedUpdate);
    const auto& world = app->getWorld().getResources().require<PhysicsWorld>();
    Corrections in3D;
    Corrections in2D;
    for (std::uint32_t character = 0; character < kWalkers; ++character) {
        const std::vector<Input> inputs = makeInputs(character);
        const auto first = std::size_t{character} * kWalkTicks;
        replayWalker(
            std::span{server.walkers3D}.subspan(first, kWalkTicks), start3D(character), inputs,
            [&world](const Walker3D& state, const Input& input) { return walk3D(world, state, input); }, in3D);
        replayWalker(
            std::span{server.walkers2D}.subspan(first, kWalkTicks), start2D(character), inputs,
            [&world](const Walker2D& state, const Input& input) { return walk2D(world, state, input); }, in2D);
    }
    const std::vector<glm::vec3> boxes = dropBoxes();
    const auto parted = std::ranges::mismatch(boxes, server.boxes);
    float farthest = 0.0F;
    for (std::size_t index = boxes.size() - kBoxes; index < boxes.size(); ++index) {
        farthest = std::max(farthest, glm::distance(boxes.at(index), server.boxes.at(index)));
    }
    const std::string partedAt =
        parted.in1 == boxes.end() ? "never" : std::format("tick {}", (parted.in1 - boxes.begin()) / kBoxes);
    constexpr std::uint32_t kTicks = kWalkers * kWalkTicks;
    constexpr double kPercent = 100.0;
    std::cout << std::format("| {} | {} | {} ({:.2f} %) | {:.4f} mm | {} ({:.2f} %) | {:.5f} px | {} | {:.3f} m |\n",
                             serverName, name, in3D.count, kPercent * in3D.count / kTicks, in3D.largest * 1000.0F,
                             in2D.count, kPercent * in2D.count / kTicks, in2D.largest, partedAt, farthest);
}

template <typename Value>
void writeAll(std::ofstream& file, const std::vector<Value>& values) {
    const std::span<const std::byte> bytes = std::as_bytes(std::span{values});
    // NOLINTNEXTLINE(cppcoreguidelines-pro-type-reinterpret-cast): a stream writes chars.
    file.write(reinterpret_cast<const char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
}

template <typename Value>
void readAll(std::ifstream& file, std::vector<Value>& values, std::size_t count) {
    values.resize(count);
    const std::span<std::byte> bytes = std::as_writable_bytes(std::span{values});
    // NOLINTNEXTLINE(cppcoreguidelines-pro-type-reinterpret-cast): a stream reads chars.
    file.read(reinterpret_cast<char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
}

// The file is the server's name on a line, then the states as they are in memory: every platform of the engine is
// little-endian.
void save(const std::string& path, std::string_view name, const Trace& trace) {
    std::ofstream file{path, std::ios::binary};
    file << name << '\n';
    writeAll(file, trace.walkers3D);
    writeAll(file, trace.walkers2D);
    writeAll(file, trace.boxes);
    if (!file) {
        throw std::runtime_error{"cannot write " + path};
    }
}

Trace load(const std::string& path, std::string& name) {
    std::ifstream file{path, std::ios::binary};
    std::getline(file, name);
    Trace trace;
    readAll(file, trace.walkers3D, std::size_t{kWalkers} * kWalkTicks);
    readAll(file, trace.walkers2D, std::size_t{kWalkers} * kWalkTicks);
    readAll(file, trace.boxes, std::size_t{kBoxes} * kBoxTicks);
    if (!file) {
        throw std::runtime_error{"cannot read a whole trace from " + path};
    }
    return trace;
}

int run(std::span<char*> arguments) {
    std::vector<std::string_view> words;
    std::string_view name = "this machine";
    for (std::size_t index = 1; index < arguments.size(); ++index) {
        const std::string_view word = arguments.subspan(index, 1).front();
        if (word == "--name" && index + 1 < arguments.size()) {
            name = arguments.subspan(++index, 1).front();
        } else {
            words.push_back(word);
        }
    }
    if (words.size() == 2 && words.front() == "record") {
        save(std::string{words.back()}, name, record());
        return 0;
    }
    if (words.size() == 2 && words.front() == "replay") {
        std::string server;
        const Trace trace = load(std::string{words.back()}, server);
        replay(trace, server, name);
        return 0;
    }
    std::cerr << "usage: PhysicsDeterminism record|replay <file> [--name <machine>]\n";
    return 2;
}
}  // namespace

int main(int argc, char** argv) {
    try {
        return run(std::span{argv, static_cast<std::size_t>(argc)});
    } catch (const std::exception& error) {
        std::cerr << "PhysicsDeterminism: " << error.what() << '\n';
    } catch (...) {
        std::cerr << "PhysicsDeterminism: unknown error\n";
    }
    return 1;
}
