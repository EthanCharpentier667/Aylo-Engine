/*
** EPITECH PROJECT, 2026
** aylo
** File description:
** ComponentInfo
*/

#pragma once

#include <cstdint>

#include "aylo/ecs/Export.hpp"
#include "aylo/ecs/error/Result.hpp"
#include "aylo/ecs/type/TypeInfo.hpp"

namespace aylo::ecs {
/// @brief Dense index of a component type, local to one world. Use the component's name across worlds.
using ComponentId = TypeId;

/// @brief The id of no component.
inline constexpr ComponentId kInvalidComponentId = kInvalidTypeId;

/// @brief Where a component's data lives. Chosen per component.
enum class StorageKind : std::uint8_t {
    kSparseSet,  ///< One packed pool per component: cheap add and remove.
    kTable,      ///< Archetype column: fast multi-component iteration (v3; stored as a sparse set until then).
};

/// @brief Everything the ECS knows about a component type, whether it comes from C++ or from a Luau script.
///
/// @details What every kind of ECS data shares (name, layout, hooks, fields, network options) is in `type`; only
/// where the values live is specific to components. Storage, queries, reflection and replication only ever read this
/// description, which is what lets the core handle components that have no C++ type. Check a description with
/// validate() before using it.
struct ComponentInfo {
    TypeInfo type;                                 ///< Name, layout, hooks, fields and network options.
    StorageKind storage{StorageKind::kSparseSet};  ///< Where the values live.
    bool interpolated{false};  ///< Whether a client blends its replicated values (ComponentOptions::interpolated).
};

/// @brief Checks that a component description is consistent: the rules of every type (validateType()), a component
/// must be copyable (actors and snapshots copy it), and an interpolated one must be replicated plain data.
/// @return Nothing on success, or an ErrorKind::kInvalidType error naming the component and the problem.
[[nodiscard]] AYLO_ECS_API Result<void> validate(const ComponentInfo& info);
}  // namespace aylo::ecs
