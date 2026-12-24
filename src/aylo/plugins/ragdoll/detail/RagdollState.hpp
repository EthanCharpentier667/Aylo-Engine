/*
** EPITECH PROJECT, 2026
** aylo
** File description:
** RagdollState
*/

#pragma once

#include <cstdint>
#include <glm/ext/quaternion_float.hpp>
#include <glm/ext/vector_float3.hpp>
#include <memory>
#include <optional>
#include <type_traits>
#include <vector>

#include "aylo/ecs/component/ComponentTraits.hpp"
#include "aylo/ecs/entity/Entity.hpp"
#include "aylo/model/Clip.hpp"
#include "plugins/animation/AnimGraph.hpp"
#include "plugins/animation/Pose.hpp"
#include "plugins/physics/Collider3D.hpp"
#include "plugins/ragdoll/RagdollPlan.hpp"

/// @file
/// @brief What the RagdollPlugin keeps of an entity between frames. Internal.

namespace aylo::plugins::ragdoll::detail {

/// @brief How fast the entity goes, measured between two fixed ticks: what its bodies start with.
struct EntitySpeed {
    bool known = false;        ///< Whether `position` was measured.
    std::uint32_t tick = 0;    ///< Time::tick when it was.
    glm::vec3 position{0.0F};  ///< Where the entity was in the world.
    glm::vec3 speed{0.0F};     ///< In metres per second.
};

/// @brief The state of a Ragdoll on this side ("aylo.RagdollState"): neither reflected nor replicated.
struct RagdollState {
    std::shared_ptr<const animation::AnimGraph> graph;  ///< What `plan` was made from.
    std::shared_ptr<const model::Animations> skeleton;  ///< Likewise.
    std::shared_ptr<const RagdollPlan> plan;            ///< The bodies on the skeleton; null: none.
    bool warned = false;                                ///< Whether the lack of a plan was reported.

    // On the server.
    std::vector<ecs::Entity> parts;               ///< The entity of each body of the plan; empty: not active.
    std::optional<physics::Collider3D> collider;  ///< The entity's own, taken off while it is active.
    EntitySpeed speed;                            ///< How fast it goes while it is not.

    // On both sides.
    bool shown = false;                ///< Whether the bones were on the ragdoll the last frame.
    bool blending = false;             ///< Whether they are on their way back to the animation.
    float age = 0.0F;                  ///< Seconds since they are.
    float duration = 0.0F;             ///< How long that takes: Ragdoll::blend when it began.
    animation::Pose held;              ///< The pose the ragdoll started in, for the bones without a body.
    glm::vec3 position{0.0F};          ///< The root bone drawn, in the world.
    std::vector<glm::quat> rotations;  ///< The bones drawn, in the world, as RagdollPose::rotations.
    animation::Pose last;              ///< The last pose of the ragdoll, which the blend starts from.
};
AYLO_ECS_COMPONENT(RagdollState, "aylo.RagdollState");
static_assert(std::is_nothrow_move_constructible_v<RagdollState>);

}  // namespace aylo::plugins::ragdoll::detail
