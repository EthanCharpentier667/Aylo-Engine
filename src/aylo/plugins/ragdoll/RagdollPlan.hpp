/*
** EPITECH PROJECT, 2026
** aylo
** File description:
** RagdollPlan
*/

#pragma once

#include <cstddef>
#include <glm/ext/matrix_float4x4.hpp>
#include <glm/ext/quaternion_float.hpp>
#include <glm/ext/vector_float3.hpp>
#include <glm/ext/vector_float4.hpp>
#include <optional>
#include <span>
#include <string>
#include <vector>

#include "aylo/ecs/entity/Entity.hpp"
#include "aylo/model/Skeleton.hpp"
#include "plugins/animation/AnimGraph.hpp"
#include "plugins/animation/Pose.hpp"
#include "plugins/physics/Collider3D.hpp"
#include "plugins/physics/Joint3D.hpp"
#include "plugins/ragdoll/Export.hpp"

/// @file
/// @brief The geometry of a ragdoll: from the bones to the bodies and back. No ECS, no physics world.

namespace aylo::plugins::ragdoll {

/// @brief Where something is and how it is turned.
struct Place {
    glm::vec3 position{0.0F};                    ///< In metres.
    glm::quat rotation{1.0F, 0.0F, 0.0F, 0.0F};  ///< Unit length.
};

/// @brief One body of a ragdoll, bound to a skeleton at rest.
struct PlannedBody {
    animation::GraphRagdollBody description;  ///< What the graph says of it.
    std::size_t listed = 0;                   ///< Its place in the `[ragdoll]` section.
    std::size_t bone = 0;                     ///< Its bone's index in the skeleton.
    std::optional<std::size_t> parent;        ///< The body it hangs from, its index in the plan; none: the root.
    Place rest;                               ///< Its bone at rest, in the model's space.
    Place inBone;                             ///< The body seen from its bone: its middle, Y along the bone.
    float halfHeight = 0.0F;                  ///< Half the straight part of its capsule; 0: a sphere.
};

/// @brief The bodies of a `[ragdoll]` section, bound to a skeleton.
struct RagdollPlan {
    std::vector<PlannedBody> bodies;    ///< A parent before its children: the root first.
    std::size_t listed = 0;             ///< How many bodies the section lists, those without a bone included.
    std::vector<std::string> problems;  ///< The bones the skeleton lacks, one message each.
};

/// @brief A bone put somewhere in the model's space, whatever its parent does.
struct BoneGoal {
    std::size_t bone = 0;               ///< Its index in the skeleton.
    glm::quat rotation;                 ///< Its rotation in the model's space.
    std::optional<glm::vec3> position;  ///< Its position there; none: where its parent carries it.
};

/// @return The ragdoll of @p bodies on @p skeleton.
/// @details A body hangs from the body of its bone's nearest ancestor that has one; the one closest to the skeleton's
/// root is the root, and those with no such ancestor hang from it. A body whose bone the skeleton lacks is left out.
[[nodiscard]] AYLO_PLUGIN_RAGDOLL_API RagdollPlan makeRagdollPlan(const model::Skeleton& skeleton,
                                                                  std::span<const animation::GraphRagdollBody> bodies);

/// @return Where the body is when its bone is at @p bone, for a model scaled by @p scale.
[[nodiscard]] AYLO_PLUGIN_RAGDOLL_API Place bodyPlaceOf(const PlannedBody& body, const Place& bone, float scale);
/// @return Where the bone is when its body is at @p place: the inverse of bodyPlaceOf().
[[nodiscard]] AYLO_PLUGIN_RAGDOLL_API Place bonePlaceOf(const PlannedBody& body, const Place& place, float scale);

/// @return The body's shape, for a model scaled by @p scale.
[[nodiscard]] AYLO_PLUGIN_RAGDOLL_API physics::Collider3D colliderOf(const PlannedBody& body, float scale);
/// @return The joint that hangs @p body from @p parent, whose entity is @p connected: its angles are measured from the
/// skeleton's rest pose, however the bodies are when it is made.
[[nodiscard]] AYLO_PLUGIN_RAGDOLL_API physics::Joint3D jointOf(const PlannedBody& body, const PlannedBody& parent,
                                                               ecs::Entity connected, float scale);

/// @brief Turns the bones of @p goals in @p local so they are where the goals say in the model's space, their children
/// carried along, and writes every bone's matrix in @p model.
/// @param goals In the skeleton's order.
/// @throws std::out_of_range If @p local does not have one transform per bone of @p skeleton.
AYLO_PLUGIN_RAGDOLL_API void placeBones(const model::Skeleton& skeleton, std::span<const BoneGoal> goals,
                                        animation::Pose& local, std::vector<glm::mat4>& model);

/// @return The position and rotation of @p matrix, its scale left out.
[[nodiscard]] AYLO_PLUGIN_RAGDOLL_API Place placeOf(const glm::mat4& matrix);

/// @return How @p turn turns around the up axis alone, or nothing when it is upside down and faces nowhere.
[[nodiscard]] AYLO_PLUGIN_RAGDOLL_API std::optional<glm::quat> headingOf(const glm::quat& turn);

/// @return @p rotation as a component holds it: x, y, z, w.
[[nodiscard]] inline glm::vec4 toVector(const glm::quat& rotation) noexcept {
    return {rotation.x, rotation.y, rotation.z, rotation.w};
}
/// @return The quaternion a component holds as x, y, z, w.
[[nodiscard]] inline glm::quat toQuaternion(const glm::vec4& rotation) noexcept {
    return {rotation.w, rotation.x, rotation.y, rotation.z};
}

}  // namespace aylo::plugins::ragdoll
