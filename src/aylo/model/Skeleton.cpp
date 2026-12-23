/*
** EPITECH PROJECT, 2026
** aylo
** File description:
** Skeleton
*/

#include "Skeleton.hpp"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <glm/ext/matrix_float4x4.hpp>
#include <glm/ext/matrix_transform.hpp>
#include <glm/ext/quaternion_float.hpp>
#include <glm/ext/vector_float3.hpp>
#include <glm/gtc/quaternion.hpp>
#include <iterator>
#include <optional>
#include <string_view>
#include <vector>

namespace aylo::model {

std::optional<std::uint32_t> Skeleton::find(const std::string_view name) const noexcept {
    const auto found = std::ranges::find(bones, name, &Bone::name);
    if (found == bones.end()) {
        return std::nullopt;
    }
    return static_cast<std::uint32_t>(std::distance(bones.begin(), found));
}

std::vector<glm::mat4> Skeleton::restPose() const {
    std::vector<glm::mat4> pose(bones.size(), glm::mat4{1.0F});
    for (std::size_t index = 0; index < bones.size(); ++index) {
        const Bone& bone = bones.at(index);
        const glm::mat4 local = composeTransform(bone.translation, bone.rotation, bone.scale);
        pose.at(index) = bone.parent == kNoParent ? local : pose.at(static_cast<std::size_t>(bone.parent)) * local;
    }
    return pose;
}

glm::mat4 composeTransform(const glm::vec3& translation, const glm::quat& rotation, const glm::vec3& scale) noexcept {
    return glm::scale(glm::translate(glm::mat4{1.0F}, translation) * glm::mat4_cast(rotation), scale);
}

}  // namespace aylo::model
