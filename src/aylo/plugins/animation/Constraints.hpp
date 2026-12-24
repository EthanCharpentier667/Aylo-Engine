/*
** EPITECH PROJECT, 2026
** aylo
** File description:
** Constraints
*/

#pragma once

#include <cstddef>
#include <glm/ext/matrix_float4x4.hpp>
#include <glm/ext/scalar_constants.hpp>
#include <glm/ext/vector_float3.hpp>
#include <optional>
#include <vector>

#include "aylo/ecs/component/ComponentTraits.hpp"
#include "aylo/model/Skeleton.hpp"
#include "plugins/GlmReflection.hpp"  // IWYU pragma: keep
#include "plugins/animation/Export.hpp"
#include "plugins/animation/Pose.hpp"

namespace aylo::plugins::animation {

/// @brief Turns an exposed bone toward a point of the world, after the animation ("aylo.LookAt", on the bone's entity,
/// both sides, not replicated): a head following a target, a turret on a rig.
/// @details The bone's own `axis` is turned toward `target`, at most `maxAngle` away from where the animation points
/// it, and the result blended over the animation by `weight`.
struct LookAt {
    glm::vec3 target{0.0F};             ///< The point to look at, in the world.
    glm::vec3 axis{0.0F, 0.0F, 1.0F};   ///< The bone's own axis that points at it.
    float maxAngle = glm::pi<float>();  ///< Radians the bone may turn away from its animated direction.
    float weight = 1.0F;                ///< 0: the animation alone; 1: the constraint alone.
};
AYLO_ECS_COMPONENT(LookAt, "aylo.LookAt", target, axis, maxAngle, weight);

/// @brief Bends a chain of three bones so that the last reaches a point of the world, after the animation
/// ("aylo.TwoBoneIK", on the entity of the chain's end bone, both sides, not replicated): a foot on the ground, a hand
/// on a handle.
/// @details The chain is the bone, its parent (the knee, the elbow) and its grandparent (the hip, the shoulder). The
/// middle bone bends the way the animation bends it, or toward `pole` when `usePole` is set; the end bone keeps the
/// orientation the animation gives it. A target out of reach stretches the chain straight toward it.
struct TwoBoneIK {
    glm::vec3 target{0.0F};  ///< Where the end bone goes, in the world.
    glm::vec3 pole{0.0F};    ///< A point of the world the middle bone bends toward, with `usePole`.
    bool usePole = false;    ///< Whether `pole` chooses the bend; else the animation's bend stays.
    float weight = 1.0F;     ///< 0: the animation alone; 1: the constraint alone.
};
AYLO_ECS_COMPONENT(TwoBoneIK, "aylo.TwoBoneIK", target, pole, usePole, weight);

/// @brief A look-at in the model's space, for solveLookAt().
struct LookAtGoal {
    std::size_t bone = 0;               ///< Index in the skeleton.
    glm::vec3 target{0.0F};             ///< In the model's space.
    glm::vec3 axis{0.0F, 0.0F, 1.0F};   ///< The bone's own axis.
    float maxAngle = glm::pi<float>();  ///< Radians.
    float weight = 1.0F;                ///< 0 to 1.
};

/// @brief A two-bone IK in the model's space, for solveTwoBone().
struct TwoBoneGoal {
    std::size_t bone = 0;           ///< Index of the end bone in the skeleton.
    glm::vec3 target{0.0F};         ///< In the model's space.
    std::optional<glm::vec3> pole;  ///< In the model's space; none: the animation's bend.
    float weight = 1.0F;            ///< 0 to 1.
};

/// @brief Turns @p goal's bone in @p local so that its axis points at the target, and writes the new model-space
/// matrices in @p model, which must hold @p local's.
AYLO_PLUGIN_ANIMATION_API void solveLookAt(const model::Skeleton& skeleton, Pose& local, std::vector<glm::mat4>& model,
                                           const LookAtGoal& goal);

/// @brief Turns @p goal's bone, its parent and its grandparent in @p local so that the bone reaches the target, and
/// writes the new model-space matrices in @p model, which must hold @p local's.
/// @return False, changing nothing, when the bone has no grandparent or a bone of the chain has no length.
AYLO_PLUGIN_ANIMATION_API bool solveTwoBone(const model::Skeleton& skeleton, Pose& local, std::vector<glm::mat4>& model,
                                            const TwoBoneGoal& goal);

}  // namespace aylo::plugins::animation
