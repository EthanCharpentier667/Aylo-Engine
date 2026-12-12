/*
** EPITECH PROJECT, 2026
** aylo
** File description:
** NodeReference
*/

#include "NodeReference.hpp"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <functional>
#include <optional>
#include <span>
#include <vector>

#include "aylo/ecs/component/ComponentInfo.hpp"
#include "aylo/ecs/component/Components.hpp"
#include "aylo/ecs/entity/Entity.hpp"
#include "aylo/ecs/type/Field.hpp"
#include "aylo/ecs/type/TypeInfo.hpp"
#include "plugins/capsule/Capsule.hpp"
#include "plugins/capsule/ComponentValues.hpp"

namespace aylo::plugins::capsule {
namespace {
/// @brief A value of a type, built in aligned storage by copying another with the type's hooks, destroyed with it.
class LiveCopy {
  public:
    LiveCopy(const ecs::TypeInfo& type, std::span<const std::byte> source)
        : _type{&type}, _storage(((type.size + sizeof(std::max_align_t) - 1) / sizeof(std::max_align_t)) + 1) {
        if (_type->hooks.copy != nullptr) {
            _type->hooks.copy(_storage.data(), source.data(), _type->hooks.context);
        } else {
            std::memcpy(_storage.data(), source.data(), _type->size);
        }
    }
    ~LiveCopy() {
        if (_type->hooks.destruct != nullptr) {
            _type->hooks.destruct(_storage.data(), _type->hooks.context);
        }
    }
    LiveCopy(const LiveCopy& other) = delete;
    LiveCopy& operator=(const LiveCopy& other) = delete;
    LiveCopy(LiveCopy&& other) = delete;
    LiveCopy& operator=(LiveCopy&& other) = delete;

    /// @return The value's bytes, the type's size.
    [[nodiscard]] std::span<std::byte> getBytes() noexcept {
        return std::as_writable_bytes(std::span{_storage}).first(_type->size);
    }

  private:
    const ecs::TypeInfo* _type;              ///< The value's type.
    std::vector<std::max_align_t> _storage;  ///< Aligned for any type; the value lives at its start.
};

/// @brief Passes the entities of @p bytes (packed one after the other) through @p map.
/// @return Whether one changed.
bool mapPacked(std::span<std::byte> bytes, const EntityMap& map) {
    bool changed = false;
    for (std::size_t at = 0; at + sizeof(ecs::Entity) <= bytes.size(); at += sizeof(ecs::Entity)) {
        ecs::Entity entity;
        std::memcpy(&entity, bytes.subspan(at).data(), sizeof(entity));
        const ecs::Entity mapped = map(entity);
        if (mapped != entity) {
            std::memcpy(bytes.subspan(at).data(), &mapped, sizeof(mapped));
            changed = true;
        }
    }
    return changed;
}

/// @brief Passes the entities of a value of @p type through @p map, in place.
/// @return Whether one changed.
bool mapValue(const ecs::TypeInfo& type, std::span<std::byte> value, const EntityMap& map) {
    bool changed = false;
    for (const ecs::FieldInfo& field : type.fields) {
        if (field.type != ecs::FieldType::kEntity) {
            continue;
        }
        void* where = value.subspan(field.offset).data();
        if (field.list == nullptr) {
            changed = mapPacked(value.subspan(field.offset, field.count * sizeof(ecs::Entity)), map) || changed;
            continue;
        }
        const std::span<const std::byte> elements = field.list->elements(where);
        std::vector<std::byte> copy{elements.begin(), elements.end()};
        if (mapPacked(copy, map)) {
            field.list->assign(where, copy);
            changed = true;
        }
    }
    return changed;
}
}  // namespace

std::uint32_t capsuleBitsOf(const CapsuleId capsule) noexcept {
    return static_cast<std::uint32_t>(capsule.value) & ~kNodeReferenceTag;
}

ecs::Entity makeNodeReference(const CapsuleId capsule, const std::uint32_t node) noexcept {
    return ecs::Entity{node, kNodeReferenceTag | capsuleBitsOf(capsule)};
}

std::optional<NodeReference> readNodeReference(const ecs::Entity entity) noexcept {
    if ((entity.getGeneration() & kNodeReferenceTag) == 0) {
        return std::nullopt;
    }
    return NodeReference{.capsuleBits = entity.getGeneration() & ~kNodeReferenceTag, .node = entity.getIndex()};
}

std::optional<std::uint32_t> referencedNode(const ecs::Entity entity, const CapsuleId capsule) noexcept {
    const std::optional<NodeReference> reference = readNodeReference(entity);
    if (!reference || reference->capsuleBits != capsuleBitsOf(capsule)) {
        return std::nullopt;
    }
    return reference->node;
}

bool holdsEntities(const ecs::TypeInfo& type) noexcept {
    return std::ranges::any_of(type.fields,
                               [](const ecs::FieldInfo& field) { return field.type == ecs::FieldType::kEntity; });
}

void withMappedEntities(const ecs::TypeInfo& type, std::span<const std::byte> value, const EntityMap& map,
                        const std::function<void(std::span<const std::byte>)>& use) {
    if (!holdsEntities(type)) {
        use(value);
        return;
    }
    LiveCopy copy{type, value};
    if (!mapValue(type, copy.getBytes(), map)) {
        use(value);
        return;
    }
    use(copy.getBytes());
}

bool mapEntities(ComponentValues& values, const ecs::Components& components, const EntityMap& map) {
    bool changed = false;
    // Setting a value again keeps its place among the others.
    for (std::size_t index = 0; index < values.getCount(); ++index) {
        const ecs::TypeInfo& type = values.getType(index);
        if (!holdsEntities(type)) {
            continue;
        }
        const ecs::ComponentId id = values.getId(index);
        LiveCopy copy{type, values.getValue(index)};
        if (mapValue(type, copy.getBytes(), map)) {
            values.set(components, id, copy.getBytes());
            changed = true;
        }
    }
    return changed;
}

void forEachEntity(const ComponentValues& values, const std::function<void(ecs::Entity)>& visit) {
    for (std::size_t index = 0; index < values.getCount(); ++index) {
        const ecs::TypeInfo& type = values.getType(index);
        if (!holdsEntities(type)) {
            continue;
        }
        const std::span<const std::byte> value = values.getValue(index);
        for (const ecs::FieldInfo& field : type.fields) {
            if (field.type != ecs::FieldType::kEntity) {
                continue;
            }
            const std::span<const std::byte> packed =
                field.list != nullptr ? field.list->elements(value.subspan(field.offset).data())
                                      : value.subspan(field.offset, field.count * sizeof(ecs::Entity));
            for (std::size_t at = 0; at + sizeof(ecs::Entity) <= packed.size(); at += sizeof(ecs::Entity)) {
                ecs::Entity entity;
                std::memcpy(&entity, packed.subspan(at).data(), sizeof(entity));
                visit(entity);
            }
        }
    }
}
}  // namespace aylo::plugins::capsule
