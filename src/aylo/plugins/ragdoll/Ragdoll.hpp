/*
** EPITECH PROJECT, 2026
** aylo
** File description:
** Ragdoll
*/

#pragma once

#include <glm/ext/vector_float3.hpp>
#include <glm/ext/vector_float4.hpp>
#include <type_traits>
#include <vector>

#include "aylo/ecs/component/ComponentTraits.hpp"
#include "aylo/ecs/entity/Entity.hpp"
#include "core/asset/AssetId.hpp"
#include "plugins/AssetIdReflection.hpp"  // IWYU pragma: keep
#include "plugins/GlmReflection.hpp"      // IWYU pragma: keep

namespace aylo::plugins::ragdoll {

/// @brief Lets the physics move the bones of an animated entity ("aylo.Ragdoll", both sides, replicated on every
/// change): what a game puts on a character that may fall, and switches with `active`.
/// @details The entity needs an Animator whose graph has a `[ragdoll]` section, which names the bones with a body.
/// While it is active, on the server, each of those bones has an entity (RagdollPart) with a dynamic body, linked to
/// its parent's by a joint; the entity's own Collider3D is taken off, and its Transform3D follows the hips along the
/// ground. When it is no more, the parts go, the collider is back, the entity faces where the hips do, and each side
/// blends from the fallen pose to the animation. Only the server writes it.
/// @code
/// commands.entity(hero).add(aylo::plugins::ragdoll::Ragdoll{.active = true, .velocity = {0.0F, 2.0F, -4.0F}});
/// @endcode
struct Ragdoll {
    bool active = false;       ///< Whether the physics moves the bones; the animation does otherwise.
    float blend = 0.3F;        ///< How long the way back to the animation lasts, in seconds.
    glm::vec3 velocity{0.0F};  ///< Added to the speed of every body when it starts, in metres per second: a blow.
};
AYLO_ECS_COMPONENT(Ragdoll, "aylo.Ragdoll", active, blend, velocity);

/// @brief One body of an active ragdoll ("aylo.RagdollPart", server only): the RagdollPlugin spawns its entity, with a
/// Transform3D, a Collider3D, a RigidBody, a Velocity3D and, but for the root's, a Joint3D, and despawns it at the end.
struct RagdollPart {
    ecs::Entity animator;       ///< The animated entity.
    core::asset::AssetId bone;  ///< boneId() of the bone it moves.
};
AYLO_ECS_COMPONENT(RagdollPart, "aylo.RagdollPart", animator, bone);

/// @brief Where the server's ragdoll is ("aylo.RagdollPose", both sides, replicated on every change): written by the
/// RagdollPlugin on the server and drawn by each side, never written by a game.
/// @details In the world, so it does not depend on where a client shows the entity. A ragdoll at rest does not change
/// it, so nothing is sent.
struct RagdollPose {
    glm::vec3 position{0.0F};          ///< Where the root bone is.
    std::vector<glm::vec4> rotations;  ///< How each bone of the `[ragdoll]` section is turned, in its order: x, y, z,
                                       ///< w. Empty: no ragdoll.

    bool operator==(const RagdollPose&) const = default;
};
AYLO_ECS_COMPONENT(RagdollPose, "aylo.RagdollPose", position, rotations);
static_assert(std::is_nothrow_move_constructible_v<RagdollPose>);

}  // namespace aylo::plugins::ragdoll
