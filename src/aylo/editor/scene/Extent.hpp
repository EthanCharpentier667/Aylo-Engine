/*
** EPITECH PROJECT, 2026
** aylo
** File description:
** Extent
*/

#pragma once

#include <glm/ext/vector_float3.hpp>
#include <optional>

#include "aylo/ecs/entity/Entity.hpp"
#include "editor/Export.hpp"

namespace aylo::ecs {
class World;
}  // namespace aylo::ecs

namespace aylo::editor::scene {

/// @brief How big an entity and what is below it are in the 3D world, as a sphere: what a camera frames.
struct Extent {
    glm::vec3 center{0.0F};  ///< The middle of the box they fit in.
    float radius{0.0F};      ///< From there to its corners.
    bool settled{true};      ///< Whether every model is loaded: the size of one that is not is unknown yet.
};

/// @return Whether @p entity or one below it is in the 3D world: it has a Transform3D.
[[nodiscard]] AYLO_EDITOR_API bool isIn3D(const ecs::World& world, ecs::Entity entity);

/// @return The extent of the models of @p entity and of what is below it; without a model, of their places, each half a
/// unit around; nothing when none is in the 3D world, or none was placed yet (GlobalTransform3D comes after a frame).
[[nodiscard]] AYLO_EDITOR_API std::optional<Extent> extentOf(const ecs::World& world, ecs::Entity entity);

}  // namespace aylo::editor::scene
