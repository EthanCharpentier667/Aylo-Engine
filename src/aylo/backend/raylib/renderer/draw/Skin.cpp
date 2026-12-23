/*
** EPITECH PROJECT, 2026
** aylo
** File description:
** Skin
*/

#include "Skin.hpp"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <format>
#include <glm/ext/matrix_float4x4.hpp>
#include <glm/ext/vector_float4.hpp>
#include <glm/ext/vector_uint4_sized.hpp>
#include <glm/gtc/matrix_access.hpp>
#include <optional>
#include <span>
#include <stdexcept>
#include <vector>

#include "aylo/contract/renderer/drawing/StaticMesh.hpp"

namespace aylo::backend::raylib::renderer::draw {
namespace cr = contract::renderer;

void validateMesh(const cr::StaticMeshDesc& desc) {
    if (desc.vertices.empty() || desc.indices.empty()) {
        throw std::invalid_argument("A static mesh needs vertices and indices");
    }
    for (const std::uint32_t index : desc.indices) {
        if (index >= desc.vertices.size()) {
            throw std::invalid_argument(
                std::format("A static mesh index ({}) names no vertex (it has {})", index, desc.vertices.size()));
        }
    }
    for (const cr::StaticMeshPart& part : desc.parts) {
        if (static_cast<std::size_t>(part.indexOffset) + part.indexCount > desc.indices.size()) {
            throw std::invalid_argument("A static mesh part goes past its indices");
        }
    }
    const auto fits = [&desc](std::size_t count) { return count == 0 || count == desc.vertices.size(); };
    if (!fits(desc.joints.size()) || !fits(desc.weights.size()) || desc.joints.empty() != desc.weights.empty()) {
        throw std::invalid_argument("A static mesh's joints and weights are both empty or both one per vertex");
    }
}

std::optional<SkinAttributes> skinAttributesOf(const cr::StaticMeshDesc& desc, const cr::StaticMeshPart& part,
                                               std::size_t corners) {
    if (desc.joints.empty()) {
        return std::nullopt;
    }
    SkinAttributes skin;
    skin.joints.reserve(corners * 4);
    skin.weights.reserve(corners * 4);
    for (std::size_t corner = 0; corner < corners; ++corner) {
        const std::uint32_t vertex = desc.indices.at(part.indexOffset + corner);
        const glm::u16vec4 joints = desc.joints.at(vertex);
        const glm::vec4 weights = desc.weights.at(vertex);
        skin.joints.insert(skin.joints.end(), {static_cast<float>(joints.x), static_cast<float>(joints.y),
                                               static_cast<float>(joints.z), static_cast<float>(joints.w)});
        skin.weights.insert(skin.weights.end(), {weights.x, weights.y, weights.z, weights.w});
    }
    return skin;
}

std::vector<glm::vec4> jointColumnsOf(std::span<const glm::mat4> joints) {
    const std::span<const glm::mat4> sent = joints.first(std::min(joints.size(), kMaxSkinJoints));
    std::vector<glm::vec4> columns;
    columns.reserve(sent.size() * 4);
    for (const glm::mat4& joint : sent) {
        for (const int column : {0, 1, 2, 3}) {
            columns.push_back(glm::column(joint, column));
        }
    }
    return columns;
}

}  // namespace aylo::backend::raylib::renderer::draw
