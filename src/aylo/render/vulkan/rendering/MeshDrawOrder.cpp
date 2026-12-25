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
#include <tuple>
#include <unordered_map>
#include <vector>
#include <vulkan/vulkan_hash.hpp>

#include "aylo/contract/renderer/drawing/StaticMesh.hpp"
#include "aylo/contract/renderer/view/Frustum3D.hpp"

namespace aylo::render::vulkan::rendering {

namespace {

/// @return How far @p center is from @p viewpoint, to sort by: larger is farther.
float farness(const glm::vec3& center, const MeshViewpoint& viewpoint) noexcept {
    const glm::vec3 offset = center - viewpoint.position;
    return viewpoint.perspective ? glm::dot(offset, offset) : glm::dot(offset, viewpoint.forward);
}

/// @return The key of draw @p index.
const MeshDrawKey& keyOf(std::span<const MeshDrawKey> draws, std::uint32_t index) {
    return draws.subspan(index, 1).front();
}

/// @brief Hashes a binding.
struct BindingHash {
    [[nodiscard]] std::size_t operator()(const MeshBinding& binding) const noexcept {
        constexpr std::size_t kSpread = 31;
        std::size_t hash = std::hash<const void*>{}(binding.mesh);
        hash = (hash * kSpread) + binding.part;
        hash = (hash * kSpread) + std::hash<const void*>{}(binding.pipeline);
        return (hash * kSpread) + std::hash<vk::DescriptorSet>{}(binding.material);
    }
};

/// @brief Adds draw @p index to @p instances: to the last call if it binds the same, else to a new one.
void addTo(std::vector<std::uint32_t>& instances, std::vector<MeshBatch>& batches, std::span<const MeshDrawKey> draws,
           std::uint32_t index) {
    if (batches.empty() || keyOf(draws, instances.back()).binding != keyOf(draws, index).binding) {
        batches.push_back(MeshBatch{.first = static_cast<std::uint32_t>(instances.size())});
    }
    instances.push_back(index);
    ++batches.back().count;
}

}  // namespace

bool isSeen(const std::optional<contract::renderer::StaticMeshBounds>& box,
            const std::optional<contract::renderer::Frustum3D>& frustum) noexcept {
    return !box || !frustum || frustum->sees(*box);
}

void orderMeshDraws(std::span<const MeshDrawKey> draws, MeshDrawOrder& order) {
    order.opaque.clear();
    order.blended.clear();
    /// What an opaque draw is sorted by: between which draws that keep their place, its layer, its binding's rank.
    using Rank = std::tuple<std::uint32_t, std::uint32_t, std::uint32_t>;
    std::vector<Rank> ranks(draws.size());
    std::unordered_map<MeshBinding, std::uint32_t, BindingHash> bindings;
    std::uint32_t section = 0;
    std::uint32_t index = 0;
    for (const MeshDrawKey& draw : draws) {
        if (draw.transparent) {
            order.blended.push_back(index++);
            continue;
        }
        const auto [found, added] = bindings.try_emplace(draw.binding, static_cast<std::uint32_t>(bindings.size()));
        section += draw.keepsPlace ? 1U : 0U;
        ranks.at(index) = Rank{section, draw.layer, found->second};
        section += draw.keepsPlace ? 1U : 0U;
        order.opaque.push_back(index++);
    }
    std::ranges::stable_sort(order.opaque, {}, [&ranks](std::uint32_t draw) { return ranks.at(draw); });
}

void batchPicture(std::span<const MeshDrawKey> draws, const MeshDrawOrder& order, const MeshViewpoint& viewpoint,
                  std::vector<std::uint32_t>& instances, std::vector<MeshBatch>& batches) {
    batches.clear();
    const auto seen = [&draws, &viewpoint](std::uint32_t draw) {
        return isSeen(keyOf(draws, draw).box, viewpoint.frustum);
    };
    for (const std::uint32_t draw : order.opaque) {
        if (seen(draw)) {
            addTo(instances, batches, draws, draw);
        }
    }
    std::vector<std::uint32_t> blended;
    std::ranges::copy_if(order.blended, std::back_inserter(blended), seen);
    std::ranges::stable_sort(blended, std::ranges::greater{}, [&draws, &viewpoint](std::uint32_t draw) {
        return farness(keyOf(draws, draw).center, viewpoint);
    });
    for (const std::uint32_t draw : blended) {
        addTo(instances, batches, draws, draw);
    }
}

void batchCasters(std::span<const MeshDrawKey> draws, const MeshDrawOrder& order,
                  const contract::renderer::Frustum3D& covered, std::vector<std::uint32_t>& instances,
                  std::vector<MeshBatch>& batches) {
    batches.clear();
    for (const std::uint32_t draw : order.opaque) {
        const MeshDrawKey& key = keyOf(draws, draw);
        if (key.castsShadow && isSeen(key.box, covered)) {
            addTo(instances, batches, draws, draw);
        }
    }
}

}  // namespace aylo::render::vulkan::rendering
