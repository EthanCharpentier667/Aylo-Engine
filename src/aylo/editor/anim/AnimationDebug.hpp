/*
** EPITECH PROJECT, 2026
** aylo
** File description:
** AnimationDebug
*/

#pragma once

#include <glm/ext/vector_float3.hpp>
#include <string>
#include <vector>

#include "aylo/ecs/entity/Entity.hpp"
#include "editor/Export.hpp"

namespace aylo::ecs {
class World;
}  // namespace aylo::ecs

namespace aylo::plugins::animation {
struct Animator;
}  // namespace aylo::plugins::animation

/// @brief What the editor shows of an animator, in a scene or while the game plays: no ImGui, so tests drive it.
namespace aylo::editor::anim {

/// @brief A bone of a model in the world.
struct BoneSegment {
    std::string name;      ///< The bone's.
    glm::vec3 from{0.0F};  ///< Where its parent is; where it is itself, for one without.
    glm::vec3 to{0.0F};    ///< Where it is.
};

/// @return The bones of @p entity's pose, in the skeleton's order, placed where the model is; none when it has no pose
/// yet (its skeleton not read) or no world transform.
[[nodiscard]] AYLO_EDITOR_API std::vector<BoneSegment> bonesOf(const ecs::World& world, ecs::Entity entity);

/// @return The animator of @p entity when it runs a graph, for the Animator panel to follow; null otherwise.
[[nodiscard]] AYLO_EDITOR_API const plugins::animation::Animator* graphAnimatorOf(const ecs::World& world,
                                                                                  ecs::Entity entity);

/// @return The character @p entity is, or is a part of, for the animation panels to show: itself when it has an
/// `aylo.Animator`; else the one under it, when there is only one or @p entity is an instance of an actor; else the
/// nearest above it. Null when there is none.
[[nodiscard]] AYLO_EDITOR_API ecs::Entity animatedOf(const ecs::World& world, ecs::Entity entity);

/// @return The file that shows the character @p animated alone in the Animation panel: the actor it was spawned from,
/// or the model of an entity of the scene itself; "": none is known.
[[nodiscard]] AYLO_EDITOR_API std::string previewFileOf(const ecs::World& world, ecs::Entity animated);

}  // namespace aylo::editor::anim
