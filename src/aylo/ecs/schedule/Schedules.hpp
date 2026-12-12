/*
** EPITECH PROJECT, 2026
** aylo
** File description:
** Schedules
*/

#pragma once

#include <array>
#include <memory>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "aylo/ecs/Export.hpp"
#include "aylo/ecs/schedule/FrameClock.hpp"
#include "aylo/ecs/schedule/Phase.hpp"
#include "aylo/ecs/schedule/RunMode.hpp"
#include "aylo/ecs/schedule/Schedule.hpp"
#include "aylo/ecs/system/System.hpp"
#include "aylo/ecs/world/World.hpp"

namespace aylo::ecs {
/// @brief A world's schedules, one per phase, and the frame that runs them.
///
/// @details runFrame() runs Startup on the first frame, then PreUpdate, FixedUpdate as many times as the frame clock
/// says (zero or more), Update, PostUpdate and Render, each schedule followed by its commands. It also moves the event
/// queues forward with the phase that writes them: a queue written by a FixedUpdate system after each fixed tick, so
/// its events are readable for two fixed ticks; every other queue at the end of the frame, for two frames. The clock
/// (FrameClock) is installed by the time plugin; without one, FixedUpdate never runs. System names are unique across
/// every schedule. It keeps a pointer to the world: the world must outlive it.
/// @code
/// aylo::ecs::Schedules schedules{world, aylo::ecs::RunMode::kStandalone};
/// schedules.addSystem(aylo::ecs::Phase::kFixedUpdate, "aylo.movement", &movement);
/// schedules.addSystem(aylo::ecs::Phase::kFixedUpdate, "aylo.collision", &detect).after("aylo.movement");
/// schedules.setClock(std::move(clock));
/// schedules.runFrame();
/// @endcode
class AYLO_ECS_API Schedules {
  public:
    /// @param world The world the systems run on; it must outlive the schedules.
    /// @param mode What this process runs: it decides which systems run, from their side.
    Schedules(World& world, RunMode mode);
    ~Schedules() = default;
    Schedules(const Schedules& other) = delete;
    Schedules& operator=(const Schedules& other) = delete;
    Schedules(Schedules&& other) noexcept = default;
    Schedules& operator=(Schedules&& other) noexcept = default;

    /// @return What this process runs.
    [[nodiscard]] RunMode getRunMode() const noexcept;

    /// @return The schedule of a phase.
    [[nodiscard]] const Schedule& getSchedule(Phase phase) const noexcept;

    /// @return The names of the phase's systems, in the order they run, as of the last build of its schedule.
    [[nodiscard]] std::vector<std::string_view> getOrder(Phase phase) const;

    /// @return The frame clock, or nullptr if none is installed.
    [[nodiscard]] FrameClock* getClock() const noexcept;

    /// @brief Installs the frame clock, replacing the previous one.
    void setClock(std::unique_ptr<FrameClock> clock) noexcept;

    /// @return Whether the simulation is paused (setPaused()).
    [[nodiscard]] bool isPaused() const noexcept;

    /// @brief Pauses or resumes the simulation, for a tool (an editor) that freezes the game to look at it.
    /// @details While paused, a frame runs Startup (on the first frame), PreUpdate, PostUpdate and Render, but neither
    /// FixedUpdate nor Update: the events still come in, what follows the gameplay (the global transforms, the
    /// animations, the particles) and the drawing still run, the gameplay does not move. The clock still measures the
    /// frames, so Time::delta keeps its value and the fixed ticks of a paused frame are dropped, not caught up later.
    /// A game's own pause menu is gameplay, not this: its systems would stop with the rest.
    void setPaused(bool paused) noexcept;

    /// @brief While paused, makes the next frame run as a whole one, with exactly one fixed tick if a clock is
    /// installed: to go forward step by step. Does nothing while the simulation runs.
    void step() noexcept;

    /// @brief Makes a system of a function (or a lambda without captures) and adds it to a phase (System).
    /// @param configs The configurations of its configured parameters (see SystemParam), if any.
    /// @throws exceptions::ScheduleException When a system of any phase already has this name.
    template <typename Function, typename... Configs>
    Schedule::SystemConfig addSystem(Phase phase, std::string name, Function function, Configs... configs);

    /// @brief Adds a system to a phase. Its schedule is built again before it next runs.
    /// @throws exceptions::ScheduleException When a system of any phase already has its name.
    Schedule::SystemConfig addSystem(Phase phase, System system);

    /// @brief Replaces, adds and removes the systems of one phase in one step (Schedule::replaceSystems()): all or
    /// nothing for that phase.
    /// @throws exceptions::ScheduleException As Schedule::replaceSystems(), and when a system put here has the name of
    /// a system of another phase.
    void replaceSystems(Phase phase, std::vector<Schedule::SystemSpec> systems, std::span<const std::string> removed);

    /// @brief Declares @p group in every phase (Schedule::declareGroup()). Adding or replacing a system that has a
    /// group does it.
    void declareGroup(const std::string& group);

    /// @brief Builds every schedule (Schedule::build()).
    /// @throws exceptions::ScheduleException When a schedule cannot be built.
    void build();

    /// @brief Runs one phase's schedule (Schedule::run()); neither the clock nor the event queues are touched.
    /// @param simulates Whether the frame simulates (Schedule::run()).
    /// @throws exceptions::ScheduleException When the schedule cannot be built.
    void run(Phase phase, bool simulates = true);

    /// @return Whether FixedUpdate has a predicted system (System::setPredicted()).
    [[nodiscard]] bool hasPredicted() const noexcept;

    /// @brief On a client, runs the predicted systems of FixedUpdate once (Schedule::runPredicted()): the replication
    /// calls it for each input it predicts or replays. Does nothing on a server or in a standalone world.
    /// @throws exceptions::ScheduleException When FixedUpdate cannot be built.
    void runPredicted();

    /// @brief Runs a whole frame: Startup on the first frame only, PreUpdate, FixedUpdate once per fixed tick the
    /// clock gives, Update, PostUpdate, then Render, each followed by its commands. While paused, FixedUpdate and
    /// Update are left out, but for a step (setPaused(), step()).
    /// @details Builds the schedules that changed first, so a bad schedule throws before the frame starts. Calls the
    /// clock's startFrame() first, finishFixedTick() after each FixedUpdate, startUpdate() before Update. Moves the
    /// queues of the events written in FixedUpdate forward after each fixed tick, and every other queue at the end of
    /// the frame (Events::update()).
    /// @throws exceptions::ScheduleException When a schedule cannot be built.
    void runFrame();

  private:
    /// @brief Tells every phase but @p phase that it has a system named @p name (Schedule::declareElsewhere()).
    void declareElsewhere(Phase phase, const std::string& name);

    /// @return The schedule of a phase.
    [[nodiscard]] Schedule& at(Phase phase) noexcept;

    /// @brief Builds every schedule that changed since its last build.
    void buildChanged();

    /// @brief Moves the queues of the events written in FixedUpdate forward: after each fixed tick.
    void updateFixedEvents() noexcept;

    /// @brief Moves every other queue forward: at the end of the frame.
    void updateFrameEvents() noexcept;

    /// @brief Applies the changes the state machines were asked for (States): runs StateTransition once with the
    /// exit pass, then once with the enter pass, each with its commands applied. Does nothing when none changes.
    void runStateTransitions();

    World* _world;                                 ///< The world the systems run on.
    RunMode _mode;                                 ///< What this process runs.
    std::array<Schedule, kPhaseCount> _schedules;  ///< One schedule per phase, in phase order.
    std::unique_ptr<FrameClock> _clock;            ///< Decides the fixed ticks of each frame; may be null.
    bool _started{false};                          ///< Whether runFrame() has run Startup.
    bool _paused{false};                           ///< Whether FixedUpdate and Update are left out (setPaused()).
    bool _stepRequested{false};                    ///< Whether the next paused frame runs whole (step()).
};
}  // namespace aylo::ecs

#include "Schedules.tpp"
