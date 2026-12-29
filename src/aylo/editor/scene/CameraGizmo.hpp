/*
** EPITECH PROJECT, 2026
** aylo
** File description:
** CameraGizmo
*/

#pragma once

#include <array>
#include <glm/ext/vector_float2.hpp>
#include <optional>

#include "aylo/contract/renderer/drawing/Lines3D.hpp"
#include "aylo/ecs/entity/Entity.hpp"
#include "editor/Export.hpp"

namespace aylo::ecs {
class World;
}  // namespace aylo::ecs

namespace aylo::editor::scene {

/// @param aspect The width of the game's picture over its height.
/// @return The lines that show in 3D what the aylo.Camera3D of @p camera sees: a rectangle at its near plane, one at
/// its far plane, and the edges between them. The scale of the entity changes nothing, as in the game. Nothing when it
/// has no Camera3D, or no place in the world.
[[nodiscard]] AYLO_EDITOR_API std::optional<contract::renderer::Lines3D> cameraFrustum(const ecs::World& world,
                                                                                       ecs::Entity camera,
                                                                                       float aspect);

/// @param viewSize The size of the game's picture, in pixels of its view.
/// @return The corners, in the 2D world and in order around it, of what the aylo.Camera2D of @p camera shows. Nothing
/// when it has no Camera2D, or no place in the world.
[[nodiscard]] AYLO_EDITOR_API std::optional<std::array<glm::vec2, 4>> cameraFrame(const ecs::World& world,
                                                                                  ecs::Entity camera,
                                                                                  glm::vec2 viewSize);

}  // namespace aylo::editor::scene
