/*
** EPITECH PROJECT, 2026
** aylo
** File description:
** ColliderOutline
*/

#pragma once

#include <glm/ext/vector_float2.hpp>
#include <glm/ext/vector_float3.hpp>
#include <string_view>
#include <vector>

#include "aylo/ecs/entity/Entity.hpp"
#include "editor/Export.hpp"

namespace aylo::ecs {
class World;
}  // namespace aylo::ecs

namespace aylo::editor::scene {

/// @brief The outline of the collider of an entity, in the world: what the physics plugin builds from it, so without
/// the scale of its transform, which a body has not.
struct ColliderOutline {
    ecs::Entity entity;           ///< Whose it is.
    bool sensor{false};           ///< Whether it only detects what goes through it.
    std::vector<glm::vec3> in3D;  ///< The ends of its segments, two by two, in the 3D world (a Collider3D).
    std::vector<glm::vec2> in2D;  ///< The same in the 2D world (a Collider).
};

/// @return Whether @p component, a component's name, is a collider: the 2D world's or the 3D world's.
[[nodiscard]] AYLO_EDITOR_API bool isCollider(std::string_view component);

/// @return The outlines of the colliders of @p entity: none without a collider, or without a global transform of its
/// world.
[[nodiscard]] AYLO_EDITOR_API std::vector<ColliderOutline> outlinesOf(const ecs::World& world, ecs::Entity entity);

/// @return The outlines of every collider of the world.
[[nodiscard]] AYLO_EDITOR_API std::vector<ColliderOutline> allOutlines(const ecs::World& world);

}  // namespace aylo::editor::scene
