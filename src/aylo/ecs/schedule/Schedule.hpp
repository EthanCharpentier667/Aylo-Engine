/*
** EPITECH PROJECT, 2026
** aylo
** File description:
** Schedule
*/

#pragma once

#include <cstddef>
#include <optional>
#include <set>
#include <span>
#include <string>
#include <string_view>
#include <unordered_map>
#include <unordered_set>
#include <vector>

#include "aylo/ecs/Export.hpp"
#include "aylo/ecs/event/EventInfo.hpp"
#include "aylo/ecs/schedule/DependencyGraph.hpp"
#include "aylo/ecs/schedule/Phase.hpp"
#include "aylo/ecs/schedule/RunMode.hpp"
#include "aylo/ecs/system/Side.hpp"
#include "aylo/ecs/system/System.hpp"
#include "aylo/ecs/system/SystemAccess.hpp"
#include "aylo/ecs/world/World.hpp"

namespace aylo::ecs {
/// @brief The systems of one phase: run in the order their `before` / `after` constraints give, keeping the systems
/// of the process's run mode, then their commands applied.
///
/// @details Systems are sorted topologically; systems with no order between them run by name, so the order never
/// depends on the order systems were added. Building the schedule checks it and throws a ScheduleException naming
/// the systems involved for: a constraint naming a system that is not in the schedule, a cycle of constraints, and two
/// systems touching the same data, one of them writing it, with no order between them. Every system is checked
/// whatever the run mode, so a schedule that builds on the server also builds on clients. Execution is sequential;
/// the systems' access sets are kept for a parallel scheduler later. It keeps a pointer to the world: the world must
/// outlive it. A world's schedules, one per phase, are held by Schedules.
/// @code
/// aylo::ecs::Schedule schedule{world, aylo::ecs::RunMode::kStandalone, aylo::ecs::Phase::kFixedUpdate};
/// schedule.addSystem("aylo.movement", &movement);
/// schedule.addSystem("aylo.collision", &detect).after("aylo.movement");
/// schedule.run();
/// @endcode
class AYLO_ECS_API Schedule {
  public:
    /// @brief Configures a system just added: its order in the schedule and its side, chained.
    class AYLO_ECS_API SystemConfig {
      public:
        /// @param schedule The schedule the system was added to; it must outlive this configuration.
        /// @param index The system's position among the schedule's systems.
        SystemConfig(Schedule& schedule, std::size_t index) noexcept;
        ~SystemConfig() = default;
        SystemConfig(const SystemConfig& other) noexcept = default;
        SystemConfig& operator=(const SystemConfig& other) noexcept = default;
        SystemConfig(SystemConfig&& other) noexcept = default;
        SystemConfig& operator=(SystemConfig&& other) noexcept = default;

        /// @brief Runs the system after the system named `name`, which must be in the same schedule.
        SystemConfig& after(std::string name);

        /// @brief Runs the system before the system named `name`, which must be in the same schedule.
        SystemConfig& before(std::string name);

        /// @brief Sets where the system runs (System::setSide()).
        /// @throws exceptions::ScheduleException When the side is Side::kClient and the system writes a component
        /// that replication overwrites (any ReplicationMode but kNone) or that is Presence::kServerOnly. The side is
        /// left as it was.
        SystemConfig& setSide(Side side);

        /// @brief Runs the system only while @p condition holds (System::setRunCondition()): inState(), or onEnter()
        /// and onExit() for a system of the StateTransition phase.
        SystemConfig& runIf(System::RunCondition condition);

        /// @brief Sets whether the system runs in a frame that does not simulate (System::setRunsWhilePaused()).
        SystemConfig& whilePaused(bool runs);

        /// @brief Sets whether a client also runs the system to predict its player (System::setPredicted()).
        /// @details Checked when the schedule is built (build()): only a server system of FixedUpdate is predicted.
        SystemConfig& predicted(bool predicted);

      private:
        Schedule* _schedule;  ///< The schedule the system was added to.
        std::size_t _index;   ///< The system's position among the schedule's systems.
    };

    /// @brief A system to put in the schedule with its constraints, for replaceSystems().
    struct SystemSpec {
        System system;                    ///< The system.
        std::vector<std::string> after;   ///< Names of the systems it runs after.
        std::vector<std::string> before;  ///< Names of the systems it runs before.
    };

    /// @param world The world the systems run on; it must outlive the schedule.
    /// @param mode What this process runs: it decides which systems run, from their side.
    /// @param phase The phase the schedule runs, for messages.
    Schedule(World& world, RunMode mode, Phase phase) noexcept;
    ~Schedule() = default;
    Schedule(const Schedule& other) = delete;
    Schedule& operator=(const Schedule& other) = delete;
    Schedule(Schedule&& other) noexcept = default;
    Schedule& operator=(Schedule&& other) noexcept = default;

    /// @return What this process runs.
    [[nodiscard]] RunMode getRunMode() const noexcept;

    /// @return The phase the schedule runs.
    [[nodiscard]] Phase getPhase() const noexcept;

    /// @return The names of the systems, in the order they run (every side, whatever the run mode), as of the last
    /// build().
    [[nodiscard]] std::vector<std::string_view> getOrder() const;

    /// @return The events written (EventWriter) by the systems that run in this mode, sorted, as of the last build().
    [[nodiscard]] std::span<const EventId> getWrittenEvents() const noexcept;

    /// @return Whether the last build() matches the systems and their constraints.
    [[nodiscard]] bool isBuilt() const noexcept;

    /// @return Whether a system of the schedule has this name.
    [[nodiscard]] bool contains(std::string_view name) const noexcept;

    /// @return The system of the schedule with this name, or null if there is none; valid until a system is added.
    [[nodiscard]] const System* findSystem(std::string_view name) const noexcept;

    /// @brief Makes a system of a function (or a lambda without captures) and adds it (System).
    /// @param configs The configurations of its configured parameters (see SystemParam), if any.
    /// @throws exceptions::ScheduleException When a system of the schedule already has this name.
    template <typename Function, typename... Configs>
    SystemConfig addSystem(std::string name, Function function, Configs... configs);

    /// @brief Adds a system. The schedule is built again before the next run.
    /// @throws exceptions::ScheduleException When a system of the schedule already has its name.
    SystemConfig addSystem(System system);

    /// @brief Notes that @p group is the group of systems (System::setGroup()) somewhere, maybe in another phase: a
    /// `before` / `after` naming it orders against its systems of this phase, and against nothing if it has none here,
    /// instead of failing as an unknown name. A system added with a group declares it (Schedules does it for every
    /// phase).
    void declareGroup(std::string group);

    /// @brief Notes that a system of another phase is named @p name (Schedules does it). A system in a group (a
    /// Behaviour's hook) that names it in `before` / `after` is not ordered by it in this phase, where a system in no
    /// group still fails: a group spans phases, and its orders apply where they can.
    void declareElsewhere(std::string name);

    /// @brief Replaces, adds and removes systems in one step, then builds the schedule: all or nothing.
    ///
    /// @details A system of @p systems whose name is already in the schedule replaces it, in the same position, with
    /// its own constraints and a fresh state; the others are added. This is what hot reload uses to swap the systems
    /// of a changed script. If the result cannot be built, the schedule is left exactly as it was.
    /// @param systems The systems to add or replace.
    /// @param removed The names of the systems to remove.
    /// @throws exceptions::ScheduleException When a name of @p removed is not in the schedule, a name is in both lists
    /// or twice in @p systems, a client system writes replicated data (see SystemConfig::setSide()), or the new
    /// schedule cannot be built (see build(): a constraint naming a removed system is one).
    void replaceSystems(std::vector<SystemSpec> systems, std::span<const std::string> removed);

    /// @brief Checks the systems, sorts them and lists the events they write.
    /// @throws exceptions::ScheduleException When a constraint names a system that is not in the schedule,
    /// constraints form a cycle (the message lists its systems), two systems touch the same data with no order
    /// between them (the message lists every such pair), or a predicted system is not a server system of
    /// FixedUpdate.
    void build();

    /// @brief Runs the systems in order, skipping those whose side does not run in this mode, then applies the
    /// commands they recorded, in the same order. Builds the schedule first if it changed.
    /// @param simulates Whether the frame simulates: false in a paused frame, which leaves out the systems that do not
    /// run while paused (System::runsWhilePaused()).
    /// @throws exceptions::ScheduleException When the schedule cannot be built.
    void run(bool simulates = true);

    /// @return Whether the schedule has a predicted system (System::isPredicted()).
    [[nodiscard]] bool hasPredicted() const noexcept;

    /// @brief On a client, runs the predicted systems whose condition holds, in order, then applies their commands.
    /// Does nothing on a server or in a standalone world, which run them in run().
    /// @throws exceptions::ScheduleException When the schedule cannot be built.
    void runPredicted();

  private:
    /// @brief Each system's position in _entries, by name.
    using NameIndex = std::unordered_map<std::string_view, std::size_t>;

    /// @throws exceptions::ScheduleException When a predicted system is not a server system of FixedUpdate.
    void checkPredicted() const;

    /// @brief A system and its constraints.
    struct Entry {
        System system;                    ///< The system.
        std::vector<std::string> after;   ///< Names of the systems it runs after.
        std::vector<std::string> before;  ///< Names of the systems it runs before.
    };

    /// @brief Checks that a system that would run on clients writes no replicated or server-only component.
    /// @throws exceptions::ScheduleException Naming the system and the first component it may not write.
    void checkClientWrites(const System& system) const;

    /// @return The systems' names, by position.
    [[nodiscard]] std::vector<std::string_view> getNames() const;

    /// @return The systems as a graph: one edge per `before` / `after` constraint.
    /// @throws exceptions::ScheduleException When a constraint names a system that is not in the schedule.
    [[nodiscard]] detail::DependencyGraph makeGraph() const;

    /// @brief Adds to @p graph the `before` / `after` constraints of the system at @p position.
    /// @throws exceptions::ScheduleException As resolve().
    void addConstraints(detail::DependencyGraph& graph, const NameIndex& names, std::size_t position) const;

    /// @return The positions of what `target` names, which `entry` runs before or after: the system of that name, or
    /// else the systems of the group of that name (System::getGroup()), none if the group has none in this phase; none
    /// too for a system of another phase, when `entry` is in a group.
    /// @param relation "before" or "after", for the message.
    /// @throws exceptions::ScheduleException When `target` is neither a system of the schedule nor a group declared.
    [[nodiscard]] std::vector<std::size_t> resolve(const NameIndex& names, const Entry& entry,
                                                   std::string_view relation, const std::string& target) const;

    /// @brief Checks that every two systems touching the same data, one of them writing it, are ordered (one reaches
    /// the other in `graph`): otherwise their result would depend on the order they were added. Only what the systems
    /// declared counts: what they discovered while they ran is a warning (warnDiscoveredAmbiguities()).
    /// @throws exceptions::ScheduleException Listing every such pair and the component, resource or event type.
    void checkAmbiguities(const std::vector<std::string_view>& names, const detail::DependencyGraph& graph) const;

    /// @brief Writes a warning, once per pair and data, for every two systems that touch the same data with no order
    /// between them, counting what they discovered while they ran (System::getAccess()). The run order does not
    /// depend on it (only on before / after and the order the systems were added), so this never stops the game.
    void warnDiscoveredAmbiguities();

    /// @return One line per pair of systems that touch the same data, one of them writing it, with no order between
    /// them ("'a' and 'b' both use component 'x', one of them writing it"), the pairs in name order.
    /// @param declared Whether to compare what the systems declared (System::getDeclaredAccess()) rather than
    /// everything they use (System::getAccess()).
    [[nodiscard]] std::vector<std::string> findAmbiguities(const std::vector<std::string_view>& names,
                                                           const detail::DependencyGraph& graph, bool declared) const;

    /// @return The name of the first type `first` and `second` both use, one of them writing it, as
    /// "component 'aylo.Position'"; nothing if they do not conflict.
    [[nodiscard]] std::optional<std::string> findConflict(const SystemAccess& first, const SystemAccess& second) const;

    /// @return The events written by the systems that run in this mode, sorted, without duplicates.
    [[nodiscard]] std::vector<EventId> collectWrittenEvents() const;

    World* _world;                               ///< The world the systems run on.
    RunMode _mode;                               ///< What this process runs.
    Phase _phase;                                ///< The phase the schedule runs.
    std::vector<Entry> _entries;                 ///< Every system, in the order added.
    std::unordered_set<std::string> _groups;     ///< The groups declared (declareGroup()), of any phase.
    std::unordered_set<std::string> _elsewhere;  ///< The systems of the other phases (declareElsewhere()).
    std::vector<std::size_t> _order;             ///< Positions in _entries, in run order.
    std::vector<EventId> _writtenEvents;         ///< Events written by the systems of this run mode, sorted.
    bool _built{false};                          ///< Whether _order and _writtenEvents match _entries.
    std::set<std::string> _warnedAmbiguities;    ///< The ambiguities warnDiscoveredAmbiguities() already wrote.
};
}  // namespace aylo::ecs

#include "Schedule.tpp"
