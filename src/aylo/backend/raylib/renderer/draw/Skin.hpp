/*
** EPITECH PROJECT, 2026
** aylo
** File description:
** Skin
*/

#pragma once

#include <cstddef>
#include <glm/ext/matrix_float4x4.hpp>
#include <glm/ext/vector_float4.hpp>
#include <optional>
#include <span>
#include <vector>

#include "aylo/contract/renderer/drawing/StaticMesh.hpp"
#include "backend/raylib/Export.hpp"

/// @file
/// @brief What the raylib renderer sends its skinning shader, computed without OpenGL so it can be tested.

namespace aylo::backend::raylib::renderer::draw {

/// @brief The most joint matrices a skinned draw sends: a joint past it moves its vertices as the identity, which
/// leaves them in their bind pose. 128 matrices are 512 vec4 uniforms, which every desktop OpenGL 3.3 driver takes.
inline constexpr std::size_t kMaxSkinJoints = 128;

/// @brief The skin of a part, one value per corner of its triangles, as raylib's unindexed mesh has them.
struct SkinAttributes {
    std::vector<float> joints;   ///< 4 joint indices per corner, as floats (exact up to 2^24).
    std::vector<float> weights;  ///< 4 weights per corner.
};

/// @brief Checks what the raylib renderer reads of a model, as the Vulkan renderer does.
/// @throws std::invalid_argument If it has no vertices or indices, an index names no vertex, a part goes past its
/// indices, or its joints and weights are not both empty or both one per vertex.
AYLO_BACKEND_RAYLIB_API void validateMesh(const contract::renderer::StaticMeshDesc& desc);

/// @return The skin of the first @p corners corners of @p part, or nothing when @p desc has no skin.
/// @pre validateMesh(desc) passed and @p part lies in its indices.
[[nodiscard]] AYLO_BACKEND_RAYLIB_API std::optional<SkinAttributes> skinAttributesOf(
    const contract::renderer::StaticMeshDesc& desc, const contract::renderer::StaticMeshPart& part,
    std::size_t corners);

/// @return The columns of the first kMaxSkinJoints matrices of @p joints, four per matrix, as the shader reads them.
[[nodiscard]] AYLO_BACKEND_RAYLIB_API std::vector<glm::vec4> jointColumnsOf(std::span<const glm::mat4> joints);

}  // namespace aylo::backend::raylib::renderer::draw
