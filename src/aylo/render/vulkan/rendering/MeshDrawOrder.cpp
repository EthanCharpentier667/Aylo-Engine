/*
** EPITECH PROJECT, 2026
** aylo
** File description:
** MeshDrawOrder
*/

#include "MeshDrawOrder.hpp"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <glm/ext/vector_float3.hpp>
#include <glm/geometric.hpp>
#include <iterator>
#include <optional>
#include <span>
#include <vector>

#include "aylo/contract/renderer/drawing/StaticMesh.hpp"
#include "aylo/contract/renderer/view/Frustum3D.hpp"

namespace aylo::render::vulkan::rendering {

namespace {

/// @return How far @p center is from @p viewpoint, to sort by: larger is farther.
float farness(const glm::vec3& center, const MeshViewpoint& viewpoint) noexcept {
    const glm::vec3 offset = center - viewpoint.position;
    return viewpoint.perspective ? glm::dot(offset, offset) : glm::dot(offset, viewpoint.forward);
}

}  // namespace

bool isSeen(const std::optional<contract::renderer::StaticMeshBounds>& box,
            const std::optional<contract::renderer::Frustum3D>& frustum) noexcept {
    return !box || !frustum || frustum->sees(*box);
}

void orderMeshDraws(std::span<const MeshDrawKey> draws, const MeshViewpoint& viewpoint,
                    std::vector<std::uint32_t>& order) {
    order.clear();
    const auto add = [&draws, &viewpoint, &order](bool transparent) {
        std::uint32_t index = 0;
        for (const MeshDrawKey& draw : draws) {
            if (draw.transparent == transparent && isSeen(draw.box, viewpoint.frustum)) {
                order.push_back(index);
            }
            ++index;
        }
    };
    add(false);
    const auto firstBlended = static_cast<std::ptrdiff_t>(order.size());
    add(true);
    std::ranges::stable_sort(
        std::next(order.begin(), firstBlended), order.end(), std::ranges::greater{},
        [&draws, &viewpoint](std::uint32_t draw) { return farness(draws.subspan(draw, 1).front().center, viewpoint); });
}

}  // namespace aylo::render::vulkan::rendering
