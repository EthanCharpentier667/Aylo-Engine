/*
** EPITECH PROJECT, 2026
** aylo
** File description:
** BoneHitbox
*/

#pragma once

#include "aylo/ecs/component/ComponentTraits.hpp"
#include "aylo/ecs/entity/Entity.hpp"
#include "core/asset/AssetId.hpp"
#include "plugins/AssetIdReflection.hpp"  // IWYU pragma: keep

namespace aylo::plugins::animation {

/// @brief An entity that follows a bone of an animated entity in the world ("aylo.BoneHitbox", both sides): a hitbox,
/// when a game gives it a Collider3D and a kinematic RigidBody, so a hit or a query on it names the bone.
/// @details The plugin writes its Transform3D every frame, after the animation, the root motion and the constraints:
/// the bone's position and rotation in the world, scale 1, so its collider is sized in the world's units whatever the
/// rig's scale. It has no Parent: 3D bodies are placed by their own Transform3D. The bone need not be exposed.
struct BoneHitbox {
    ecs::Entity animator;       ///< The animated entity.
    core::asset::AssetId bone;  ///< boneId() of the bone's name.
};
AYLO_ECS_COMPONENT(BoneHitbox, "aylo.BoneHitbox", animator, bone);

}  // namespace aylo::plugins::animation
