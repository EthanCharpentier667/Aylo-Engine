/*
** EPITECH PROJECT, 2026
** aylo
** File description:
** ScriptCommands
*/

#include "ScriptCommands.hpp"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <format>
#include <memory>
#include <new>
#include <optional>
#include <span>
#include <string>
#include <tl/expected.hpp>
#include <utility>
#include <vector>

#include "aylo/ecs/component/ComponentInfo.hpp"
#include "aylo/ecs/entity/Entity.hpp"
#include "aylo/ecs/hierarchy/Children.hpp"
#include "aylo/ecs/hierarchy/Parent.hpp"
#include "aylo/ecs/type/Field.hpp"
#include "aylo/ecs/type/TypeHooks.hpp"
#include "aylo/ecs/type/TypeInfo.hpp"
#include "aylo/ecs/type/TypeTraits.hpp"
#include "aylo/luau/Exceptions.hpp"
#include "aylo/luau/Result.hpp"
#include "aylo/luau/Table.hpp"
#include "aylo/luau/Userdata.hpp"
#include "aylo/luau/Value.hpp"
#include "aylo/scripting/view/FieldAccess.hpp"

namespace aylo::scripting::commands {
namespace {
/// @brief Frees storage allocated with the alignment it was allocated with.
struct AlignedDelete {
    std::size_t alignment{1};  ///< The alignment of the allocation.

    void operator()(std::byte* storage) const noexcept { ::operator delete(storage, std::align_val_t{alignment}); }
};

/// @brief A default-constructed value of a C++ component with lifecycle hooks (a `std::string` field...), in storage
/// aligned for it, destroyed with it: the live value `Commands::add()` copies through the type's copy hook.
class LiveValue {
  public:
    /// @brief Allocates the value and constructs it with the type's construct hook, which must be set.
    explicit LiveValue(const ecs::TypeInfo& type)
        : _hooks{type.hooks},
          _hookContext{type.hookContext},
          _size{type.size},
          _storage{static_cast<std::byte*>(::operator new(type.size, std::align_val_t{type.alignment})),
                   AlignedDelete{.alignment = type.alignment}} {
        type.hooks.construct(_storage.get(),
                             type.hooks.context);  // if it throws, the storage is freed and nothing is destroyed
    }

    ~LiveValue() {
        if (_storage != nullptr && _hooks.destruct != nullptr) {
            _hooks.destruct(_storage.get(), _hooks.context);
        }
    }
    LiveValue(const LiveValue& other) = delete;
    LiveValue& operator=(const LiveValue& other) = delete;
    LiveValue(LiveValue&& other) noexcept = default;   // the moved-from value has no storage left to destroy
    LiveValue& operator=(LiveValue&& other) = delete;  // would free the old storage without destroying its value

    /// @return The bytes of the value.
    [[nodiscard]] std::span<std::byte> bytes() noexcept { return {_storage.get(), _size}; }

  private:
    ecs::TypeHooks _hooks;                               ///< The type's hooks: its destruct hook is null if trivial.
    std::shared_ptr<const void> _hookContext;            ///< Keeps `_hooks.context` alive.
    std::size_t _size;                                   ///< The type's size.
    std::unique_ptr<std::byte, AlignedDelete> _storage;  ///< The value; null once moved from.
};

/// @brief A component value ready to be recorded.
struct Built {
    ecs::ComponentId id{};  ///< The component.
    std::vector<std::byte>
        bytes;  ///< A plain-data value: its defaults with the fields of the script written over them.
    std::optional<LiveValue> live;           ///< A value with lifecycle hooks instead, filled the same way.
    std::span<const ecs::FieldInfo> fields;  ///< The component's fields, as scripts name them.

    /// @return The bytes of the value, plain or live.
    [[nodiscard]] std::span<std::byte> value() noexcept { return live ? live->bytes() : std::span<std::byte>{bytes}; }
};

/// @brief Raises a Luau error unless the handle can still be used.
void checkAlive(const ScriptCommands& handle) {
    const auto scope = handle.scope.lock();
    if (scope == nullptr || scope->generation != handle.generation) {
        throw luau::exceptions::RuntimeError{
            "the commands are no longer valid: they only live during the run that received them"};
    }
}

/// @return A C++ component of the world a script can build: plain data, or with a default constructor (components are
/// copyable, which `Commands::add()` needs).
/// @throws luau::exceptions::RuntimeError If the world has no such component, it owns memory but has no default
/// constructor or cannot be copied, or the system runs on clients and the component is replicated or server-only.
[[nodiscard]] const ecs::ComponentInfo& requireEngineComponent(const ScriptCommands& handle, const std::string& name) {
    const ecs::ComponentInfo* info = handle.registry != nullptr ? handle.registry->findByName(name) : nullptr;
    if (info == nullptr) {
        throw luau::exceptions::RuntimeError{
            std::format("unknown component '{}': no script declared it and the world has none", name)};
    }
    const ecs::TypeHooks& hooks = info->type.hooks;
    const bool plain = hooks.destruct == nullptr && hooks.move == nullptr && hooks.copy == nullptr;
    if (!plain && hooks.construct == nullptr) {  // a plain one without the hook starts from zeroes
        throw luau::exceptions::RuntimeError{
            std::format("cannot add '{}': it has no default constructor to start from", name)};
    }
    if (!plain && hooks.copy == nullptr) {  // Commands::add() copies it: without the hook it would be memcpy'd
        throw luau::exceptions::RuntimeError{std::format("cannot add '{}': it owns memory but cannot be copied", name)};
    }
    if (handle.clientSide &&
        (info->type.replication != ecs::ReplicationMode::kNone || info->type.presence == ecs::Presence::kServerOnly)) {
        throw luau::exceptions::RuntimeError{
            std::format("a client system cannot add '{}': it is replicated or server-only", name)};
    }
    return *info;
}

/// @return The bytes of a default-constructed value of a plain-data C++ type.
[[nodiscard]] std::vector<std::byte> defaultsOf(const ecs::TypeInfo& type) {
    std::vector<std::byte> bytes(type.size);
    if (type.hooks.construct != nullptr && !bytes.empty()) {
        type.hooks.construct(bytes.data(), type.hooks.context);
    }
    return bytes;
}

/// @return A default-constructed value of a C++ component: its bytes if it is plain data, a live value otherwise.
[[nodiscard]] Built defaultsOf(const ecs::ComponentInfo& info) {
    const ecs::TypeHooks& hooks = info.type.hooks;
    if (hooks.destruct == nullptr && hooks.move == nullptr && hooks.copy == nullptr) {
        return Built{.id = info.type.id, .bytes = defaultsOf(info.type), .live = std::nullopt};
    }
    return Built{.id = info.type.id, .bytes = {}, .live = std::make_optional<LiveValue>(info.type)};
}

/// @return The value a script builds a component from: its declared defaults, or a default-constructed value of a C++
/// component, or of a script component with lists, whose values own memory; with the component's fields.
/// @throws luau::exceptions::RuntimeError If the component is unknown or refused.
[[nodiscard]] Built startOf(const ScriptCommands& handle, const std::string& name) {
    const auto layout = handle.layouts->find(name);
    if (layout == handle.layouts->end()) {
        const ecs::ComponentInfo& info = requireEngineComponent(handle, name);
        Built built = defaultsOf(info);
        built.fields = info.type.fields;
        return built;
    }
    if (handle.clientSide && !layout->second.clientWritable) {
        throw luau::exceptions::RuntimeError{
            std::format("a client system cannot add '{}': it is replicated or server-only", name)};
    }
    if (!layout->second.hasLists) {
        return Built{.id = layout->second.id,
                     .bytes = layout->second.defaults,
                     .live = std::nullopt,
                     .fields = layout->second.fields};
    }
    // Its values own their lists: built live, as a C++ type's.
    const ecs::ComponentInfo* info = handle.registry != nullptr ? handle.registry->findByName(name) : nullptr;
    if (info == nullptr) {
        throw luau::exceptions::RuntimeError{std::format("cannot build '{}': the world does not know it", name)};
    }
    Built built = defaultsOf(*info);
    built.fields = layout->second.fields;
    return built;
}

/// @brief Builds the value of a component from its defaults and the fields of a table.
/// @throws luau::exceptions::RuntimeError If the component is unknown or refused, or a field is refused.
[[nodiscard]] Built build(const ScriptCommands& handle, const std::string& name, const luau::Table* fields) {
    Built built = startOf(handle, name);
    if (fields != nullptr) {
        ecs::TypeInfo description;
        description.name = name;
        description.fields.assign(built.fields.begin(), built.fields.end());
        if (auto filled = view::fillFromTable(description, *fields, built.value(), handle.assets); !filled) {
            throw luau::exceptions::RuntimeError{std::string{filled.error().message()}};
        }
    }
    return built;
}

/// @brief One field a patch writes, copied out of the value the script's table built.
struct FieldWrite {
    std::uint32_t offset{0};               ///< Where the field is in the component's value.
    const ecs::ListAccess* list{nullptr};  ///< Assigns a list field (a `std::vector`, a `std::string`); null: bytes.
    std::vector<std::byte> bytes;          ///< The field's bytes, or the values of its list.
};

/// @return The fields the table `fields` names, with their values taken from `built`, which it filled.
/// @throws luau::exceptions::RuntimeError If the table cannot be read.
[[nodiscard]] std::vector<FieldWrite> writesOf(Built& built, const luau::Table& fields) {
    auto entries = fields.entries();
    if (!entries) {
        throw luau::exceptions::RuntimeError{std::string{entries.error().message()}};
    }
    const std::span<std::byte> value = built.value();
    std::vector<FieldWrite> writes;
    for (const auto& [key, unused] : *entries) {
        const auto* name = key.tryAs<std::string>();
        const auto field =
            name == nullptr ? built.fields.end() : std::ranges::find(built.fields, *name, &ecs::FieldInfo::name);
        if (field == built.fields.end()) {
            continue;  // fillFromTable() refused anything else already
        }
        const std::span<std::byte> bytes = value.subspan(field->offset);
        if (field->list != nullptr) {
            const std::span<const std::byte> elements = field->list->elements(bytes.data());
            writes.push_back(FieldWrite{.offset = field->offset,
                                        .list = field->list,
                                        .bytes = std::vector<std::byte>{elements.begin(), elements.end()}});
        } else {
            const std::span<std::byte> scalar =
                bytes.first(static_cast<std::size_t>(ecs::getFieldLayout(field->type).size) * field->count);
            writes.push_back(FieldWrite{.offset = field->offset,
                                        .list = nullptr,
                                        .bytes = std::vector<std::byte>{scalar.begin(), scalar.end()}});
        }
    }
    return writes;
}

/// @return The entity a script handed over, or a Luau error if the value is not an `Entity`.
[[nodiscard]] ecs::Entity toEntity(const luau::Userdata& userdata) {
    const auto* entity = userdata.tryAs<ecs::Entity>();
    if (entity == nullptr) {
        throw luau::exceptions::RuntimeError{"expected an Entity"};
    }
    return *entity;
}
/// @brief Writes the fields of a patch over the current value of the component.
void applyWrites(const std::vector<FieldWrite>& writes, std::span<std::byte> current) {
    for (const FieldWrite& write : writes) {
        std::byte* field = current.subspan(write.offset).data();
        if (write.list != nullptr) {
            write.list->assign(field, write.bytes);
        } else {
            std::memcpy(field, write.bytes.data(), write.bytes.size());
        }
    }
}

/// @brief `commands:patch(entity, name, fields)`: records writing the fields of the table over the entity's value at
/// the flush.
void recordPatch(const ScriptCommands& handle, const luau::Userdata& entity, const std::string& name,
                 const luau::Table& fields) {
    checkAlive(handle);
    const ecs::Entity target = toEntity(entity);
    Built value = build(handle, name, &fields);
    const bool recorded = handle.commands->patch(
        target, value.id,
        [writes = writesOf(value, fields)](std::span<std::byte> current) { applyWrites(writes, current); });
    if (!recorded) {
        throw luau::exceptions::RuntimeError{std::format("cannot patch '{}': use setParent and removeParent", name)};
    }
}
/// @brief `commands:remove(entity, name)`: records removing the component from the entity at the flush. Nothing
/// happens then if the entity does not have it.
/// @throws luau::exceptions::RuntimeError If no component has this name, it is the hierarchy, or the system runs on
/// clients and the component is replicated or server-only.
void recordRemove(const ScriptCommands& handle, const luau::Userdata& entity, const std::string& name) {
    checkAlive(handle);
    const ecs::Entity target = toEntity(entity);
    if (name == ecs::TypeTraits<ecs::Parent>::kName || name == ecs::TypeTraits<ecs::Children>::kName) {
        throw luau::exceptions::RuntimeError{std::format("cannot remove '{}': use removeParent", name)};
    }
    const auto layout = handle.layouts->find(name);
    const ecs::ComponentInfo* info = handle.registry != nullptr ? handle.registry->findByName(name) : nullptr;
    if (info == nullptr) {
        throw luau::exceptions::RuntimeError{
            std::format("unknown component '{}': no script declared it and the world has none", name)};
    }
    const bool clientWritable = layout != handle.layouts->end()
                                    ? layout->second.clientWritable
                                    : info->type.replication == ecs::ReplicationMode::kNone &&
                                          info->type.presence != ecs::Presence::kServerOnly;
    if (handle.clientSide && !clientWritable) {
        throw luau::exceptions::RuntimeError{
            std::format("a client system cannot remove '{}': it is replicated or server-only", name)};
    }
    static_cast<void>(handle.commands->remove(target, info->type.id));
}
}  // namespace

luau::Result<> registerCommandsType(luau::Runtime& runtime) {
    const auto entities = runtime.usertype<ecs::Entity>();
    auto commandsType = runtime.usertype<ScriptCommands>("Commands");
    if (!commandsType) {
        return tl::unexpected{std::move(commandsType.error())};
    }
    commandsType
        ->method("spawn",
                 [entities](const ScriptCommands& handle, const std::optional<luau::Table>& components) {
                     checkAlive(handle);
                     std::vector<Built> values;
                     if (components) {
                         auto entries = components->entries();
                         if (!entries) {
                             throw luau::exceptions::RuntimeError{std::string{entries.error().message()}};
                         }
                         for (const auto& [key, value] : *entries) {
                             const auto* name = key.tryAs<std::string>();
                             const auto* fields = value.tryAs<luau::Table>();
                             if (name == nullptr || fields == nullptr) {
                                 throw luau::exceptions::RuntimeError{
                                     "spawn expects a table of component names and tables of fields"};
                             }
                             values.push_back(build(handle, *name, fields));
                         }
                     }
                     // Everything is checked: nothing is recorded, nor an entity reserved, by a call that fails.
                     const auto commands = handle.commands->spawn();
                     for (Built& value : values) {
                         handle.commands->add(commands.getEntity(), value.id, value.value());  // copies the value
                     }
                     auto created = entities.create(commands.getEntity());
                     if (!created) {
                         handle.commands->despawn(commands.getEntity());  // do not leave the reserved entity behind
                         throw luau::exceptions::RuntimeError{std::string{created.error().message()}};
                     }
                     return luau::Value{std::move(*created)};
                 })
        .method("add",
                [](const ScriptCommands& handle, const luau::Userdata& entity, const std::string& name,
                   const std::optional<luau::Table>& fields) {
                    checkAlive(handle);
                    const ecs::Entity target = toEntity(entity);
                    Built value = build(handle, name, fields ? &*fields : nullptr);
                    handle.commands->add(target, value.id, value.value());  // copies the value
                })
        .method("patch", &recordPatch)
        .method("remove", &recordRemove)
        .method("setParent",
                [](const ScriptCommands& handle, const luau::Userdata& child, const luau::Userdata& parent) {
                    checkAlive(handle);
                    handle.commands->add(toEntity(child), ecs::Parent{.entity = toEntity(parent)});
                })
        .method("removeParent",
                [](const ScriptCommands& handle, const luau::Userdata& child) {
                    checkAlive(handle);
                    handle.commands->remove<ecs::Parent>(toEntity(child));
                })
        .method("despawn",
                [](const ScriptCommands& handle, const luau::Userdata& entity) {
                    checkAlive(handle);
                    handle.commands->despawn(toEntity(entity));
                })
        .tostring([](const ScriptCommands& /*handle*/) { return std::string{"Commands"}; });
    return {};
}
}  // namespace aylo::scripting::commands
