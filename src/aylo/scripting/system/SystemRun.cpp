/*
** EPITECH PROJECT, 2026
** aylo
** File description:
** SystemRun
*/

#include "SystemRun.hpp"

#include <algorithm>
#include <array>
#include <cstddef>
#include <deque>
#include <format>
#include <iostream>
#include <iterator>
#include <memory>
#include <new>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <tl/expected.hpp>
#include <utility>
#include <vector>

#include "ContextTypes.hpp"
#include "EntityComponents.hpp"
#include "aylo/ecs/call/CallInfo.hpp"
#include "aylo/ecs/call/Calls.hpp"
#include "aylo/ecs/call/DynamicCalls.hpp"
#include "aylo/ecs/command/Commands.hpp"
#include "aylo/ecs/entity/Entity.hpp"
#include "aylo/ecs/event/EventInfo.hpp"
#include "aylo/ecs/event/EventRange.hpp"
#include "aylo/ecs/event/Events.hpp"
#include "aylo/ecs/exceptions/CallException.hpp"
#include "aylo/ecs/query/QueryIteration.hpp"
#include "aylo/ecs/query/QueryMatch.hpp"
#include "aylo/ecs/system/DynamicComponents.hpp"
#include "aylo/ecs/system/DynamicEvents.hpp"
#include "aylo/ecs/system/DynamicQueries.hpp"
#include "aylo/ecs/system/DynamicResources.hpp"
#include "aylo/ecs/time/Time.hpp"
#include "aylo/ecs/type/TypeInfo.hpp"
#include "aylo/ecs/world/World.hpp"
#include "aylo/luau/CallContext.hpp"
#include "aylo/luau/Exceptions.hpp"
#include "aylo/luau/Function.hpp"
#include "aylo/luau/Result.hpp"
#include "aylo/luau/Runtime.hpp"
#include "aylo/luau/StackAccess.hpp"
#include "aylo/luau/Table.hpp"
#include "aylo/luau/Userdata.hpp"
#include "aylo/luau/Usertype.hpp"
#include "aylo/luau/Value.hpp"
#include "aylo/luau/ValuePack.hpp"
#include "aylo/scripting/call/EngineCall.hpp"
#include "aylo/scripting/commands/ScriptCommands.hpp"
#include "aylo/scripting/view/ComponentView.hpp"
#include "aylo/scripting/view/FieldAccess.hpp"

namespace aylo::scripting::system {
namespace {
/// @return Storage for one value of `type`, aligned as it requires, holding a copy of @p source (with its copy hook,
/// for a value that owns memory) or, without a source, a value built from its defaults. The value is destroyed with
/// the storage.
[[nodiscard]] std::shared_ptr<std::byte> makeValue(const ecs::TypeInfo& type,
                                                   const std::span<const std::byte> source = {}) {
    const std::align_val_t alignment{std::max<std::size_t>(type.alignment, 1)};
    // NOLINTNEXTLINE(cppcoreguidelines-owning-memory)
    auto* raw = static_cast<std::byte*>(::operator new(std::max<std::size_t>(type.size, 1), alignment));
    try {
        if (!source.empty() && type.hooks.copy != nullptr) {
            type.hooks.copy(raw, source.data(), type.hooks.context);
        } else if (!source.empty()) {
            std::ranges::copy(source, raw);
        } else {
            std::fill_n(raw, type.size, std::byte{0});
            if (type.hooks.construct != nullptr) {
                type.hooks.construct(raw, type.hooks.context);  // the defaults the type's members declare
            }
        }
    } catch (...) {
        ::operator delete(raw, alignment);
        throw;
    }
    return {raw, [alignment, hooks = type.hooks, owner = type.hookContext](std::byte* bytes) {
                if (hooks.destruct != nullptr) {
                    hooks.destruct(bytes, hooks.context);
                }
                ::operator delete(bytes, alignment);
            }};
}

/// @return The value a script gets for the user data it was given, or the error that made it.
[[nodiscard]] luau::Value handOver(luau::Result<luau::Userdata> userdata) {
    if (!userdata) {
        throw luau::exceptions::RuntimeError{std::string{userdata.error().message()}};
    }
    return luau::Value{std::move(*userdata)};
}

/// @return The short key of the view of @p component in `ctx.views`: its name after the last `.`, its first letter
/// in lower case (`aylo.Transform2D`: `transform2D`).
[[nodiscard]] std::string shortKeyOf(const std::string_view component) {
    const std::size_t dot = component.rfind('.');
    std::string key{dot == std::string_view::npos ? component : component.substr(dot + 1)};
    if (!key.empty() && key.front() >= 'A' && key.front() <= 'Z') {
        key.front() = static_cast<char>(key.front() - 'A' + 'a');
    }
    return key;
}

/// @brief The keys of one data term in the table of `ctx.views`.
struct ViewKeys {
    std::string full;       ///< The component's name: `game.Ship`.
    std::string brief;      ///< Its short key: `ship`.
    bool ambiguous{false};  ///< Whether another term has the same short key: it is then not given.
};

/// @brief What the iterators of `ctx.query` and `ctx.views` step: the pass over the matches and the views handed out
/// for each.
class QueryStepper {
  public:
    QueryStepper(ScriptSystem& system, const luau::Runtime& runtime, ecs::QueryIteration iteration)
        : _system{&system},
          _entities{runtime.usertype<ecs::Entity>()},
          _views{runtime.usertype<view::ComponentView>()},
          _iteration{std::move(iteration)},
          _current{_iteration.begin()} {}
    ~QueryStepper() = default;
    // The iterator points into _iteration, so a stepper stays where it is built.
    QueryStepper(const QueryStepper& other) = delete;
    QueryStepper& operator=(const QueryStepper& other) = delete;
    QueryStepper(QueryStepper&& other) = delete;
    QueryStepper& operator=(QueryStepper&& other) = delete;

    /// @brief Pushes the entity and views of the next match, or nothing when there is none (which ends a `for`).
    /// @details Pushed straight onto the stack: this runs once per entity, so a pack of values held through the
    /// registry would cost more than the script's own work.
    void next(luau::Pusher& results) {
        if (!advance()) {
            return;
        }
        ecs::QueryMatch& match = *_current;
        results.userdata(_entities, match.getEntity());
        for (std::size_t index = 0; index < _system->terms.size(); ++index) {
            pushView(match, index, results);
        }
    }

    /// @brief As next(), but pushes the views in one table, by name: `it["game.Ship"]` and `it.ship`. The table is the
    /// same for every match of the run, its fields replaced, so a step makes no table.
    void nextNamed(const luau::Runtime& runtime, luau::Pusher& results) {
        if (!advance()) {
            return;
        }
        if (!_named) {
            makeNamed(runtime);
        }
        ecs::QueryMatch& match = *_current;
        results.userdata(_entities, match.getEntity());
        results.value(luau::Value{*_named});
        for (std::size_t index = 0; index < _system->terms.size(); ++index) {
            const ViewKeys& keys = _keys.at(index);
            pushView(match, index, results);
            const std::array<std::string_view, 2> names{keys.full, keys.brief};
            results.setInTable(std::span{names}.first(keys.ambiguous ? 1 : 2));
        }
    }

  private:
    /// @brief Moves to the next match.
    /// @return Whether there is one.
    bool advance() {
        if (_done) {
            return false;
        }
        if (_started) {
            ++_current;
        }
        _started = true;
        if (_current == ecs::QueryIteration::end()) {
            _done = true;
            return false;
        }
        return true;
    }

    /// @brief Makes the table of ctx.views and the keys of each term. A key it does not have is an error naming the
    /// keys it has, an ambiguous short key one saying which names to use; an optional term the entity lacks reads nil.
    void makeNamed(const luau::Runtime& runtime) {
        for (const auto& term : _system->terms) {
            _keys.push_back({.full = term.info->type.name, .brief = shortKeyOf(term.info->type.name)});
        }
        for (ViewKeys& keys : _keys) {
            keys.ambiguous = std::ranges::count(_keys, keys.brief, &ViewKeys::brief) > 1;
        }
        auto table = luau::Table::create(runtime, 0, static_cast<int>(_keys.size() * 2));
        auto metatable = luau::Table::create(runtime, 0, 2);
        if (!table || !metatable) {
            throw luau::exceptions::RuntimeError{std::string{(table ? metatable.error() : table.error()).message()}};
        }
        auto& index = _functions.emplace_back(luau::Function::create(runtime, std::format("{}.views", _system->name)));
        index.setHandler([this](const luau::CallContext& arguments) { return missingView(arguments); });
        auto& newIndex =
            _functions.emplace_back(luau::Function::create(runtime, std::format("{}.views", _system->name)));
        newIndex.setHandler([this](const luau::CallContext& /*arguments*/) -> luau::ValuePack {
            throw luau::exceptions::RuntimeError{
                std::format("the views of system '{}' are read by name: write the fields of a view (it.ship.speed = 1)",
                            _system->name)};
        });
        for (const auto& [name, function] :
             {std::pair<std::string_view, luau::Function*>{"__index", &index}, {"__newindex", &newIndex}}) {
            if (auto set = metatable->set(name, luau::Value{function->ref()}); !set) {
                throw luau::exceptions::RuntimeError{std::string{set.error().message()}};
            }
        }
        if (auto set = table->setMetatable(*metatable); !set) {
            throw luau::exceptions::RuntimeError{std::string{set.error().message()}};
        }
        _named = std::make_unique<luau::Table>(std::move(*table));
    }

    /// @brief `it[key]` for a key the table does not hold: nil for an optional view the entity lacks, an error
    /// otherwise.
    [[nodiscard]] luau::ValuePack missingView(const luau::CallContext& arguments) const {
        const auto args = arguments.args();
        const auto* key = args.size() > 1 ? std::next(args.begin(), 1)->tryAs<std::string>() : nullptr;
        const std::string wanted = key != nullptr ? *key : std::string{"?"};
        std::string names;
        for (const ViewKeys& keys : _keys) {
            if (keys.full == wanted || (keys.brief == wanted && !keys.ambiguous)) {
                luau::ValuePack pack;
                pack.add(luau::Value{luau::Value::Nil{}});
                return pack;
            }
            if (keys.brief == wanted) {
                names += std::format("{}it[\"{}\"]", names.empty() ? "" : " or ", keys.full);
            }
        }
        if (!names.empty()) {
            throw luau::exceptions::RuntimeError{
                std::format("'{}' names several views of system '{}': use {}", wanted, _system->name, names)};
        }
        for (const ViewKeys& keys : _keys) {
            names += std::format("{}{}", names.empty() ? "" : ", ", keys.ambiguous ? keys.full : keys.brief);
        }
        throw luau::exceptions::RuntimeError{
            std::format("the query of system '{}' has no view '{}' (it has: {})", _system->name, wanted, names)};
    }

    /// @brief Pushes the view of data term `index` of the match, or `nil` when the entity has no such optional
    /// component. A tag the entity has gets a view, with no fields.
    void pushView(ecs::QueryMatch& match, const std::size_t index, luau::Pusher& results) const {
        if (!match.has(index)) {
            results.nil();
            return;
        }
        const auto& [info, readOnly] = _system->terms.at(index);
        std::span<std::byte> bytes;
        if (readOnly) {
            const std::span<const std::byte> read = match.get(index);
            // The view refuses writes, so the bytes are never written through it.
            // NOLINTNEXTLINE(cppcoreguidelines-pro-type-const-cast)
            bytes = {const_cast<std::byte*>(read.data()), read.size()};
        } else {
            bytes = match.getMut(index);
        }
        results.userdata(_views, view::ComponentView{
                                     .type = &info->type,
                                     .bytes = bytes,
                                     .scope = _system->scope,
                                     .generation = _system->scope->generation,
                                     .readOnly = readOnly,
                                 });
    }

    ScriptSystem* _system;                       ///< The system being run.
    luau::Usertype<ecs::Entity> _entities;       ///< Makes the `Entity` of each match.
    luau::Usertype<view::ComponentView> _views;  ///< Makes the views of each match.
    ecs::QueryIteration _iteration;              ///< The pass over the query.
    ecs::QueryIteration::Iterator _current;      ///< The current match of the pass.
    std::unique_ptr<luau::Table> _named;         ///< The table of ctx.views, made at its first step.
    std::vector<ViewKeys> _keys;                 ///< The keys of each data term in it.
    std::deque<luau::Function> _functions;       ///< Its metamethods; a deque keeps them where they are.
    bool _started{false};                        ///< Whether the first match was handed out.
    bool _done{false};                           ///< Whether the pass reached its end.
};

/// @brief What `ctx.events` gives a run: the declared events, the iterators it handed out, and what they need.
class EventsContext {
  public:
    EventsContext(ScriptSystem& system, const luau::Runtime& runtime, const ecs::DynamicEvents& events)
        : _system{&system}, _runtime{&runtime}, _events{events}, _views{runtime.usertype<view::ComponentView>()} {}

    ~EventsContext() = default;
    // The functions it handed out point to it, so it stays where it is built.
    EventsContext(const EventsContext& other) = delete;
    EventsContext& operator=(const EventsContext& other) = delete;
    EventsContext(EventsContext&& other) = delete;
    EventsContext& operator=(EventsContext&& other) = delete;

    /// @brief Builds `ctx.events`: a table with `send` and `read`.
    [[nodiscard]] luau::Result<luau::Table> makeTable() {
        auto table = luau::Table::create(*_runtime, 0, 2);
        if (!table) {
            return table;
        }
        auto& send =
            _functions.emplace_back(luau::Function::create(*_runtime, std::format("{}.events.send", _system->name)));
        send.setHandler([this](const luau::CallContext& arguments) { return this->send(arguments); });
        auto& read =
            _functions.emplace_back(luau::Function::create(*_runtime, std::format("{}.events.read", _system->name)));
        read.setHandler([this](const luau::CallContext& arguments) { return this->read(arguments); });
        if (auto set = table->set("send", luau::Value{send.ref()}); !set) {
            return tl::unexpected{std::move(set.error())};
        }
        if (auto set = table->set("read", luau::Value{read.ref()}); !set) {
            return tl::unexpected{std::move(set.error())};
        }
        return table;
    }

  private:
    /// @brief One pass over the events of a type: what the iterator of `ctx.events.read` steps.
    struct Pass {
        const ecs::TypeInfo* type;          ///< The event type, for its views.
        ecs::RawEventRange::Iterator next;  ///< The next event to hand out.
        ecs::RawEventRange::Iterator end;   ///< One past the last event.
    };

    /// @return The index and term of the system's event called `name`, able to be read (`read`) or sent. One the system
    /// did not declare is discovered and added, or gets the use it lacks; a declared one keeps what it declared.
    /// @throws luau::exceptions::RuntimeError If there is no name, no event has this name, a script cannot use it, or
    /// the system declared it for the other use.
    [[nodiscard]] std::pair<std::size_t, const EventTerm&> find(const luau::CallContext& arguments,
                                                                const std::string_view function,
                                                                const bool read) const {
        const auto* name = arguments.argCount() > 0 ? arguments.args().front().tryAs<std::string>() : nullptr;
        if (name == nullptr) {
            throw luau::exceptions::RuntimeError{std::format("events.{} expects the name of an event", function)};
        }
        auto& terms = _system->events;
        const auto found = std::ranges::find(terms, *name, [](const EventTerm& term) { return term.type->name; });
        if (found == terms.end()) {
            const ecs::EventInfo* info = _system->world->getEvents().getRegistry().findByName(*name);
            if (info == nullptr) {
                throw luau::exceptions::RuntimeError{
                    std::format("unknown event '{}' (system '{}')", *name, _system->name)};
            }
            if (!info->type.copyable) {
                throw luau::exceptions::RuntimeError{
                    std::format("event '{}' cannot be used by a script: it cannot be copied", *name)};
            }
            const std::size_t index = _events.add(info->type.id, read, !read);
            terms.push_back({.type = &info->type, .read = read, .send = !read, .discovered = true});
            return {index, terms.at(index)};
        }
        const auto index = static_cast<std::size_t>(std::distance(terms.begin(), found));
        if (found->discovered && !(read ? found->read : found->send)) {
            static_cast<void>(_events.add(found->type->id, read, !read));
            (read ? found->read : found->send) = true;
        }
        return {index, *found};
    }

    /// @brief `ctx.events.send(name, fields)`: sends an event with its defaults and the fields written over them.
    luau::ValuePack send(const luau::CallContext& arguments) {
        const auto [index, term] = find(arguments, "send", false);
        if (!term.send) {
            throw luau::exceptions::RuntimeError{
                std::format("event '{}' is declared to be read by system '{}', not sent: list it under 'events.send'",
                            term.type->name, _system->name)};
        }
        const luau::Table* fields = nullptr;
        if (arguments.argCount() > 1 && !std::next(arguments.args().begin())->is<luau::Value::Nil>()) {
            fields = std::next(arguments.args().begin())->tryAs<luau::Table>();
            if (fields == nullptr) {
                throw luau::exceptions::RuntimeError{"events.send expects a table of fields as its second argument"};
            }
        }
        // Built from its defaults, then copied into the queue: the storage destroys this one.
        const std::shared_ptr<std::byte> storage = makeValue(*term.type);
        const std::span<std::byte> bytes{storage.get(), term.type->size};
        if (fields != nullptr) {
            if (auto filled = view::fillFromTable(*term.type, *fields, bytes, _system->runtime->assets); !filled) {
                throw luau::exceptions::RuntimeError{std::string{filled.error().message()}};
            }
        }
        if (!_events.send(index, bytes)) {
            throw luau::exceptions::RuntimeError{std::format("event '{}' cannot be sent", term.type->name)};
        }
        return {};
    }

    /// @brief `ctx.events.read(name)`: an iterator over the events of the type not read yet.
    luau::ValuePack read(const luau::CallContext& arguments) {
        const auto [index, term] = find(arguments, "read", true);
        if (!term.read) {
            throw luau::exceptions::RuntimeError{
                std::format("event '{}' is declared to be sent by system '{}', not read: list it under 'events.read'",
                            term.type->name, _system->name)};
        }
        const ecs::RawEventRange range = _events.read(index);
        auto& pass = _passes.emplace_back(Pass{.type = term.type, .next = range.begin(), .end = range.end()});
        auto& iterator =
            _functions.emplace_back(luau::Function::create(*_runtime, std::format("{}.read", term.type->name)));
        iterator.setHandler([this, &pass](const luau::CallContext& /*arguments*/) { return step(pass); });
        luau::ValuePack pack;
        pack.add(luau::Value{iterator.ref()});
        return pack;
    }

    /// @return A view of the next event of the pass, or an empty pack when there is none (which ends a `for`).
    luau::ValuePack step(Pass& pass) {
        if (pass.next == pass.end) {
            return {};
        }
        const std::span<const std::byte> read = *pass.next;
        ++pass.next;
        // The view owns a copy: a send of the same type during the pass can grow the queue and move the original. An
        // event that owns memory (a text) is copied with its copy hook, never as bytes.
        const std::shared_ptr<std::byte> storage = makeValue(*pass.type, read);
        const std::span<std::byte> bytes{storage.get(), read.size()};
        luau::ValuePack pack;
        pack.add(handOver(_views.create(view::ComponentView{
            .type = pass.type,
            .bytes = bytes,
            .scope = _system->scope,
            .generation = _system->scope->generation,
            .readOnly = true,
            .storage = storage,
        })));
        return pack;
    }

    ScriptSystem* _system;                       ///< The system being run.
    const luau::Runtime* _runtime;               ///< The runtime the functions are made in.
    ecs::DynamicEvents _events;                  ///< The events of the run.
    luau::Usertype<view::ComponentView> _views;  ///< Makes the views of the events read.
    std::deque<luau::Function> _functions;       ///< `send`, `read` and the iterators handed out; a deque keeps
                                                 ///< their addresses.
    std::deque<Pass> _passes;                    ///< What each iterator steps.
};

/// @brief `ctx.call(name, fields)`: makes an engine call. One the system did not declare is discovered and added to it.
[[nodiscard]] luau::ValuePack makeCall(ScriptSystem& system, const luau::Runtime& runtime,
                                       const ecs::DynamicCalls& calls, const luau::CallContext& arguments) {
    const auto* name = arguments.argCount() > 0 ? arguments.args().front().tryAs<std::string>() : nullptr;
    if (name == nullptr) {
        throw luau::exceptions::RuntimeError{"ctx.call expects the name of an engine call"};
    }
    auto found =
        std::ranges::find(system.calls, *name, [](const ecs::CallInfo* info) { return std::string_view{info->name}; });
    if (found == system.calls.end()) {
        const ecs::CallInfo* info = system.world->getCalls().findByName(*name);
        if (info == nullptr) {
            throw luau::exceptions::RuntimeError{
                std::format("unknown engine call '{}' (system '{}')", *name, system.name)};
        }
        try {
            static_cast<void>(calls.add(info->id));
        } catch (const ecs::exceptions::CallException& error) {
            throw luau::exceptions::RuntimeError{error.what()};
        }
        system.calls.push_back(info);
        found = std::prev(system.calls.end());
    }
    const auto index = static_cast<std::size_t>(std::distance(system.calls.begin(), found));
    const luau::Value* fields = arguments.argCount() > 1 ? &*std::next(arguments.args().begin()) : nullptr;
    return call::callEngine(
        runtime, **found, fields,
        [&calls, index](const std::span<const std::byte> bytes, const std::span<std::byte> result) {
            calls.invoke(index, bytes, result);
        },
        system.runtime->assets);
}

/// @brief Builds `ctx` and calls `run` with it.
[[nodiscard]] luau::Result<> call(ScriptSystem& system, const luau::Runtime& runtime,
                                  const ecs::DynamicQueries& queries, ecs::DynamicResources& resources,
                                  const ecs::DynamicComponents& components, const ecs::DynamicEvents& events,
                                  const ecs::DynamicCalls& calls, const ecs::Time& time, ecs::Commands& commands) {
    // The iterator is a native function: it must stay alive while `run` can call it.
    // A system without query terms has no query: its iterator ends at once.
    std::optional<QueryStepper> stepper;
    if (queries.getCount() > 0) {
        stepper.emplace(system, runtime, queries.iter(0));
    }
    auto iterator = luau::Function::create(runtime, std::format("{}.query", system.name));
    iterator.setRawHandler([&stepper](luau::Pusher& results) {
        if (stepper) {
            stepper->next(results);
        }
    });
    auto views = luau::Function::create(runtime, std::format("{}.views", system.name));
    views.setRawHandler([&stepper, &runtime](luau::Pusher& results) {
        if (stepper) {
            stepper->nextNamed(runtime, results);
        }
    });

    auto recorder = runtime.usertype<commands::ScriptCommands>().create(commands::ScriptCommands{
        .commands = &commands,
        .layouts = system.runtime->components,
        .registry = system.components,
        .clientSide = system.clientSide,
        .assets = system.runtime->assets,
        .scope = system.scope,
        .generation = system.scope->generation,
    });
    if (!recorder) {
        return tl::unexpected{std::move(recorder.error())};
    }

    auto resourcesHandle = runtime.usertype<ResourcesHandle>().create(ResourcesHandle{
        .system = &system,
        .resources = &resources,
        .scope = system.scope,
        .generation = system.scope->generation,
    });
    if (!resourcesHandle) {
        return tl::unexpected{std::move(resourcesHandle.error())};
    }
    EventsContext eventsContext{system, runtime, events};
    auto eventsTable = eventsContext.makeTable();
    if (!eventsTable) {
        return tl::unexpected{std::move(eventsTable.error())};
    }
    auto engineCall = luau::Function::create(runtime, std::format("{}.call", system.name));
    engineCall.setHandler([&system, &runtime, &calls](const luau::CallContext& arguments) {
        return makeCall(system, runtime, calls, arguments);
    });
    auto get = luau::Function::create(runtime, std::format("{}.get", system.name));
    get.setHandler([&system, &runtime, &components](const luau::CallContext& arguments) {
        return getComponent(system, runtime, components, arguments);
    });
    auto has = luau::Function::create(runtime, std::format("{}.has", system.name));
    has.setHandler([&system, &components](const luau::CallContext& arguments) {
        return hasComponent(system, components, arguments);
    });
    auto parent = luau::Function::create(runtime, std::format("{}.getParent", system.name));
    parent.setHandler([&system, &runtime, &components](const luau::CallContext& arguments) {
        return getParent(system, runtime, components, arguments);
    });
    auto children = luau::Function::create(runtime, std::format("{}.getChildren", system.name));
    children.setHandler([&system, &runtime, &components](const luau::CallContext& arguments) {
        return getChildren(system, runtime, components, arguments);
    });
    auto enabled = luau::Function::create(runtime, std::format("{}.isEnabled", system.name));
    enabled.setHandler([&system, &components](const luau::CallContext& arguments) {
        return isEnabled(system, components, arguments);
    });
    auto timeTable = luau::Table::create(runtime, 0, 5);
    if (!timeTable) {
        return tl::unexpected{std::move(timeTable.error())};
    }
    for (const auto& [name, value] : {
             std::pair<std::string_view, double>{"delta", static_cast<double>(time.delta)},
             {"fixedDelta", static_cast<double>(time.fixedDelta)},
             {"elapsed", time.elapsed},
             {"tick", static_cast<double>(time.tick)},
             {"alpha", static_cast<double>(time.alpha)},
         }) {
        if (auto set = timeTable->set(name, luau::Value{value}); !set) {
            return set;
        }
    }
    auto ctx = luau::Table::create(runtime, 0, 15);
    if (!ctx) {
        return tl::unexpected{std::move(ctx.error())};
    }
    for (const auto& [name, value] : {
             std::pair<std::string_view, luau::Value>{"query", luau::Value{iterator.ref()}},
             {"views", luau::Value{views.ref()}},
             {"delta", luau::Value{static_cast<double>(time.delta)}},
             {"fixedDelta", luau::Value{static_cast<double>(time.fixedDelta)}},
             {"time", luau::Value{*timeTable}},
             {"commands", luau::Value{std::move(*recorder)}},
             {"resources", luau::Value{std::move(*resourcesHandle)}},
             {"events", luau::Value{*eventsTable}},
             {"call", luau::Value{engineCall.ref()}},
             {"get", luau::Value{get.ref()}},
             {"has", luau::Value{has.ref()}},
             {"getParent", luau::Value{parent.ref()}},
             {"getChildren", luau::Value{children.ref()}},
             {"isEnabled", luau::Value{enabled.ref()}},
             {"side", luau::Value{std::string{system.side}}},
         }) {
        if (auto set = ctx->set(name, value); !set) {
            return set;
        }
    }
    luau::ValuePack arguments;
    arguments.add(luau::Value{*ctx});
    auto results = luau::Function::fromRef(system.run, system.name).call(arguments);
    if (!results) {
        return tl::unexpected{std::move(results.error())};
    }
    return {};
}
}  // namespace

void runScriptSystem(ScriptSystem& system, const ecs::DynamicQueries& queries, ecs::DynamicResources& resources,
                     const ecs::DynamicComponents& components, const ecs::DynamicEvents& events,
                     const ecs::DynamicCalls& calls, const ecs::Time& time, ecs::Commands& commands) {
    const luau::Runtime* const runtime = system.runtime->runtime;
    if (runtime == nullptr) {
        return;  // the host is gone, and the script with it
    }
    const auto result = call(system, *runtime, queries, resources, components, events, calls, time, commands);
    ++system.scope->generation;  // every view of this run dies, even when it failed
    if (!result) {
        std::cerr << std::format("[ScriptSystem] '{}' failed, skipped this tick: {}\n", system.name,
                                 result.error().message());
    }
}
}  // namespace aylo::scripting::system
