/*
** EPITECH PROJECT, 2026
** aylo
** File description:
** NodeReference
*/

#pragma once

#include <cstddef>
#include <cstdint>
#include <functional>
#include <optional>
#include <span>

#include "aylo/ecs/component/Components.hpp"
#include "aylo/ecs/entity/Entity.hpp"
#include "aylo/ecs/type/TypeInfo.hpp"
#include "plugins/capsule/Capsule.hpp"
#include "plugins/capsule/ComponentValues.hpp"
#include "plugins/capsule/Export.hpp"

/// @brief Entity fields in a capsule: a value of a node names another node of the same capsule, and its spawn puts the
/// entity of that node there.
/// @details A capsule holds no entity: an entity field of a node holds a **node reference**, an ecs::Entity whose
/// index is the node's and whose generation is kNodeReferenceTag with the low bits of the capsule's id. No live entity
/// has such a generation (it would take two billion reuses of one index), so a reference is never taken for an
/// entity, and the capsule bits tell an instanced capsule's references from the capsule's own: an instance node whose
/// component starts from the instanced root's value keeps the root's references, to the instanced capsule's nodes.
namespace aylo::plugins::capsule {

/// @brief The bit a node reference's generation has.
inline constexpr std::uint32_t kNodeReferenceTag = 0x8000'0000U;

/// @brief A node of a capsule, as an entity field holds it.
struct NodeReference {
    std::uint32_t capsuleBits{0};  ///< The low bits of the capsule's id (capsuleBitsOf()).
    std::uint32_t node{0};         ///< The node's index in that capsule.
};

/// @return The bits of @p capsule a reference to one of its nodes holds.
[[nodiscard]] AYLO_PLUGIN_CAPSULE_API std::uint32_t capsuleBitsOf(CapsuleId capsule) noexcept;

/// @return The entity an entity field holds to name the node @p node of @p capsule.
[[nodiscard]] AYLO_PLUGIN_CAPSULE_API ecs::Entity makeNodeReference(CapsuleId capsule, std::uint32_t node) noexcept;

/// @return The node @p entity names, if it is a node reference; nothing for a plain entity, null included.
[[nodiscard]] AYLO_PLUGIN_CAPSULE_API std::optional<NodeReference> readNodeReference(ecs::Entity entity) noexcept;

/// @return The node of @p capsule that @p entity names; nothing if it names none of @p capsule's.
[[nodiscard]] AYLO_PLUGIN_CAPSULE_API std::optional<std::uint32_t> referencedNode(ecs::Entity entity,
                                                                                  CapsuleId capsule) noexcept;

/// @brief What an entity of a value becomes.
using EntityMap = std::function<ecs::Entity(ecs::Entity)>;

/// @return Whether a value of @p type holds entities: an entity field, an array or a list of them.
[[nodiscard]] AYLO_PLUGIN_CAPSULE_API bool holdsEntities(const ecs::TypeInfo& type) noexcept;

/// @brief Gives @p use a value of @p type equal to @p value with every entity it holds (fields, arrays, lists) passed
/// through @p map: a live copy, made with the type's hooks and destroyed after, or @p value itself when no entity
/// changes.
AYLO_PLUGIN_CAPSULE_API void withMappedEntities(const ecs::TypeInfo& type, std::span<const std::byte> value,
                                                const EntityMap& map,
                                                const std::function<void(std::span<const std::byte>)>& use);

/// @brief Passes every entity the values hold through @p map, in place (each changed value is set again).
/// @return Whether a value changed.
AYLO_PLUGIN_CAPSULE_API bool mapEntities(ComponentValues& values, const ecs::Components& components,
                                         const EntityMap& map);

/// @brief Calls @p visit with every entity the values hold, in their order.
AYLO_PLUGIN_CAPSULE_API void forEachEntity(const ComponentValues& values,
                                           const std::function<void(ecs::Entity)>& visit);
}  // namespace aylo::plugins::capsule
