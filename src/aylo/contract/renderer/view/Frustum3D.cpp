/*
** EPITECH PROJECT, 2026
** aylo
** File description:
** Frustum3D
*/

#include "aylo/contract/renderer/view/Frustum3D.hpp"

#include <algorithm>
#include <array>
#include <glm/common.hpp>
#include <glm/ext/matrix_float4x4.hpp>
#include <glm/ext/vector_float3.hpp>
#include <glm/ext/vector_float4.hpp>
#include <glm/geometric.hpp>
#include <glm/gtc/matrix_access.hpp>

#include "aylo/contract/renderer/drawing/StaticMesh.hpp"

namespace aylo::contract::renderer {
namespace {
/// @return The planes a point is inside of when its clip position is -w <= x <= w, -w <= y <= w and 0 <= z <= w: each
/// is a sum of rows of the matrix.
std::array<glm::vec4, 6> planesOf(const glm::mat4& viewProjection) noexcept {
    const glm::vec4 x = glm::row(viewProjection, 0);
    const glm::vec4 y = glm::row(viewProjection, 1);
    const glm::vec4 z = glm::row(viewProjection, 2);
    const glm::vec4 w = glm::row(viewProjection, 3);
    return {w + x, w - x, w + y, w - y, z, w - z};
}
}  // namespace

Frustum3D::Frustum3D(const glm::mat4& viewProjection) noexcept : _planes{planesOf(viewProjection)} {}

bool Frustum3D::sees(const StaticMeshBounds& box) const noexcept {
    const glm::vec3 center = (box.min + box.max) * 0.5F;
    const glm::vec3 extent = (box.max - box.min) * 0.5F;
    // The corner of the box the farthest inside of each plane: when even that one is outside, all the box is.
    return std::ranges::all_of(_planes, [&center, &extent](const glm::vec4& plane) {
        const glm::vec3 normal{plane};
        return glm::dot(normal, center) + glm::dot(glm::abs(normal), extent) + plane.w >= 0.0F;
    });
}

}  // namespace aylo::contract::renderer
