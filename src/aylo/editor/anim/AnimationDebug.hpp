/*
** EPITECH PROJECT, 2026
** aylo
** File description:
** AnimationDebug
*/

#pragma once

#include <vector>

#include "aylo/contract/renderer/drawing/Lines3D.hpp"
#include "aylo/ecs/entity/Entity.hpp"
#include "editor/Export.hpp"

namespace aylo::ecs {
class World;
}  // namespace aylo::ecs

namespace aylo::plugins::animation {
struct Animator;
}  // namespace aylo::plugins::animation

/// @brief What the editor shows of an animator while the game plays: no ImGui, so tests drive it.
namespace aylo::editor::anim {

/// @return The bones of @p entity's pose as lines, each from its parent to it, placed where the model is; none when it
/// has no pose yet (its skeleton not read) or no world transform.
[[nodiscard]] AYLO_EDITOR_API std::vector<contract::renderer::Lines3D> boneLines(const ecs::World& world,
                                                                                 ecs::Entity entity);

/// @return The animator of @p entity when it runs a graph, for the Animator panel to follow; null otherwise.
[[nodiscard]] AYLO_EDITOR_API const plugins::animation::Animator* graphAnimatorOf(const ecs::World& world,
                                                                                  ecs::Entity entity);

}  // namespace aylo::editor::anim
