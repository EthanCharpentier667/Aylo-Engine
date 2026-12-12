/*
** EPITECH PROJECT, 2026
** aylo
** File description:
** SystemDeclarationReader
*/

#include "SystemDeclarationReader.hpp"

#include <algorithm>
#include <array>
#include <cstddef>
#include <format>
#include <iterator>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <tl/expected.hpp>
#include <utility>
#include <vector>

#include "SystemDeclaration.hpp"
#include "aylo/ecs/query/QueryTerm.hpp"
#include "aylo/ecs/schedule/Phase.hpp"
#include "aylo/ecs/system/Side.hpp"
#include "aylo/luau/FunctionRef.hpp"
#include "aylo/luau/Table.hpp"
#include "aylo/luau/Value.hpp"
#include "aylo/scripting/Error.hpp"
#include "aylo/scripting/ErrorKind.hpp"
#include "aylo/scripting/Result.hpp"

namespace aylo::scripting::system {
namespace {
/// @brief The component a client gives its input to, on its own player: what a predicted system must query.
constexpr std::string_view kPlayerInput = "net.PlayerInput";

struct TermName {
    std::string_view name;
    ecs::TermKind kind;
};

/// @brief The lists of `query`, in the order their terms come out.
constexpr std::array kTerms{
    TermName{.name = "read", .kind = ecs::TermKind::kRead},
    TermName{.name = "write", .kind = ecs::TermKind::kWrite},
    TermName{.name = "optionalRead", .kind = ecs::TermKind::kOptionalRead},
    TermName{.name = "optionalWrite", .kind = ecs::TermKind::kOptionalWrite},
    TermName{.name = "with", .kind = ecs::TermKind::kWith},
    TermName{.name = "without", .kind = ecs::TermKind::kWithout},
    TermName{.name = "added", .kind = ecs::TermKind::kAdded},
    TermName{.name = "changed", .kind = ecs::TermKind::kChanged},
    TermName{.name = "removed", .kind = ecs::TermKind::kRemoved},
};

constexpr std::array kPhases{
    ecs::Phase::kStartup, ecs::Phase::kPreUpdate,  ecs::Phase::kFixedUpdate,
    ecs::Phase::kUpdate,  ecs::Phase::kPostUpdate, ecs::Phase::kRender,
};

/// @brief What the reader works on: the system's name, for the messages.
struct Source {
    std::string_view system;
};

[[nodiscard]] tl::unexpected<Error> invalid(const std::string_view system, const std::string& what) {
    return fail(ErrorKind::kInvalidDeclaration, std::format("System '{}': {}", system, what));
}

/// @brief The entries of a table whose keys are all strings, sorted by key.
[[nodiscard]] Result<std::vector<luau::Table::Entry>> namedEntries(const std::string_view system,
                                                                   const luau::Table& table,
                                                                   const std::string_view what) {
    auto entries = table.entries();
    if (!entries) {
        return invalid(system, std::format("cannot read {}: {}", what, entries.error().message()));
    }
    for (const auto& [key, value] : *entries) {
        if (!key.is<std::string>()) {
            return invalid(system, std::format("the keys of {} must be strings", what));
        }
    }
    std::ranges::sort(*entries, [](const luau::Table::Entry& left, const luau::Table::Entry& right) {
        return left.first.as<std::string>() < right.first.as<std::string>();
    });
    return std::move(*entries);
}

/// @brief The strings of a list, in order: `{"game.Shield", "game.Armor"}`.
[[nodiscard]] Result<std::vector<std::string>> readNames(const std::string_view system, const luau::Value& value,
                                                         const std::string_view what) {
    const auto* table = value.tryAs<luau::Table>();
    if (table == nullptr) {
        return invalid(system, std::format("'{}' must be a list of strings", what));
    }
    const auto size = table->size();
    const auto count = table->count();
    if (!size || !count) {
        return invalid(system, std::format("cannot read '{}'", what));
    }
    if (*size != *count) {
        return invalid(system, std::format("'{}' must be a list of strings, without holes or named keys", what));
    }
    std::vector<std::string> names;
    for (std::size_t index = 1; index <= *size; ++index) {
        const auto item = table->getAt(index);
        const auto* name = item ? item->tryAs<std::string>() : nullptr;
        if (name == nullptr) {
            return invalid(system, std::format("'{}' must be a list of strings", what));
        }
        names.push_back(*name);
    }
    return names;
}

[[nodiscard]] Result<ecs::Phase> readPhase(const std::string_view system, const luau::Value& value) {
    const auto* name = value.tryAs<std::string>();
    if (name == nullptr) {
        return invalid(system, "'phase' must be a string");
    }
    for (const ecs::Phase phase : kPhases) {
        if (ecs::toString(phase) == *name) {
            return phase;
        }
    }
    if (*name == ecs::toString(ecs::Phase::kStateTransition)) {
        return invalid(system, "the StateTransition phase is not written: give the system 'onEnter' or 'onExit'");
    }
    return invalid(system, std::format("unknown phase '{}'", *name));
}

[[nodiscard]] Result<ecs::Side> readSide(const std::string_view system, const luau::Value& value) {
    const auto* name = value.tryAs<std::string>();
    if (name != nullptr && *name == "server") {
        return ecs::Side::kServer;
    }
    if (name != nullptr && *name == "client") {
        return ecs::Side::kClient;
    }
    if (name != nullptr && *name == "both") {
        return ecs::Side::kBoth;
    }
    return invalid(system, R"('side' must be "server", "client" or "both")");
}

[[nodiscard]] Result<std::vector<TermDeclaration>> readQuery(const Source& source, const luau::Value& value) {
    const auto* table = value.tryAs<luau::Table>();
    if (table == nullptr) {
        return invalid(source.system, "'query' must be a table");
    }
    const auto entries = namedEntries(source.system, *table, "'query'");
    if (!entries) {
        return tl::unexpected{entries.error()};
    }
    for (const auto& [key, list] : *entries) {
        const auto& option = key.as<std::string>();
        if (std::ranges::find(kTerms, option, &TermName::name) != kTerms.end()) {
            continue;
        }
        return invalid(source.system, std::format("unknown query term '{}' (expected 'read', 'write', 'optionalRead', "
                                                  "'optionalWrite', 'with', 'without', 'added' or 'changed')",
                                                  option));
    }
    std::vector<TermDeclaration> terms;
    for (const auto& [name, kind] : kTerms) {
        const auto found = std::ranges::find(*entries, name, [](const luau::Table::Entry& entry) {
            return std::string_view{entry.first.as<std::string>()};
        });
        if (found == entries->end()) {
            continue;
        }
        auto components = readNames(source.system, found->second, std::format("query.{}", name));
        if (!components) {
            return tl::unexpected{std::move(components.error())};
        }
        for (auto& component : *components) {
            terms.push_back(TermDeclaration{.kind = kind, .component = std::move(component)});
        }
    }
    return terms;
}

/// @brief Reads a table of named lists of names: `{ read = {...}, write = {...} }`.
/// @param keys The keys the table accepts, each marking the names of its list.
/// @param use Called with each name and the key it was listed under.
template <typename Use>
[[nodiscard]] Result<void> readUses(const Source& source, const luau::Value& value, const std::string_view what,
                                    const std::span<const std::string_view> keys, Use use) {
    const auto* table = value.tryAs<luau::Table>();
    if (table == nullptr) {
        return invalid(source.system, std::format("'{}' must be a table", what));
    }
    const auto entries = namedEntries(source.system, *table, std::format("'{}'", what));
    if (!entries) {
        return tl::unexpected{entries.error()};
    }
    for (const auto& [key, list] : *entries) {
        const auto& option = key.as<std::string>();
        if (std::ranges::find(keys, option) == keys.end()) {
            std::string accepted;
            for (const std::string_view accepts : keys) {
                accepted += std::format("{}'{}'", accepted.empty() ? "" : " or ", accepts);
            }
            return invalid(source.system,
                           std::format("unknown key '{}' in '{}' (expected {})", option, what, accepted));
        }
        auto names = readNames(source.system, list, std::format("{}.{}", what, option));
        if (!names) {
            return tl::unexpected{std::move(names.error())};
        }
        for (auto& name : *names) {
            use(option, std::move(name));
        }
    }
    return {};
}

/// @brief The resources of `resources = { read = {...}, write = {...} }`; a name in both lists is written.
[[nodiscard]] Result<std::vector<ResourceDeclaration>> readResources(const Source& source, const luau::Value& value) {
    constexpr std::array<std::string_view, 2> kKeys{"read", "write"};
    std::vector<ResourceDeclaration> resources;
    auto read = readUses(source, value, "resources", kKeys, [&resources](const std::string_view key, std::string name) {
        const auto found = std::ranges::find(resources, name, &ResourceDeclaration::name);
        if (found == resources.end()) {
            resources.push_back({.name = std::move(name), .write = key == "write"});
        } else {
            found->write = found->write || key == "write";
        }
    });
    if (!read) {
        return tl::unexpected{std::move(read.error())};
    }
    return resources;
}

/// @brief The components of `components = { read = {...}, write = {...} }`; a name in both lists is written.
[[nodiscard]] Result<std::vector<ComponentDeclaration>> readComponents(const Source& source, const luau::Value& value) {
    constexpr std::array<std::string_view, 2> kKeys{"read", "write"};
    std::vector<ComponentDeclaration> components;
    auto read =
        readUses(source, value, "components", kKeys, [&components](const std::string_view key, std::string name) {
            const auto found = std::ranges::find(components, name, &ComponentDeclaration::name);
            if (found == components.end()) {
                components.push_back({.name = std::move(name), .write = key == "write"});
            } else {
                found->write = found->write || key == "write";
            }
        });
    if (!read) {
        return tl::unexpected{std::move(read.error())};
    }
    return components;
}

/// @brief The events of `events = { read = {...}, send = {...} }`; a name in both lists is read and sent.
[[nodiscard]] Result<std::vector<EventDeclaration>> readEvents(const Source& source, const luau::Value& value) {
    constexpr std::array<std::string_view, 2> kKeys{"read", "send"};
    std::vector<EventDeclaration> events;
    auto read = readUses(source, value, "events", kKeys, [&events](const std::string_view key, std::string name) {
        auto found = std::ranges::find(events, name, &EventDeclaration::name);
        if (found == events.end()) {
            events.push_back({.name = std::move(name)});
            found = std::prev(events.end());
        }
        (key == "read" ? found->read : found->send) = true;
    });
    if (!read) {
        return tl::unexpected{std::move(read.error())};
    }
    return events;
}

/// @brief What the options of a declaration give, before the required ones are checked.
struct Options {
    std::optional<ecs::Phase> phase;
    std::optional<ecs::Side> side;
    std::optional<std::vector<TermDeclaration>> terms;
    std::optional<luau::FunctionRef> run;
    std::vector<ResourceDeclaration> resources;
    std::vector<ComponentDeclaration> components;
    std::vector<EventDeclaration> events;
    std::vector<std::string> after;
    std::vector<std::string> before;
    std::vector<std::string> calls;
    std::optional<StateDeclaration> state;
    std::optional<StateTrigger> trigger;
    std::optional<bool> whilePaused;
    bool predicted{false};
    std::string group;
};

/// @return The machine and value of a state option, `{ "game.Phase", "Playing" }`, or an error naming @p option.
[[nodiscard]] Result<StateDeclaration> readState(const std::string_view system, const luau::Value& value,
                                                 const std::string_view option) {
    const auto* table = value.tryAs<luau::Table>();
    std::optional<std::string> stateName;
    std::optional<std::string> valueName;
    if (table != nullptr) {
        const auto first = table->getAt(1);
        const auto second = table->getAt(2);
        if (first && first->tryAs<std::string>() != nullptr) {
            stateName = *first->tryAs<std::string>();
        }
        if (second && second->tryAs<std::string>() != nullptr) {
            valueName = *second->tryAs<std::string>();
        }
    }
    if (!stateName || !valueName) {
        return invalid(
            system, std::format(R"('{}' must be {{ machine, value }}, such as {{ "game.Phase", "Playing" }})", option));
    }
    return StateDeclaration{.state = *stateName, .value = *valueName};
}

/// @return The trigger an option sets (`inState`, `onEnter` or `onExit`), or nothing for any other option.
[[nodiscard]] std::optional<StateTrigger> triggerOf(const std::string_view option) noexcept {
    if (option == "inState") {
        return StateTrigger::kInState;
    }
    if (option == "onEnter") {
        return StateTrigger::kOnEnter;
    }
    if (option == "onExit") {
        return StateTrigger::kOnExit;
    }
    return std::nullopt;
}

/// @brief Reads `inState`, `onEnter` or `onExit` into `options`: a system takes only one of them.
[[nodiscard]] Result<void> readTrigger(const std::string_view system, const std::string_view option,
                                       const StateTrigger trigger, const luau::Value& value, Options& options) {
    if (options.trigger) {
        return invalid(system, "takes one of 'inState', 'onEnter' and 'onExit'");
    }
    auto state = readState(system, value, option);
    if (!state) {
        return tl::unexpected{std::move(state.error())};
    }
    options.state = std::move(*state);
    options.trigger = trigger;
    return {};
}

/// @return The list of names an option fills (`after`, `before` or `calls`), or null for any other option.
[[nodiscard]] std::vector<std::string>* nameListOf(const std::string_view option, Options& options) noexcept {
    if (option == "after") {
        return &options.after;
    }
    if (option == "before") {
        return &options.before;
    }
    return option == "calls" ? &options.calls : nullptr;
}

/// @brief Reads `resources`, `components` or `events` into `options`.
[[nodiscard]] Result<void> readUseOption(const std::string_view system, const std::string_view option,
                                         const luau::Value& value, Options& options) {
    const Source source{.system = system};
    if (option == "resources") {
        auto resources = readResources(source, value);
        if (!resources) {
            return tl::unexpected{std::move(resources.error())};
        }
        options.resources = std::move(*resources);
    } else if (option == "components") {
        auto components = readComponents(source, value);
        if (!components) {
            return tl::unexpected{std::move(components.error())};
        }
        options.components = std::move(*components);
    } else {
        auto events = readEvents(source, value);
        if (!events) {
            return tl::unexpected{std::move(events.error())};
        }
        options.events = std::move(*events);
    }
    return {};
}

/// @brief Reads `whilePaused`, `group` or `predict` into `options`.
[[nodiscard]] Result<void> readRunOption(const std::string_view system, const std::string_view option,
                                         const luau::Value& value, Options& options) {
    if (option == "group") {
        const auto* group = value.tryAs<std::string>();
        if (group == nullptr || group->empty()) {
            return invalid(system, "'group' must be a name, such as \"game.Looks\"");
        }
        options.group = *group;
        return {};
    }
    const auto* flag = value.tryAs<bool>();
    if (flag == nullptr) {
        return invalid(system, std::format("'{}' must be true or false", option));
    }
    if (option == "whilePaused") {
        options.whilePaused = *flag;
    } else {
        options.predicted = *flag;
    }
    return {};
}

/// @brief Reads one option of the declaration table into `options`.
[[nodiscard]] Result<void> readOption(const std::string_view system, const std::string& option,
                                      const luau::Value& value, Options& options) {
    if (option == "phase") {
        const auto phase = readPhase(system, value);
        if (!phase) {
            return tl::unexpected{phase.error()};
        }
        options.phase = *phase;
    } else if (option == "side") {
        const auto side = readSide(system, value);
        if (!side) {
            return tl::unexpected{side.error()};
        }
        options.side = *side;
    } else if (option == "query") {
        auto terms = readQuery({.system = system}, value);
        if (!terms) {
            return tl::unexpected{std::move(terms.error())};
        }
        options.terms = std::move(*terms);
    } else if (option == "resources" || option == "components" || option == "events") {
        return readUseOption(system, option, value, options);
    } else if (auto* const list = nameListOf(option, options); list != nullptr) {
        auto names = readNames(system, value, option);
        if (!names) {
            return tl::unexpected{std::move(names.error())};
        }
        *list = std::move(*names);
    } else if (const auto trigger = triggerOf(option)) {
        return readTrigger(system, option, *trigger, value, options);
    } else if (option == "whilePaused" || option == "group" || option == "predict") {
        return readRunOption(system, option, value, options);
    } else if (option == "run") {
        const auto* function = value.tryAs<luau::FunctionRef>();
        if (function == nullptr) {
            return invalid(system, "'run' must be a function");
        }
        options.run = *function;
    } else {
        return invalid(
            system,
            std::format(
                "unknown option '{}' (expected 'phase', 'side', 'query', 'resources', "
                "'components', 'events', 'calls', 'after', 'before', 'inState', 'onEnter', 'onExit', 'whilePaused', "
                "'group', 'predict' or 'run')",
                option));
    }
    return {};
}

/// @brief Checks a system declared with `predict = true`: a server system of FixedUpdate, whose query visits only
/// the entities a client gives an input to (on a client, its own player).
[[nodiscard]] Result<void> checkPredicted(const std::string_view system, const Options& options) {
    if (options.phase != ecs::Phase::kFixedUpdate) {
        return invalid(system, "is predicted ('predict = true'): its 'phase' must be \"FixedUpdate\"");
    }
    if (options.side.value_or(ecs::Side::kServer) != ecs::Side::kServer) {
        return invalid(system, "is predicted ('predict = true'): its 'side' must be \"server\" (a client runs it too)");
    }
    const bool readsInput =
        std::ranges::any_of(options.terms.value_or(std::vector<TermDeclaration>{}), [](const TermDeclaration& term) {
            return term.component == kPlayerInput && term.kind != ecs::TermKind::kWithout &&
                   term.kind != ecs::TermKind::kOptionalRead && term.kind != ecs::TermKind::kOptionalWrite;
        });
    if (!readsInput) {
        return invalid(system, std::format("is predicted ('predict = true'): its 'query' must ask for '{}', so that "
                                           "a client runs it on its own player only",
                                           kPlayerInput));
    }
    return {};
}
}  // namespace

Result<SystemDeclaration> readSystemDeclaration(std::string name, const luau::Table& spec) {
    const auto entries = namedEntries(name, spec, "the declaration");
    if (!entries) {
        return tl::unexpected{entries.error()};
    }

    Options options;
    for (const auto& [key, value] : *entries) {
        if (auto read = readOption(name, key.as<std::string>(), value, options); !read) {
            return tl::unexpected{std::move(read.error())};
        }
    }
    const bool onTransition = options.trigger == StateTrigger::kOnEnter || options.trigger == StateTrigger::kOnExit;
    if (onTransition && options.phase) {
        return invalid(name, "runs when a state changes ('onEnter' or 'onExit'): it takes no 'phase'");
    }
    if (onTransition) {
        options.phase = ecs::Phase::kStateTransition;
    }
    if (!options.phase) {
        return invalid(name, "needs a 'phase'");
    }
    if (!options.run) {
        return invalid(name, "needs a 'run' function");
    }
    if (options.predicted) {
        if (auto checked = checkPredicted(name, options); !checked) {
            return tl::unexpected{std::move(checked.error())};
        }
    }
    return SystemDeclaration{
        .name = std::move(name),
        .phase = *options.phase,
        .side = options.side,
        .terms = std::move(options.terms).value_or(std::vector<TermDeclaration>{}),  // no query: visits no entity
        .resources = std::move(options.resources),
        .components = std::move(options.components),
        .events = std::move(options.events),
        .calls = std::move(options.calls),
        .after = std::move(options.after),
        .before = std::move(options.before),
        .run = std::move(*options.run),
        .state = std::move(options.state),
        .trigger = options.trigger.value_or(StateTrigger::kInState),
        .whilePaused = options.whilePaused.value_or(true),
        .predicted = options.predicted,
        .group = std::move(options.group),
    };
}
}  // namespace aylo::scripting::system
