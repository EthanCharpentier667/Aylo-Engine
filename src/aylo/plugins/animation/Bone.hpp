/*
** EPITECH PROJECT, 2026
** aylo
** File description:
** Bone
*/

#pragma once

#include <glm/ext/matrix_float4x4.hpp>
#include <glm/ext/quaternion_float.hpp>
#include <glm/ext/vector_float4.hpp>
#include <string_view>

#include "aylo/ecs/component/ComponentTraits.hpp"
#include "aylo/ecs/entity/Entity.hpp"
#include "core/asset/AssetId.hpp"
#include "plugins/AssetIdReflection.hpp"  // IWYU pragma: keep
#include "plugins/animation/Export.hpp"
#include "plugins/transform/Transform.hpp"

namespace aylo::plugins::animation {

/// @brief An exposed bone: the entity the AnimationPlugin gives each bone an Animator names in `exposedBones`, child
/// of the animated entity ("aylo.Bone", both sides, not replicated: each side makes its own).
/// @details The plugin writes the entity's Transform3D every frame with the bone's pose in the model's space (the
/// animated entity's axes), so what is attached to the entity follows the bone. A script may turn the bone itself:
/// `rotation` is where it points in the model's space, blended over the animation by `weight`, before the pose is
/// drawn and before the entity's Transform3D is written.
struct Bone {
    ecs::Entity animator;                        ///< The animated entity, its parent.
    core::asset::AssetId name;                   ///< boneId() of the bone's name.
    glm::vec4 rotation{0.0F, 0.0F, 0.0F, 1.0F};  ///< The rotation a script gives it in the model's space: x, y, z, w.
    float weight = 0.0F;                         ///< 0: the animation alone; 1: `rotation` alone.
};
AYLO_ECS_COMPONENT(Bone, "aylo.Bone", animator, name, rotation, weight);

/// @brief A rotation a script gives a bone, for animate().
struct BoneOverride {
    core::asset::AssetId name;  ///< boneId() of the bone's name.
    glm::quat rotation;         ///< In the model's space.
    float weight = 0.0F;        ///< 0 to 1.
};

/// @return The id of the bone named @p name, as a script writes it in `exposedBones` (`"hand_r"`).
[[nodiscard]] AYLO_PLUGIN_ANIMATION_API core::asset::AssetId boneId(std::string_view name);

/// @return The translation, rotation and scale of the model-space matrix @p model of a bone.
[[nodiscard]] AYLO_PLUGIN_ANIMATION_API transform::Transform3D transformOf(const glm::mat4& model);

}  // namespace aylo::plugins::animation
