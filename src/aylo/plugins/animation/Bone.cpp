/*
** EPITECH PROJECT, 2026
** aylo
** File description:
** Bone
*/

#include "plugins/animation/Bone.hpp"

#include <filesystem>
#include <glm/ext/matrix_float3x3.hpp>
#include <glm/ext/matrix_float4x4.hpp>
#include <glm/ext/quaternion_float.hpp>
#include <glm/ext/quaternion_geometric.hpp>
#include <glm/ext/vector_float3.hpp>
#include <glm/geometric.hpp>
#include <glm/gtc/matrix_access.hpp>
#include <glm/gtc/quaternion.hpp>
#include <glm/matrix.hpp>
#include <string_view>

#include "core/asset/AssetId.hpp"
#include "plugins/transform/Transform.hpp"

namespace aylo::plugins::animation {

core::asset::AssetId boneId(std::string_view name) {
    return core::asset::AssetId::fromPath(std::filesystem::path{name});
}

transform::Transform3D transformOf(const glm::mat4& model) {
    const glm::vec3 x{glm::column(model, 0)};
    const glm::vec3 y{glm::column(model, 1)};
    const glm::vec3 z{glm::column(model, 2)};
    glm::vec3 scale{glm::length(x), glm::length(y), glm::length(z)};
    // A mirrored bone keeps its turn in the rotation and its flip in the scale.
    if (glm::determinant(glm::mat3{model}) < 0.0F) {
        scale.x = -scale.x;
    }
    const glm::mat3 axes{scale.x != 0.0F ? x / scale.x : x, scale.y != 0.0F ? y / scale.y : y,
                         scale.z != 0.0F ? z / scale.z : z};
    const glm::quat rotation = glm::normalize(glm::quat_cast(axes));
    return transform::Transform3D{.position = glm::vec3{glm::column(model, 3)},
                                  .rotation = {rotation.x, rotation.y, rotation.z, rotation.w},
                                  .scale = scale};
}

}  // namespace aylo::plugins::animation
