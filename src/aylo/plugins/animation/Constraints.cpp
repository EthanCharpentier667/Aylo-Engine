/*
** EPITECH PROJECT, 2026
** aylo
** File description:
** Constraints
*/

#include "plugins/animation/Constraints.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <glm/ext/matrix_float4x4.hpp>
#include <glm/ext/quaternion_common.hpp>
#include <glm/ext/quaternion_float.hpp>
#include <glm/ext/quaternion_geometric.hpp>
#include <glm/ext/quaternion_trigonometric.hpp>
#include <glm/ext/scalar_constants.hpp>
#include <glm/ext/vector_float3.hpp>
#include <glm/geometric.hpp>
#include <glm/gtc/matrix_access.hpp>
#include <vector>

#include "aylo/model/Skeleton.hpp"
#include "plugins/animation/Bone.hpp"
#include "plugins/animation/Pose.hpp"
#include "plugins/transform/Transform.hpp"

namespace aylo::plugins::animation {
namespace {
/// Below this, a length is none and two directions are the same.
constexpr float kEpsilon = 1e-6F;

/// @return The rotation of the model-space matrix @p model, its scale taken out.
glm::quat rotationOf(const glm::mat4& model) {
    const transform::Transform3D parts = transformOf(model);
    return glm::quat{parts.rotation.w, parts.rotation.x, parts.rotation.y, parts.rotation.z};
}

/// @return The position of the model-space matrix @p model.
glm::vec3 positionOf(const glm::mat4& model) { return glm::vec3{glm::column(model, 3)}; }

/// @return The model-space rotation of the parent of @p bone; the identity for a bone with none.
glm::quat parentRotationOf(const model::Skeleton& skeleton, const std::vector<glm::mat4>& model, std::size_t bone) {
    const std::int32_t parent = skeleton.bones.at(bone).parent;
    return parent == model::kNoParent ? glm::quat{1.0F, 0.0F, 0.0F, 0.0F}
                                      : rotationOf(model.at(static_cast<std::size_t>(parent)));
}

/// @brief Sets the local rotation of @p bone so that its model-space rotation is @p rotation.
void setModelRotation(const model::Skeleton& skeleton, Pose& local, const std::vector<glm::mat4>& model,
                      std::size_t bone, const glm::quat& rotation) {
    local.at(bone).rotation = glm::normalize(glm::inverse(parentRotationOf(skeleton, model, bone)) * rotation);
}

/// @return A unit vector square to the unit vector @p direction.
glm::vec3 squareTo(const glm::vec3& direction) {
    const glm::vec3 other = std::abs(direction.x) < 0.9F ? glm::vec3{1.0F, 0.0F, 0.0F} : glm::vec3{0.0F, 1.0F, 0.0F};
    return glm::normalize(glm::cross(direction, other));
}

/// @return The angle between the unit vectors @p from and @p to, in radians.
float angleBetween(const glm::vec3& from, const glm::vec3& to) {
    return std::acos(std::clamp(glm::dot(from, to), -1.0F, 1.0F));
}

/// @return The shortest rotation that turns the unit vector @p from onto the unit vector @p to.
glm::quat rotationBetween(const glm::vec3& from, const glm::vec3& to) {
    const glm::vec3 axis = glm::cross(from, to);
    if (glm::length(axis) < kEpsilon) {
        return glm::dot(from, to) > 0.0F ? glm::quat{1.0F, 0.0F, 0.0F, 0.0F}
                                         : glm::angleAxis(glm::pi<float>(), squareTo(from));
    }
    return glm::angleAxis(angleBetween(from, to), glm::normalize(axis));
}

/// @return The interior angle of a triangle at the corner between the sides @p near and @p other, facing @p far.
float cornerAngle(float near, float other, float far) {
    return std::acos(std::clamp(((near * near) + (other * other) - (far * far)) / (2.0F * near * other), -1.0F, 1.0F));
}

/// @return @p vector without its part along the unit vector @p axis.
glm::vec3 flattened(const glm::vec3& vector, const glm::vec3& axis) { return vector - (axis * glm::dot(vector, axis)); }
}  // namespace

void solveLookAt(const model::Skeleton& skeleton, Pose& local, std::vector<glm::mat4>& model, const LookAtGoal& goal) {
    const float weight = std::clamp(goal.weight, 0.0F, 1.0F);
    const glm::mat4& placed = model.at(goal.bone);
    const glm::vec3 toTarget = goal.target - positionOf(placed);
    if (weight <= 0.0F || glm::length(toTarget) < kEpsilon || glm::length(goal.axis) < kEpsilon) {
        return;
    }
    const glm::quat rotation = rotationOf(placed);
    const glm::vec3 pointed = glm::normalize(rotation * glm::normalize(goal.axis));
    glm::vec3 wanted = glm::normalize(toTarget);
    const float maxAngle = std::max(goal.maxAngle, 0.0F);
    if (angleBetween(pointed, wanted) > maxAngle) {
        const glm::vec3 axis = glm::cross(pointed, wanted);
        wanted =
            glm::angleAxis(maxAngle, glm::length(axis) < kEpsilon ? squareTo(pointed) : glm::normalize(axis)) * pointed;
    }
    const glm::quat animated = local.at(goal.bone).rotation;
    setModelRotation(skeleton, local, model, goal.bone, glm::normalize(rotationBetween(pointed, wanted) * rotation));
    local.at(goal.bone).rotation = glm::slerp(animated, local.at(goal.bone).rotation, weight);
    toModelSpace(skeleton, local, model);
}

bool solveTwoBone(const model::Skeleton& skeleton, Pose& local, std::vector<glm::mat4>& model,
                  const TwoBoneGoal& goal) {
    const std::size_t end = goal.bone;
    const std::int32_t middleIndex = skeleton.bones.at(end).parent;
    if (middleIndex == model::kNoParent) {
        return false;
    }
    const auto middle = static_cast<std::size_t>(middleIndex);
    const std::int32_t startIndex = skeleton.bones.at(middle).parent;
    if (startIndex == model::kNoParent) {
        return false;
    }
    const auto start = static_cast<std::size_t>(startIndex);
    const glm::vec3 a = positionOf(model.at(start));
    const glm::vec3 b = positionOf(model.at(middle));
    const glm::vec3 c = positionOf(model.at(end));
    const float upper = glm::length(b - a);
    const float lower = glm::length(c - b);
    const float weight = std::clamp(goal.weight, 0.0F, 1.0F);
    if (upper < kEpsilon || lower < kEpsilon || weight <= 0.0F) {
        return false;
    }
    const glm::quat animatedStart = local.at(start).rotation;
    const glm::quat animatedMiddle = local.at(middle).rotation;
    const glm::quat animatedEnd = local.at(end).rotation;
    const glm::quat endRotation = rotationOf(model.at(end));

    // 1. Bend the middle bone so that the chain spans the distance to the target (straight when out of reach).
    const float reach = std::clamp(glm::length(goal.target - a), kEpsilon, (upper + lower) * (1.0F - kEpsilon));
    const glm::vec3 toStart = glm::normalize(a - b);
    const glm::vec3 toEnd = glm::normalize(c - b);
    glm::vec3 hinge = glm::cross(toStart, toEnd);
    if (glm::length(hinge) < kEpsilon) {
        // A straight chain: any side, the pole (or the animation) turns it after.
        hinge = squareTo(toStart);
    }
    const float bend = cornerAngle(upper, lower, reach) - angleBetween(toStart, toEnd);
    setModelRotation(skeleton, local, model, middle,
                     glm::normalize(glm::angleAxis(bend, glm::normalize(hinge)) * rotationOf(model.at(middle))));
    toModelSpace(skeleton, local, model);

    // 2. Swing the chain from its start so that its end points at the target.
    const glm::vec3 toTarget = goal.target - a;
    if (glm::length(toTarget) >= kEpsilon) {
        const glm::vec3 reached = glm::normalize(positionOf(model.at(end)) - a);
        setModelRotation(
            skeleton, local, model, start,
            glm::normalize(rotationBetween(reached, glm::normalize(toTarget)) * rotationOf(model.at(start))));
        toModelSpace(skeleton, local, model);

        // 3. Turn it about the line to the target so that the middle bone points to the pole.
        if (goal.pole) {
            const glm::vec3 line = glm::normalize(toTarget);
            const glm::vec3 knee = flattened(positionOf(model.at(middle)) - a, line);
            const glm::vec3 pole = flattened(*goal.pole - a, line);
            if (glm::length(knee) >= kEpsilon && glm::length(pole) >= kEpsilon) {
                const float twist = std::atan2(glm::dot(glm::cross(knee, pole), line), glm::dot(knee, pole));
                setModelRotation(skeleton, local, model, start,
                                 glm::normalize(glm::angleAxis(twist, line) * rotationOf(model.at(start))));
                toModelSpace(skeleton, local, model);
            }
        }
    }

    // 4. The end keeps the orientation the animation gave it, and the whole is blended by the weight.
    setModelRotation(skeleton, local, model, end, endRotation);
    local.at(start).rotation = glm::slerp(animatedStart, local.at(start).rotation, weight);
    local.at(middle).rotation = glm::slerp(animatedMiddle, local.at(middle).rotation, weight);
    local.at(end).rotation = glm::slerp(animatedEnd, local.at(end).rotation, weight);
    toModelSpace(skeleton, local, model);
    return true;
}

}  // namespace aylo::plugins::animation
