/*
** EPITECH PROJECT, 2026
** aylo
** File description:
** StaticMeshDrawData
*/

#include "StaticMeshDrawData.hpp"

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <format>
#include <glm/ext/matrix_float4x4.hpp>
#include <glm/ext/vector_float4.hpp>
#include <glm/ext/vector_uint4.hpp>
#include <glm/matrix.hpp>
#include <stdexcept>

#include "aylo/contract/renderer/drawing/StaticMesh.hpp"
#include "aylo/contract/renderer/shaders/CompiledShader.hpp"

namespace aylo::render::vulkan::rendering {

namespace {

/// @brief Determinants below this are treated as 0: the matrix flattens the model and has no useful inverse.
constexpr float kMinDeterminant = 1e-12F;

}  // namespace

StaticMeshDrawData makeStaticMeshDrawData(const glm::mat4& world, const glm::vec4& color,
                                          const contract::renderer::StaticMeshBounds& bounds,
                                          const contract::renderer::ShaderInstanceValues& instance,
                                          bool receiveShadows) noexcept {
    StaticMeshDrawData data{.model = world,
                            .color = color,
                            .boundsMin = glm::vec4{bounds.min, receiveShadows ? 1.0F : 0.0F},
                            .boundsMax = glm::vec4{bounds.max, 0.0F},
                            .instance = instance};
    if (std::abs(glm::determinant(world)) > kMinDeterminant) {
        data.inverseModel = glm::inverse(world);
        data.normal = glm::transpose(data.inverseModel);
    }
    return data;
}

glm::uvec4 skinRangeOf(bool skinned, std::uint32_t first, std::uint32_t count, std::size_t given) noexcept {
    if (!skinned || count == 0 || static_cast<std::size_t>(first) + count > given) {
        return glm::uvec4{0U};
    }
    return glm::uvec4{first, count, 0U, 0U};
}

void validateStaticMesh(const contract::renderer::StaticMeshDesc& desc) {
    if (desc.vertices.empty() || desc.indices.empty()) {
        throw std::invalid_argument("A static mesh needs vertices and indices");
    }
    for (const std::uint32_t index : desc.indices) {
        if (index >= desc.vertices.size()) {
            throw std::invalid_argument(
                std::format("A static mesh index ({}) names no vertex (it has {})", index, desc.vertices.size()));
        }
    }
    for (const contract::renderer::StaticMeshPart& part : desc.parts) {
        if (static_cast<std::size_t>(part.indexOffset) + part.indexCount > desc.indices.size()) {
            throw std::invalid_argument("A static mesh part goes past its indices");
        }
    }
    const auto fits = [&desc](std::size_t count) { return count == 0 || count == desc.vertices.size(); };
    if (!fits(desc.tangents.size()) || !fits(desc.colors.size()) || !fits(desc.uv2.size()) ||
        !fits(desc.joints.size()) || !fits(desc.weights.size())) {
        throw std::invalid_argument(
            "A static mesh's tangents, colours, second UVs, joints and weights are empty or one per vertex");
    }
    if (desc.joints.empty() != desc.weights.empty()) {
        throw std::invalid_argument("A static mesh's joints and weights are given together, or neither");
    }
}

}  // namespace aylo::render::vulkan::rendering
