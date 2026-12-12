/*
** EPITECH PROJECT, 2026
** aylo
** File description:
** Schedule
*/

#include "Schedule.hpp"

#include <algorithm>
#include <cstddef>
#include <format>
#include <iostream>
#include <iterator>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "aylo/ecs/component/ComponentInfo.hpp"
#include "aylo/ecs/component/ComponentRegistry.hpp"
#include "aylo/ecs/component/Components.hpp"
#include "aylo/ecs/event/EventInfo.hpp"
#include "aylo/ecs/exceptions/ScheduleException.hpp"
#include "aylo/ecs/schedule/DependencyGraph.hpp"
#include "aylo/ecs/schedule/Phase.hpp"
#include "aylo/ecs/schedule/RunMode.hpp"
#include "aylo/ecs/system/ClientWrites.hpp"
#include "aylo/ecs/system/Side.hpp"
#include "aylo/ecs/system/System.hpp"
#include "aylo/ecs/system/SystemAccess.hpp"
#include "aylo/ecs/type/TypeInfo.hpp"
#include "aylo/ecs/world/World.hpp"

namespace aylo::ecs {
namespace {
/// @return The first type both lists use, one of them writing it and not both only appending to it; nothing if there
/// is none.
[[nodiscard]] std::optional<TypeId> findSharedWrite(std::span<const TypeAccess> first,
                                                    std::span<const TypeAccess> second) {
    for (const TypeAccess& access : first) {
        const auto other = std::ranges::find(second, access.id, &TypeAccess::id);
        if (other != second.end() && (access.write || other->write) && !(access.append && other->append)) {
            return access.id;
        }
    }
    return std::nullopt;
}

/// @return The numbers 0..n-1 of `names`, sorted by name.
[[nodiscard]] std::vector<std::size_t> sortByName(std::span<const std::string_view> names) {
    std::vector<std::size_t> numbers;
    numbers.reserve(names.size());
    for (std::size_t number = 0; number < names.size(); ++number) {
        numbers.push_back(number);
    }
    std::ranges::sort(numbers, {}, [&](std::size_t number) {
        return *std::next(names.begin(), static_cast<std::ptrdiff_t>(number));
    });
    return numbers;
}

/// @return Each line on its own indented line, for a message listing problems.
[[nodiscard]] std::string joinLines(std::span<const std::string> lines) {
    std::string joined;
    for (const std::string& line : lines) {
        joined += std::format("\n  {}", line);
    }
    return joined;
}

/// @return The cycle's systems as `'a' -> 'b' -> 'a'`.
/// @param cycle Numbers of the systems, the first repeated at the end (DependencyGraph::findCycle()).
/// @param names The system of each number.
[[nodiscard]] std::string describeCycle(std::span<const std::size_t> cycle, std::span<const std::string_view> names) {
    std::string description;
    for (const std::size_t number : cycle) {
        description += std::format("{}'{}'", description.empty() ? "" : " -> ",
                                   *std::next(names.begin(), static_cast<std::ptrdiff_t>(number)));
    }
    return description;
}
}  // namespace

Schedule::SystemConfig::SystemConfig(Schedule& schedule, std::size_t index) noexcept
    : _schedule{&schedule}, _index{index} {}

Schedule::SystemConfig& Schedule::SystemConfig::after(std::string name) {
    _schedule->_entries.at(_index).after.push_back(std::move(name));
    _schedule->_built = false;
    return *this;
}

Schedule::SystemConfig& Schedule::SystemConfig::before(std::string name) {
    _schedule->_entries.at(_index).before.push_back(std::move(name));
    _schedule->_built = false;
    return *this;
}

Schedule::SystemConfig& Schedule::SystemConfig::runIf(System::RunCondition condition) {
    _schedule->_entries.at(_index).system.setRunCondition(std::move(condition));
    return *this;
}

Schedule::SystemConfig& Schedule::SystemConfig::whilePaused(bool runs) {
    _schedule->_entries.at(_index).system.setRunsWhilePaused(runs);
    return *this;
}

Schedule::SystemConfig& Schedule::SystemConfig::predicted(const bool predicted) {
    _schedule->_entries.at(_index).system.setPredicted(predicted);
    _schedule->_built = false;  // checked by build()
    return *this;
}

Schedule::SystemConfig& Schedule::SystemConfig::setSide(Side side) {
    System& system = std::next(_schedule->_entries.begin(), static_cast<std::ptrdiff_t>(_index))->system;
    if (side == Side::kClient) {
        _schedule->checkClientWrites(system);
    }
    system.setSide(side);
    _schedule->_built = false;  // the side decides which events the schedule writes in this mode
    return *this;
}

void Schedule::checkClientWrites(const System& system) const {
    if (const auto write = findClientWrite(_world->getComponents().getRegistry(), system.getAccess())) {
        throw exceptions::ScheduleException{
            std::format("System '{}' of phase {} runs on clients but writes component "
                        "'{}', which is {}",
                        system.getName(), toString(_phase), write->component, write->reason)};
    }
}

Schedule::Schedule(World& world, RunMode mode, Phase phase) noexcept : _world{&world}, _mode{mode}, _phase{phase} {}

RunMode Schedule::getRunMode() const noexcept { return _mode; }

Phase Schedule::getPhase() const noexcept { return _phase; }

std::vector<std::string_view> Schedule::getOrder() const {
    std::vector<std::string_view> names;
    names.reserve(_order.size());
    for (const std::size_t index : _order) {
        names.push_back(_entries.at(index).system.getName());
    }
    return names;
}

std::span<const EventId> Schedule::getWrittenEvents() const noexcept { return _writtenEvents; }

bool Schedule::isBuilt() const noexcept { return _built; }

bool Schedule::contains(std::string_view name) const noexcept {
    return std::ranges::any_of(_entries, [&](const Entry& entry) { return entry.system.getName() == name; });
}

const System* Schedule::findSystem(std::string_view name) const noexcept {
    const auto found =
        std::ranges::find_if(_entries, [&](const Entry& entry) { return entry.system.getName() == name; });
    return found == _entries.end() ? nullptr : &found->system;
}

Schedule::SystemConfig Schedule::addSystem(System system) {
    if (contains(system.getName())) {
        throw exceptions::ScheduleException{std::format("Two systems of phase {} are named '{}': names must be unique",
                                                        toString(_phase), system.getName())};
    }
    if (!system.getGroup().empty()) {
        _groups.insert(system.getGroup());
    }
    _entries.push_back(Entry{.system = std::move(system), .after = {}, .before = {}});
    _built = false;
    return SystemConfig{*this, _entries.size() - 1};
}

void Schedule::declareGroup(std::string group) {
    if (_groups.insert(std::move(group)).second) {
        _built = false;  // a name that failed may now resolve
    }
}

void Schedule::declareElsewhere(std::string name) {
    if (_elsewhere.insert(std::move(name)).second) {
        _built = false;
    }
}

void Schedule::replaceSystems(std::vector<SystemSpec> systems, std::span<const std::string> removed) {
    // Everything that can be refused is refused before the schedule changes.
    for (const std::string& name : removed) {
        if (!contains(name)) {
            throw exceptions::ScheduleException{
                std::format("Cannot remove system '{}': it is not a system of phase {}", name, toString(_phase))};
        }
    }
    for (auto spec = systems.begin(); spec != systems.end(); ++spec) {
        const std::string_view name = spec->system.getName();
        if (std::ranges::find(removed, name) != removed.end() ||
            std::any_of(systems.begin(), spec,
                        [name](const SystemSpec& other) { return other.system.getName() == name; })) {
            throw exceptions::ScheduleException{std::format(
                "System '{}' of phase {} is put in the schedule twice, or removed and put", name, toString(_phase))};
        }
        if (spec->system.getSide() == Side::kClient) {
            checkClientWrites(spec->system);
        }
    }

    // The old state, kept to put back if the new schedule does not build.
    std::vector<Entry> old = std::move(_entries);
    std::vector<std::string> oldNames;
    oldNames.reserve(old.size());
    for (const Entry& entry : old) {
        oldNames.emplace_back(entry.system.getName());
    }
    std::vector<bool> carried(old.size(), false);  // moved to _entries: the entry of `old` is hollow
    const std::vector<std::size_t> oldOrder = _order;
    const std::vector<EventId> oldEvents = _writtenEvents;
    const bool wasBuilt = _built;
    _entries.clear();

    std::vector<bool> used(systems.size(), false);
    for (std::size_t position = 0; position < old.size(); ++position) {
        const std::string& name = oldNames.at(position);
        if (std::ranges::find(removed, name) != removed.end()) {
            continue;
        }
        const auto replacement =
            std::ranges::find_if(systems, [&name](const SystemSpec& spec) { return spec.system.getName() == name; });
        if (replacement != systems.end()) {
            used.at(static_cast<std::size_t>(replacement - systems.begin())) = true;
            _entries.push_back(Entry{
                .system = std::move(replacement->system),
                .after = std::move(replacement->after),
                .before = std::move(replacement->before),
            });
            continue;
        }
        _entries.push_back(std::move(old.at(position)));
        carried.at(position) = true;
    }
    for (std::size_t index = 0; index < systems.size(); ++index) {
        if (!used.at(index)) {
            SystemSpec& spec = systems.at(index);
            _entries.push_back(Entry{
                .system = std::move(spec.system),
                .after = std::move(spec.after),
                .before = std::move(spec.before),
            });
        }
    }

    try {
        build();
    } catch (...) {
        std::vector<Entry> restored;
        restored.reserve(old.size());
        for (std::size_t position = 0; position < old.size(); ++position) {
            if (!carried.at(position)) {
                restored.push_back(std::move(old.at(position)));
                continue;
            }
            const std::string& name = oldNames.at(position);
            const auto kept =
                std::ranges::find_if(_entries, [&name](const Entry& entry) { return entry.system.getName() == name; });
            restored.push_back(std::move(*kept));
        }
        _entries = std::move(restored);
        _order = oldOrder;
        _writtenEvents = oldEvents;
        _built = wasBuilt;
        throw;
    }
}

void Schedule::build() {
    _built = false;
    checkPredicted();
    const std::vector<std::string_view> names = getNames();
    const detail::DependencyGraph graph = makeGraph();
    std::optional<std::vector<std::size_t>> order = graph.sort(names);
    if (!order) {
        throw exceptions::ScheduleException{std::format("The before / after constraints of phase {} form a cycle: {}",
                                                        toString(_phase), describeCycle(graph.findCycle(), names))};
    }
    checkAmbiguities(names, graph);
    _order = std::move(*order);
    _writtenEvents = collectWrittenEvents();
    _built = true;
}

void Schedule::run(bool simulates) {
    if (!_built) {
        build();
    }
    bool discovered = false;
    for (const std::size_t index : _order) {
        System& system = _entries.at(index).system;
        if (runsIn(system.getSide(), _mode) && (simulates || system.runsWhilePaused()) && system.canRun()) {
            system.run();
            discovered = system.takeAccessGrowth() || discovered;
        }
    }
    if (discovered) {
        _writtenEvents = collectWrittenEvents();
        _built = false;
        warnDiscoveredAmbiguities();
    }
    for (const std::size_t index : _order) {  // after the phase: no system of it sees another's structural changes
        System& system = _entries.at(index).system;
        if (runsIn(system.getSide(), _mode)) {
            system.flushCommands();
        }
    }
}

bool Schedule::hasPredicted() const noexcept {
    return std::ranges::any_of(_entries, [](const Entry& entry) { return entry.system.isPredicted(); });
}

void Schedule::runPredicted() {
    if (_mode != RunMode::kClient) {
        return;
    }
    if (!_built) {
        build();
    }
    for (const std::size_t index : _order) {
        System& system = _entries.at(index).system;
        if (system.isPredicted() && system.canRun()) {
            system.run();
            static_cast<void>(system.takeAccessGrowth());  // a client never runs the rest: no ambiguity to check
        }
    }
    for (const std::size_t index : _order) {
        System& system = _entries.at(index).system;
        if (system.isPredicted()) {
            system.flushCommands();
        }
    }
}

void Schedule::checkPredicted() const {
    for (const Entry& entry : _entries) {
        const System& system = entry.system;
        if (!system.isPredicted()) {
            continue;
        }
        if (_phase != Phase::kFixedUpdate) {
            throw exceptions::ScheduleException{
                std::format("System '{}' is predicted but runs in phase {}: a predicted system runs in FixedUpdate, "
                            "once per input",
                            system.getName(), toString(_phase))};
        }
        if (system.getSide() != Side::kServer) {
            throw exceptions::ScheduleException{
                std::format("System '{}' is predicted but is not a server system: the server runs a predicted system "
                            "and a client runs it again on its own player",
                            system.getName())};
        }
    }
}

std::vector<std::string_view> Schedule::getNames() const {
    std::vector<std::string_view> names;
    names.reserve(_entries.size());
    for (const Entry& entry : _entries) {
        names.push_back(entry.system.getName());
    }
    return names;
}

detail::DependencyGraph Schedule::makeGraph() const {
    NameIndex names;
    for (std::size_t position = 0; position < _entries.size(); ++position) {
        names.emplace(_entries.at(position).system.getName(), position);
    }
    detail::DependencyGraph graph{_entries.size()};
    for (std::size_t position = 0; position < _entries.size(); ++position) {
        addConstraints(graph, names, position);
    }
    if (_mode == RunMode::kStandalone) {
        for (std::size_t server = 0; server < _entries.size(); ++server) {
            for (std::size_t client = 0; client < _entries.size(); ++client) {
                const System& first = _entries.at(server).system;
                const System& second = _entries.at(client).system;
                if (first.getSide() == Side::kServer && second.getSide() == Side::kClient &&
                    !graph.reaches(server, client) && !graph.reaches(client, server) &&
                    findConflict(first.getAccess(), second.getAccess())) {
                    graph.addEdge(server, client);
                }
            }
        }
    }
    return graph;
}

void Schedule::addConstraints(detail::DependencyGraph& graph, const NameIndex& names, std::size_t position) const {
    const Entry& entry = _entries.at(position);
    // A system naming its own group is ordered against the others of the group; naming itself is still a cycle.
    const auto targets = [&](const std::string& target, std::string_view relation) {
        std::vector<std::size_t> found = resolve(names, entry, relation, target);
        if (!names.contains(target)) {
            std::erase(found, position);
        }
        return found;
    };
    for (const std::string& target : entry.after) {
        for (const std::size_t first : targets(target, "after")) {
            graph.addEdge(first, position);
        }
    }
    for (const std::string& target : entry.before) {
        for (const std::size_t then : targets(target, "before")) {
            graph.addEdge(position, then);
        }
    }
}

std::vector<std::size_t> Schedule::resolve(const NameIndex& names, const Entry& entry, std::string_view relation,
                                           const std::string& target) const {
    if (const auto found = names.find(target); found != names.end()) {
        return {found->second};
    }
    std::vector<std::size_t> members;
    for (std::size_t position = 0; position < _entries.size(); ++position) {
        if (_entries.at(position).system.getGroup() == target) {
            members.push_back(position);
        }
    }
    const bool orderedElsewhere = !entry.system.getGroup().empty() && _elsewhere.contains(target);
    if (members.empty() && !_groups.contains(target) && !orderedElsewhere) {
        throw exceptions::ScheduleException{
            std::format("System '{}' runs {} '{}', which is not a system of phase {} nor a group of systems: only "
                        "systems of one phase can be ordered",
                        entry.system.getName(), relation, target, toString(_phase))};
    }
    return members;
}

void Schedule::checkAmbiguities(const std::vector<std::string_view>& names,
                                const detail::DependencyGraph& graph) const {
    const std::vector<std::string> ambiguities = findAmbiguities(names, graph, true);
    if (!ambiguities.empty()) {
        throw exceptions::ScheduleException{
            std::format("Systems of phase {} touch the same data with no order between them, so their result would "
                        "depend on the order they were added; order them with before / after:{}",
                        toString(_phase), joinLines(ambiguities))};
    }
}

void Schedule::warnDiscoveredAmbiguities() {
    const std::vector<std::string_view> names = getNames();
    for (std::string& line : findAmbiguities(names, makeGraph(), false)) {
        if (_warnedAmbiguities.contains(line)) {
            continue;
        }
        std::cerr << std::format(
            "[Schedule] Systems of phase {} touch the same data with no order between them, found while they ran (not "
            "declared): {}. They run in the order they were added; order them with before / after\n",
            toString(_phase), line);
        _warnedAmbiguities.insert(std::move(line));
    }
}

std::vector<std::string> Schedule::findAmbiguities(const std::vector<std::string_view>& names,
                                                   const detail::DependencyGraph& graph, const bool declared) const {
    // Pairs in name order, so the lines never depend on the order systems were added.
    const std::vector<std::size_t> byName = sortByName(names);
    std::vector<std::string> ambiguities;
    for (auto first = byName.begin(); first != byName.end(); ++first) {
        for (auto second = std::next(first); second != byName.end(); ++second) {
            if (graph.reaches(*first, *second) || graph.reaches(*second, *first)) {
                continue;  // ordered: they always run in the same order
            }
            const System& a = _entries.at(*first).system;
            const System& b = _entries.at(*second).system;
            const std::optional<std::string> shared = declared
                                                          ? findConflict(a.getDeclaredAccess(), b.getDeclaredAccess())
                                                          : findConflict(a.getAccess(), b.getAccess());
            if (shared) {
                ambiguities.push_back(std::format("'{}' and '{}' both use {}, one of them writing it", names.at(*first),
                                                  names.at(*second), *shared));
            }
        }
    }
    return ambiguities;
}

std::optional<std::string> Schedule::findConflict(const SystemAccess& first, const SystemAccess& second) const {
    if (const std::optional<TypeId> id = findSharedWrite(first.getComponents(), second.getComponents())) {
        return std::format("component '{}'", _world->getComponents().getRegistry().findById(*id)->type.name);
    }
    if (const std::optional<TypeId> id = findSharedWrite(first.getResources(), second.getResources())) {
        return std::format("resource '{}'", _world->getResources().getRegistry().findById(*id)->type.name);
    }
    if (const std::optional<TypeId> id = findSharedWrite(first.getEvents(), second.getEvents())) {
        return std::format("event '{}'", _world->getEvents().getRegistry().findById(*id)->type.name);
    }
    return std::nullopt;
}

std::vector<EventId> Schedule::collectWrittenEvents() const {
    std::vector<EventId> events;
    for (const Entry& entry : _entries) {
        if (!runsIn(entry.system.getSide(), _mode)) {
            continue;
        }
        for (const TypeAccess& access : entry.system.getAccess().getEvents()) {
            if (access.write) {
                events.push_back(access.id);
            }
        }
    }
    std::ranges::sort(events);
    const auto duplicates = std::ranges::unique(events);
    events.erase(duplicates.begin(), duplicates.end());
    return events;
}
}  // namespace aylo::ecs
