/*
** EPITECH PROJECT, 2026
** aylo
** File description:
** StaticMesh
*/

#include "aylo/contract/renderer/drawing/StaticMesh.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <glm/common.hpp>
#include <glm/ext/matrix_float4x4.hpp>
#include <glm/ext/vector_float3.hpp>
#include <glm/ext/vector_float4.hpp>
#include <glm/ext/vector_uint4_sized.hpp>
#include <glm/gtc/matrix_access.hpp>
#include <map>
#include <optional>
#include <span>
#include <utility>
#include <vector>

namespace aylo::contract::renderer {

StaticMeshBounds computeBounds(const StaticMeshDesc& desc) noexcept {
    if (desc.vertices.empty()) {
        return StaticMeshBounds{};
    }
    StaticMeshBounds bounds{.min = desc.vertices.front().position, .max = desc.vertices.front().position};
    for (const StaticMeshVertex& vertex : desc.vertices) {
        bounds.min = glm::min(bounds.min, vertex.position);
        bounds.max = glm::max(bounds.max, vertex.position);
    }
    return bounds;
}

std::vector<JointBounds> computeJointBounds(const StaticMeshDesc& desc) {
    if (desc.joints.size() != desc.vertices.size() || desc.weights.size() != desc.vertices.size()) {
        return {};
    }
    std::map<std::uint32_t, StaticMeshBounds> boxes;
    const auto grow = [&boxes](std::uint32_t joint, const glm::vec3& position) {
        const auto [found, added] = boxes.try_emplace(joint, StaticMeshBounds{.min = position, .max = position});
        if (!added) {
            found->second.min = glm::min(found->second.min, position);
            found->second.max = glm::max(found->second.max, position);
        }
    };
    for (std::size_t vertex = 0; vertex < desc.vertices.size(); ++vertex) {
        const glm::vec3& position = desc.vertices.at(vertex).position;
        const glm::u16vec4& joints = desc.joints.at(vertex);
        const glm::vec4& weights = desc.weights.at(vertex);
        const std::array slots{std::pair{joints.x, weights.x}, std::pair{joints.y, weights.y},
                               std::pair{joints.z, weights.z}, std::pair{joints.w, weights.w}};
        bool moved = false;
        for (const auto& [joint, weight] : slots) {
            if (weight > 0.0F) {
                grow(joint, position);
                moved = true;
            }
        }
        if (!moved) {
            grow(JointBounds::kNoJoint, position);
        }
    }
    std::vector<JointBounds> parts;
    parts.reserve(boxes.size());
    for (const auto& [joint, bounds] : boxes) {
        parts.push_back(JointBounds{.joint = joint, .bounds = bounds});
    }
    return parts;
}

StaticMeshBounds placeBounds(const StaticMeshBounds& bounds, const glm::mat4& world) noexcept {
    const glm::vec3 center{world * glm::vec4{(bounds.min + bounds.max) * 0.5F, 1.0F}};
    const glm::vec3 half = (bounds.max - bounds.min) * 0.5F;
    // Each axis of the box, turned, reaches this far along the axes of the world.
    const glm::vec3 extent = (glm::abs(glm::vec3{glm::column(world, 0)}) * half.x) +
                             (glm::abs(glm::vec3{glm::column(world, 1)}) * half.y) +
                             (glm::abs(glm::vec3{glm::column(world, 2)}) * half.z);
    return StaticMeshBounds{.min = center - extent, .max = center + extent};
}

StaticMeshBounds placeBounds(std::span<const JointBounds> parts, std::span<const glm::mat4> joints,
                             const glm::mat4& world) noexcept {
    std::optional<StaticMeshBounds> box;
    for (const JointBounds& part : parts) {
        // A joint past the end follows no joint, as in the shaders.
        const StaticMeshBounds placed = part.joint < joints.size()
                                            ? placeBounds(part.bounds, world * joints.subspan(part.joint, 1).front())
                                            : placeBounds(part.bounds, world);
        box = box ? StaticMeshBounds{.min = glm::min(box->min, placed.min), .max = glm::max(box->max, placed.max)}
                  : placed;
    }
    return box.value_or(StaticMeshBounds{});
}

}  // namespace aylo::contract::renderer
