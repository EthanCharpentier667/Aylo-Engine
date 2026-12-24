/*
** EPITECH PROJECT, 2026
** aylo
** File description:
** RagdollPlan
*/

#include "plugins/ragdoll/RagdollPlan.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <format>
#include <glm/ext/matrix_float4x4.hpp>
#include <glm/ext/quaternion_common.hpp>
#include <glm/ext/quaternion_float.hpp>
#include <glm/ext/quaternion_geometric.hpp>
#include <glm/ext/vector_float3.hpp>
#include <glm/ext/vector_float4.hpp>
#include <glm/geometric.hpp>
#include <glm/matrix.hpp>
#include <glm/trigonometric.hpp>
#include <optional>
#include <span>
#include <string>
#include <utility>
#include <vector>

#include "aylo/ecs/entity/Entity.hpp"
#include "aylo/model/Skeleton.hpp"
#include "plugins/animation/AnimGraph.hpp"
#include "plugins/animation/Bone.hpp"
#include "plugins/animation/Pose.hpp"
#include "plugins/physics/Collider3D.hpp"
#include "plugins/physics/Joint3D.hpp"
#include "plugins/transform/Transform.hpp"

namespace aylo::plugins::ragdoll {
namespace {
using animation::GraphRagdollBody;

constexpr glm::vec3 kUp{0.0F, 1.0F, 0.0F};
constexpr float kTiny = 1e-4F;     ///< A length or a sine under which a direction means nothing.
constexpr float kFriction = 0.8F;  ///< Skin and clothes do not slide as a crate does.

/// @return The shortest rotation from up to the unit vector @p direction.
glm::quat turnFromUp(const glm::vec3& direction) {
    const float along = direction.y;
    if (along < -1.0F + kTiny) {
        return glm::quat{0.0F, 1.0F, 0.0F, 0.0F};  // half a turn around X
    }
    const glm::vec3 axis = glm::cross(kUp, direction);
    return glm::normalize(glm::quat{1.0F + along, axis.x, axis.y, axis.z});
}

/// @return The first bone whose parent is @p bone, or none.
std::optional<std::size_t> firstChildOf(const model::Skeleton& skeleton, std::size_t bone) {
    const auto found = std::ranges::find(skeleton.bones, static_cast<std::int32_t>(bone), &model::Bone::parent);
    return found != skeleton.bones.end() ? std::optional{static_cast<std::size_t>(found - skeleton.bones.begin())}
                                         : std::nullopt;
}

/// @return Where the capsule of @p body ends, in the model's space at rest: its tip, its bone's first child, or, for
/// the last bone of a limb, a little further along it.
glm::vec3 tipOf(const model::Skeleton& skeleton, const std::vector<glm::mat4>& rest, const GraphRagdollBody& body,
                std::size_t bone, std::vector<std::string>& problems) {
    std::optional<std::size_t> tip;
    if (!body.tip.empty()) {
        tip = skeleton.find(body.tip);
        if (!tip) {
            problems.push_back(
                std::format("the skeleton has no bone '{}', the tip of the ragdoll's body '{}'", body.tip, body.bone));
        }
    }
    if (!tip) {
        tip = firstChildOf(skeleton, bone);
    }
    if (tip) {
        return placeOf(rest.at(*tip)).position;
    }
    const glm::vec3 from = placeOf(rest.at(bone)).position;
    const std::int32_t parent = skeleton.bones.at(bone).parent;
    const glm::vec3 along =
        parent != model::kNoParent ? from - placeOf(rest.at(static_cast<std::size_t>(parent))).position : kUp;
    const float length = glm::length(along);
    return length > kTiny ? from + (along * (4.0F * body.radius / length)) : from;
}

/// @return The body of the nearest ancestor of @p bone among @p bodies, its index.
std::optional<std::size_t> ancestorBody(const model::Skeleton& skeleton, const std::vector<PlannedBody>& bodies,
                                        std::size_t bone) {
    for (std::int32_t above = skeleton.bones.at(bone).parent; above != model::kNoParent;
         above = skeleton.bones.at(static_cast<std::size_t>(above)).parent) {
        const auto found = std::ranges::find(bodies, static_cast<std::size_t>(above), &PlannedBody::bone);
        if (found != bodies.end()) {
            return static_cast<std::size_t>(found - bodies.begin());
        }
    }
    return std::nullopt;
}
}  // namespace

Place placeOf(const glm::mat4& matrix) {
    const transform::Transform3D transform = animation::transformOf(matrix);
    return Place{.position = transform.position, .rotation = toQuaternion(transform.rotation)};
}

RagdollPlan makeRagdollPlan(const model::Skeleton& skeleton, std::span<const GraphRagdollBody> bodies) {
    RagdollPlan plan{.listed = bodies.size()};
    std::vector<glm::mat4> rest;
    animation::toModelSpace(skeleton, animation::restPoseOf(skeleton), rest);
    std::size_t listed = 0;
    for (const GraphRagdollBody& body : bodies) {
        const std::size_t place = listed++;
        const std::optional<std::size_t> bone = skeleton.find(body.bone);
        if (!bone) {
            plan.problems.push_back(std::format("the skeleton has no bone '{}' for a ragdoll's body", body.bone));
            continue;
        }
        PlannedBody planned{.description = body, .listed = place, .bone = *bone, .rest = placeOf(rest.at(*bone))};
        const glm::vec3 along = tipOf(skeleton, rest, body, *bone, plan.problems) - planned.rest.position;
        const float length = glm::length(along);
        const glm::quat toBone = glm::inverse(planned.rest.rotation);
        if (length > kTiny) {
            planned.inBone = Place{.position = toBone * (along * 0.5F),
                                   .rotation = glm::normalize(toBone * turnFromUp(along / length))};
            planned.halfHeight = std::max((length * 0.5F) - body.radius, 0.0F);
        } else {
            planned.inBone.rotation = toBone;
        }
        plan.bodies.push_back(std::move(planned));
    }
    // The skeleton's order puts a parent before its children.
    std::ranges::sort(plan.bodies, {}, &PlannedBody::bone);
    for (std::size_t index = 1; index < plan.bodies.size(); ++index) {
        PlannedBody& body = plan.bodies.at(index);
        body.parent = ancestorBody(skeleton, plan.bodies, body.bone).value_or(0);
    }
    return plan;
}

Place bodyPlaceOf(const PlannedBody& body, const Place& bone, float scale) {
    return Place{.position = bone.position + (bone.rotation * (body.inBone.position * scale)),
                 .rotation = glm::normalize(bone.rotation * body.inBone.rotation)};
}

Place bonePlaceOf(const PlannedBody& body, const Place& place, float scale) {
    const glm::quat rotation = glm::normalize(place.rotation * glm::inverse(body.inBone.rotation));
    return Place{.position = place.position - (rotation * (body.inBone.position * scale)), .rotation = rotation};
}

physics::Collider3D colliderOf(const PlannedBody& body, float scale) {
    return physics::Collider3D{
        .shape = body.halfHeight > kTiny ? physics::Shape3DType::kCapsule : physics::Shape3DType::kSphere,
        .radius = body.description.radius * scale,
        .halfHeight = body.halfHeight * scale,
        .friction = kFriction};
}

physics::Joint3D jointOf(const PlannedBody& body, const PlannedBody& parent, ecs::Entity connected, float scale) {
    const Place bodyRest = bodyPlaceOf(body, body.rest, 1.0F);
    const Place parentRest = bodyPlaceOf(parent, parent.rest, 1.0F);
    const glm::quat toBody = glm::inverse(body.inBone.rotation);
    const glm::quat toParent = glm::inverse(parentRest.rotation);
    physics::Joint3D joint{
        .type = physics::Joint3DType::kFixed,
        .connected = connected,
        .anchor = toBody * (body.inBone.position * -scale),
        .connectedAnchor = toParent * ((body.rest.position - parentRest.position) * scale),
        .useLimits = true,
        .useRest = true,
        .rest = toVector(glm::normalize(toParent * bodyRest.rotation)),
    };
    const GraphRagdollBody& description = body.description;
    switch (description.joint) {
        case animation::RagdollJoint::kCone:
            joint.type = physics::Joint3DType::kCone;
            joint.axis = kUp;
            joint.swing = glm::radians(description.swing);
            joint.lower = -glm::radians(description.twist);
            joint.upper = glm::radians(description.twist);
            break;
        case animation::RagdollJoint::kHinge:
            joint.type = physics::Joint3DType::kHinge;
            joint.axis = toBody * glm::normalize(description.axis);
            joint.lower = glm::radians(description.min);
            joint.upper = glm::radians(description.max);
            break;
        case animation::RagdollJoint::kFixed:
            break;
    }
    return joint;
}

void placeBones(const model::Skeleton& skeleton, std::span<const BoneGoal> goals, animation::Pose& local,
                std::vector<glm::mat4>& model) {
    model.resize(skeleton.bones.size());
    for (std::size_t bone = 0; bone < skeleton.bones.size(); ++bone) {
        const std::int32_t above = skeleton.bones.at(bone).parent;
        const glm::mat4 parent =
            above != model::kNoParent ? model.at(static_cast<std::size_t>(above)) : glm::mat4{1.0F};
        animation::BoneTransform& transform = local.at(bone);
        if (!goals.empty() && goals.front().bone == bone) {
            const BoneGoal& goal = goals.front();
            transform.rotation = glm::normalize(glm::inverse(placeOf(parent).rotation) * goal.rotation);
            if (goal.position) {
                transform.translation = glm::vec3{glm::inverse(parent) * glm::vec4{*goal.position, 1.0F}};
            }
            goals = goals.subspan(1);
        }
        model.at(bone) = parent * animation::matrixOf(transform);
    }
}

std::optional<glm::quat> headingOf(const glm::quat& turn) {
    const float length = std::hypot(turn.w, turn.y);
    if (length < kTiny) {
        return std::nullopt;
    }
    return glm::quat{turn.w / length, 0.0F, turn.y / length, 0.0F};
}

}  // namespace aylo::plugins::ragdoll
