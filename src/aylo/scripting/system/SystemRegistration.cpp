/*
** EPITECH PROJECT, 2026
** aylo
** File description:
** SystemRegistration
*/

#include "SystemRegistration.hpp"

#include <algorithm>
#include <format>
#include <iostream>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <tl/expected.hpp>
#include <utility>
#include <vector>

#include "PlainData.hpp"
#include "RuntimeHandle.hpp"
#include "SystemDeclaration.hpp"
#include "SystemRun.hpp"
#include "aylo/ecs/app/App.hpp"
#include "aylo/ecs/call/CallInfo.hpp"
#include "aylo/ecs/call/Calls.hpp"
#include "aylo/ecs/call/DynamicCalls.hpp"
#include "aylo/ecs/command/Commands.hpp"
#include "aylo/ecs/component/ComponentInfo.hpp"
#include "aylo/ecs/component/Components.hpp"
#include "aylo/ecs/event/EventInfo.hpp"
#include "aylo/ecs/event/Events.hpp"
#include "aylo/ecs/exceptions/ScheduleException.hpp"
#include "aylo/ecs/hierarchy/Children.hpp"
#include "aylo/ecs/hierarchy/Disabled.hpp"
#include "aylo/ecs/hierarchy/Parent.hpp"
#include "aylo/ecs/query/QueryBuilder.hpp"
#include "aylo/ecs/query/QueryTerm.hpp"
#include "aylo/ecs/resource/ResourceInfo.hpp"
#include "aylo/ecs/resource/Resources.hpp"
#include "aylo/ecs/schedule/RunMode.hpp"
#include "aylo/ecs/schedule/Schedules.hpp"
#include "aylo/ecs/state/StateConditions.hpp"
#include "aylo/ecs/state/States.hpp"
#include "aylo/ecs/system/DynamicComponents.hpp"
#include "aylo/ecs/system/DynamicEvents.hpp"
#include "aylo/ecs/system/DynamicQueries.hpp"
#include "aylo/ecs/system/DynamicResources.hpp"
#include "aylo/ecs/system/QueryList.hpp"
#include "aylo/ecs/system/ResourceParam.hpp"
#include "aylo/ecs/system/ScriptCallable.hpp"
#include "aylo/ecs/system/Side.hpp"
#include "aylo/ecs/system/System.hpp"
#include "aylo/ecs/time/Time.hpp"
#include "aylo/ecs/type/TypeInfo.hpp"
#include "aylo/ecs/type/TypeTraits.hpp"
#include "aylo/scripting/ErrorKind.hpp"
#include "aylo/scripting/Result.hpp"
#include "aylo/scripting/view/ViewScope.hpp"

namespace aylo::scripting::system {
namespace {
/// @brief Adds a term to the builder.
void addTerm(ecs::QueryBuilder& builder, const ecs::TermKind kind, const ecs::ComponentId id) {
    switch (kind) {
        case ecs::TermKind::kRead:
            builder.read(id);
            break;
        case ecs::TermKind::kWrite:
            builder.write(id);
            break;
        case ecs::TermKind::kOptionalRead:
            builder.optionalRead(id);
            break;
        case ecs::TermKind::kOptionalWrite:
            builder.optionalWrite(id);
            break;
        case ecs::TermKind::kWith:
            builder.with(id);
            break;
        case ecs::TermKind::kWithout:
            builder.without(id);
            break;
        case ecs::TermKind::kAdded:
            builder.added(id);
            break;
        case ecs::TermKind::kChanged:
            builder.changed(id);
            break;
        case ecs::TermKind::kRemoved:
            builder.removed(id);
            break;
        case ecs::TermKind::kEnabled:
            builder.enabled(id);
            break;
    }
}

/// @return The builder of the system's query, checked against the world's components, or the reason it is refused. A
/// system without terms (one that only uses resources and events) has no query: the list is empty.
[[nodiscard]] Result<std::vector<ecs::QueryBuilder>> makeQuery(ecs::Components& components,
                                                               const SystemDeclaration& declaration) {
    if (declaration.terms.empty()) {
        return std::vector<ecs::QueryBuilder>{};
    }
    ecs::QueryBuilder builder;
    for (const auto& [kind, component] : declaration.terms) {
        const auto id = components.find(component);
        if (!id) {
            return fail(ErrorKind::kInvalidDeclaration,
                        std::format("System '{}': unknown component '{}'", declaration.name, component));
        }
        if (ecs::isWriteTerm(kind) &&
            (component == ecs::TypeTraits<ecs::Parent>::kName || component == ecs::TypeTraits<ecs::Children>::kName)) {
            return fail(ErrorKind::kInvalidDeclaration,
                        std::format("System '{}': '{}' cannot be written: use commands:setParent()", declaration.name,
                                    component));
        }
        addTerm(builder, kind, *id);
    }
    // A script query skips what is switched off, unless it names aylo.Disabled (to find, or turn back on, those).
    const bool namesDisabled = std::ranges::any_of(declaration.terms, [](const TermDeclaration& term) {
        return term.component == ecs::TypeTraits<ecs::Disabled>::kName;
    });
    if (!namesDisabled) {
        builder.enabled(components.registerType<ecs::Disabled>());
    }
    if (const auto built = builder.build(components); !built) {
        return fail(ErrorKind::kInvalidDeclaration,
                    std::format("System '{}': invalid query: {}", declaration.name, built.error().getMessage()));
    }
    std::vector<ecs::QueryBuilder> builders;
    builders.push_back(std::move(builder));
    return builders;
}

/// @return The data terms of the system's query, in the order the query yields them (the order of the declaration).
[[nodiscard]] std::vector<DataTerm> makeDataTerms(const ecs::Components& components,
                                                  const SystemDeclaration& declaration) {
    std::vector<DataTerm> terms;
    for (const auto& [kind, component] : declaration.terms) {
        if (ecs::isDataTerm(kind)) {
            // makeQuery() found every component of the declaration.
            terms.push_back(
                {.info = components.getRegistry().findByName(component), .readOnly = !ecs::isWriteTerm(kind)});
        }
    }
    return terms;
}

/// @return The resources the system declared, checked against the world, with the access they ask of the scheduler.
[[nodiscard]] Result<std::pair<std::vector<ResourceTerm>, ecs::ResourceList>> makeResources(
    const ecs::Resources& resources, const SystemDeclaration& declaration) {
    std::pair<std::vector<ResourceTerm>, ecs::ResourceList> made;
    for (const auto& [name, write] : declaration.resources) {
        const ecs::ResourceInfo* info = resources.getRegistry().findByName(name);
        if (info == nullptr) {
            return fail(ErrorKind::kInvalidDeclaration,
                        std::format("System '{}': unknown resource '{}'", declaration.name, name));
        }
        if (const auto why = whyNotPlainData(info->type, info->nonSend); !why.empty()) {
            return fail(
                ErrorKind::kInvalidDeclaration,
                std::format("System '{}': resource '{}' cannot be used by a script: {}", declaration.name, name, why));
        }
        made.first.push_back({.type = &info->type, .write = write});
        made.second.resources.push_back({.id = info->type.id, .write = write});
    }
    return made;
}

/// @return The components the system declared for `ctx:get`, checked against the world, with the access they ask of
/// the scheduler.
[[nodiscard]] Result<std::pair<std::vector<ComponentTerm>, ecs::ComponentList>> makeComponents(
    const ecs::Components& components, const SystemDeclaration& declaration) {
    std::pair<std::vector<ComponentTerm>, ecs::ComponentList> made;
    for (const auto& [name, write] : declaration.components) {
        const ecs::ComponentInfo* info = components.getRegistry().findByName(name);
        if (info == nullptr) {
            return fail(ErrorKind::kInvalidDeclaration,
                        std::format("System '{}': unknown component '{}'", declaration.name, name));
        }
        if (write && (name == ecs::TypeTraits<ecs::Parent>::kName || name == ecs::TypeTraits<ecs::Children>::kName)) {
            return fail(
                ErrorKind::kInvalidDeclaration,
                std::format("System '{}': '{}' cannot be written: use commands:setParent()", declaration.name, name));
        }
        made.first.push_back({.info = info, .write = write});
        made.second.components.push_back({.id = info->type.id, .write = write});
    }
    return made;
}

/// @return The event types the system declared, checked against the world, with the access they ask of the scheduler.
[[nodiscard]] Result<std::pair<std::vector<EventTerm>, ecs::EventList>> makeEvents(
    const ecs::Events& events, const SystemDeclaration& declaration) {
    std::pair<std::vector<EventTerm>, ecs::EventList> made;
    for (const auto& [name, read, send] : declaration.events) {
        const ecs::EventInfo* info = events.getRegistry().findByName(name);
        if (info == nullptr) {
            return fail(ErrorKind::kInvalidDeclaration,
                        std::format("System '{}': unknown event '{}'", declaration.name, name));
        }
        // An event is copied in and out (a script gets a copy, sends a copy), so one that owns memory (a text, a list)
        // is fine as long as it can be copied.
        if (!info->type.copyable) {
            return fail(ErrorKind::kInvalidDeclaration,
                        std::format("System '{}': event '{}' cannot be used by a script: it cannot be copied",
                                    declaration.name, name));
        }
        made.first.push_back({.type = &info->type, .read = read, .send = send});
        made.second.events.push_back({.id = info->type.id, .read = read, .send = send});
    }
    return made;
}

/// @return The engine calls the system declared, found in the world, with the list the scheduler takes their access
/// from. A call no plugin registered is refused (a system that does not run in this App's mode is not made: see
/// makeStandIn()).
[[nodiscard]] Result<std::pair<std::vector<const ecs::CallInfo*>, ecs::CallList>> makeCalls(
    const ecs::App& app, const SystemDeclaration& declaration) {
    std::pair<std::vector<const ecs::CallInfo*>, ecs::CallList> made;
    for (const std::string& name : declaration.calls) {
        const ecs::CallInfo* info = app.getWorld().getCalls().findByName(name);
        if (info == nullptr) {
            return fail(ErrorKind::kInvalidDeclaration,
                        std::format("System '{}': unknown engine call '{}'", declaration.name, name));
        }
        if (std::ranges::find(made.first, info) != made.first.end()) {
            continue;  // listed twice
        }
        made.first.push_back(info);
        made.second.calls.push_back(info->id);
    }
    return made;
}

/// @brief Warns about a system of both sides that writes a server-only component: clients have none of it, so the
/// system finds nothing to write there.
void warnAboutServerOnlyWrites(const ecs::Components& components, const SystemDeclaration& declaration) {
    if (declaration.side != ecs::Side::kBoth) {
        return;
    }
    for (const auto& [kind, component] : declaration.terms) {
        const ecs::ComponentInfo* info = components.getRegistry().findByName(component);
        if (ecs::isWriteTerm(kind) && info != nullptr && info->type.presence == ecs::Presence::kServerOnly) {
            std::cerr << std::format(
                "[Scripting] System '{}' runs on both sides but writes '{}', which is server-only: it cannot write "
                "it on clients\n",
                declaration.name, component);
        }
    }
}

/// @return What `ctx.side` says for a system declared for @p side; none means the server, the ECS default.
[[nodiscard]] std::string_view sideName(const std::optional<ecs::Side> side) noexcept {
    if (side == ecs::Side::kClient) {
        return "client";
    }
    return side == ecs::Side::kBoth ? "both" : "server";
}
}  // namespace

namespace {
/// @return The run condition of the system's state option, none without one, or an error when the machine or the value
/// was not declared (engine.ecs.state).
[[nodiscard]] Result<ecs::System::RunCondition> makeStateCondition(const ecs::World& world,
                                                                   const SystemDeclaration& declaration) {
    if (!declaration.state) {
        return ecs::System::RunCondition{};
    }
    const auto& [state, value] = *declaration.state;
    const auto* states = world.getResources().get<ecs::States>();
    if (states == nullptr || !states->has(state)) {
        return fail(ErrorKind::kInvalidDeclaration,
                    std::format("System '{}': unknown state machine '{}' (declare it with engine.ecs.state)",
                                declaration.name, state));
    }
    if (std::ranges::find(states->getValues(state), value) == states->getValues(state).end()) {
        return fail(ErrorKind::kInvalidDeclaration,
                    std::format("System '{}': state machine '{}' has no value '{}'", declaration.name, state, value));
    }
    switch (declaration.trigger) {
        case StateTrigger::kOnEnter:
            return ecs::onEnter(state, value);
        case StateTrigger::kOnExit:
            return ecs::onExit(state, value);
        case StateTrigger::kInState:
            break;
    }
    return ecs::inState(state, value);
}

/// @return The stand-in of a system that does not run in this App's mode: its name, phase and side, so the systems
/// that run here and are ordered against it find it, as the schedule keeps the other side's systems to order both
/// sides alike. Nothing it names is resolved, its own order included: those may only exist on its side (a client
/// component, an event of the audio plugin, the server's net.applyInputs).
[[nodiscard]] Result<BuiltSystem> makeStandIn(ecs::App& app, const SystemDeclaration& declaration) {
    const ecs::ScriptCallable never{[](const ecs::DynamicQueries /*queries*/, ecs::DynamicResources /*resources*/,
                                       const ecs::DynamicComponents /*components*/, const ecs::DynamicEvents /*events*/,
                                       const ecs::DynamicCalls /*calls*/, const ecs::Res<ecs::Time> /*time*/,
                                       ecs::Commands& /*commands*/) {}};
    try {
        return BuiltSystem{
            .phase = declaration.phase,
            .side = declaration.side,
            .spec = {.system =
                         ecs::System{app.getWorld(), declaration.name, never, ecs::QueryList{}, ecs::ResourceList{},
                                     ecs::ComponentList{}, ecs::EventList{}, ecs::CallList{}}},
        };
    } catch (const ecs::exceptions::ScheduleException& error) {
        return fail(ErrorKind::kRegistration, error.what());
    }
}
}  // namespace

Result<BuiltSystem> makeSystem(ecs::App& app, SystemDeclaration declaration, std::shared_ptr<RuntimeHandle> runtime) {
    const ecs::RunMode mode = app.getSchedules().getRunMode();
    // A predicted server system is built whole on a client too: the client runs it on its own player.
    const bool predictedHere = declaration.predicted && mode == ecs::RunMode::kClient;
    if (!ecs::runsIn(declaration.side.value_or(ecs::Side::kServer), mode) && !predictedHere) {
        return makeStandIn(app, declaration);
    }
    auto& components = app.getWorld().getComponents();
    auto query = makeQuery(components, declaration);
    if (!query) {
        return tl::unexpected{std::move(query.error())};
    }
    auto resources = makeResources(app.getWorld().getResources(), declaration);
    if (!resources) {
        return tl::unexpected{std::move(resources.error())};
    }
    auto entityComponents = makeComponents(components, declaration);
    if (!entityComponents) {
        return tl::unexpected{std::move(entityComponents.error())};
    }
    auto events = makeEvents(app.getWorld().getEvents(), declaration);
    if (!events) {
        return tl::unexpected{std::move(events.error())};
    }
    auto calls = makeCalls(app, declaration);
    if (!calls) {
        return tl::unexpected{std::move(calls.error())};
    }
    auto system = std::make_unique<ScriptSystem>(ScriptSystem{
        .name = declaration.name,
        .run = std::move(declaration.run),
        .terms = makeDataTerms(components, declaration),
        .resources = std::move(resources->first),
        .entityComponents = std::move(entityComponents->first),
        .events = std::move(events->first),
        .calls = std::move(calls->first),
        .clientSide = declaration.side == ecs::Side::kClient,
        .side = sideName(declaration.side),
        .components = &components.getRegistry(),
        .world = &app.getWorld(),
        .runtime = std::move(runtime),
        .scope = std::make_shared<view::ViewScope>(),
    });
    // The body keeps what a run needs; the scope of the views is shared, so commands a script kept can tell the system
    // is gone.
    ecs::ScriptCallable callable{
        [system = std::move(system)](const ecs::DynamicQueries queries, ecs::DynamicResources resources,
                                     const ecs::DynamicComponents components, const ecs::DynamicEvents events,
                                     const ecs::DynamicCalls calls, const ecs::Res<ecs::Time> time,
                                     ecs::Commands& commands) {
            runScriptSystem(*system, queries, resources, components, events, calls, time.get(), commands);
        },
    };
    auto condition = makeStateCondition(app.getWorld(), declaration);
    if (!condition) {
        return tl::unexpected{std::move(condition.error())};
    }
    warnAboutServerOnlyWrites(components, declaration);
    try {
        ecs::System system{app.getWorld(),
                           declaration.name,
                           std::move(callable),
                           ecs::QueryList{std::move(*query)},
                           std::move(resources->second),
                           std::move(entityComponents->second),
                           std::move(events->second),
                           std::move(calls->second)};
        if (*condition) {
            system.setRunCondition(std::move(*condition));
        }
        system.setRunsWhilePaused(declaration.whilePaused);
        system.setPredicted(declaration.predicted);
        system.setGroup(std::move(declaration.group));
        return BuiltSystem{
            .phase = declaration.phase,
            .side = declaration.side,
            .spec =
                {
                    .system = std::move(system),
                    .after = std::move(declaration.after),
                    .before = std::move(declaration.before),
                },
        };
    } catch (const ecs::exceptions::ScheduleException& error) {
        return fail(ErrorKind::kRegistration, error.what());
    }
}

Result<void> registerSystem(ecs::App& app, SystemDeclaration declaration, std::shared_ptr<RuntimeHandle> runtime) {
    auto built = makeSystem(app, std::move(declaration), std::move(runtime));
    if (!built) {
        return tl::unexpected{std::move(built.error())};
    }
    try {
        auto config = app.getSchedules().addSystem(built->phase, std::move(built->spec.system));
        if (const std::optional<ecs::Side> side = built->side) {
            config.setSide(*side);
        }
        for (auto& name : built->spec.after) {
            config.after(std::move(name));
        }
        for (auto& name : built->spec.before) {
            config.before(std::move(name));
        }
    } catch (const ecs::exceptions::ScheduleException& error) {
        return fail(ErrorKind::kRegistration, error.what());
    }
    return {};
}
}  // namespace aylo::scripting::system
