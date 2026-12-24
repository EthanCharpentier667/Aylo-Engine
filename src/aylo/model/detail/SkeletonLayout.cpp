/*
** EPITECH PROJECT, 2026
** aylo
** File description:
** SkeletonLayout
*/

#include "SkeletonLayout.hpp"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <format>
#include <glm/ext/vector_float4.hpp>
#include <glm/ext/vector_uint4_sized.hpp>
#include <glm/matrix.hpp>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "aylo/model/Skeleton.hpp"
#include "core/asset/exceptions/AssetExceptions.hpp"

namespace aylo::model::detail {

std::optional<std::uint32_t> SkeletonLayout::boneOf(const std::size_t node) const {
    if (node >= boneOfNode.size() || boneOfNode.at(node) == kNoParent) {
        return std::nullopt;
    }
    return static_cast<std::uint32_t>(boneOfNode.at(node));
}

std::uint32_t SkeletonLayout::staticBoneOf() {
    if (!staticBone) {
        skeleton.bones.push_back(Bone{.name = std::string{kStaticBone}});
        staticBone = static_cast<std::uint32_t>(skeleton.bones.size() - 1);
    }
    return *staticBone;
}

SkeletonLayout layOutSkeleton(const std::vector<SourceNode>& nodes, const std::string_view path) {
    SkeletonLayout layout;
    layout.boneOfNode.assign(nodes.size(), kNoParent);
    std::vector<bool> kept(nodes.size(), false);
    const auto keepWithAncestors = [&nodes, &kept](std::size_t node) {
        for (auto at = static_cast<std::int32_t>(node); at != kNoParent && !kept.at(static_cast<std::size_t>(at));
             at = nodes.at(static_cast<std::size_t>(at)).parent) {
            kept.at(static_cast<std::size_t>(at)) = true;
        }
    };
    for (std::size_t node = 0; node < nodes.size(); ++node) {
        if (nodes.at(node).moves) {
            keepWithAncestors(node);
        }
    }
    // A mesh below a kept node follows it: it is kept too, with the nodes between.
    std::vector<bool> below(nodes.size(), false);
    for (std::size_t node = 0; node < nodes.size(); ++node) {
        const std::int32_t parent = nodes.at(node).parent;
        if (parent != kNoParent) {
            const auto up = static_cast<std::size_t>(parent);
            below.at(node) = kept.at(up) || below.at(up);
        }
    }
    for (std::size_t node = 0; node < nodes.size(); ++node) {
        if (nodes.at(node).mesh && below.at(node)) {
            keepWithAncestors(node);
        }
    }
    for (std::size_t node = 0; node < nodes.size(); ++node) {
        if (!kept.at(node)) {
            continue;
        }
        const SourceNode& source = nodes.at(node);
        if (layout.skeleton.bones.size() >= kMaxBones) {
            throw core::asset::exceptions::AssetLoadException{
                std::format("Model '{}': more than {} bones", path, kMaxBones)};
        }
        const std::int32_t parent =
            source.parent == kNoParent ? kNoParent : layout.boneOfNode.at(static_cast<std::size_t>(source.parent));
        layout.skeleton.bones.push_back(Bone{.name = source.name,
                                             .parent = parent,
                                             .translation = source.translation,
                                             .rotation = source.rotation,
                                             .scale = source.scale,
                                             .inverseBind = glm::inverse(source.world)});
        layout.boneOfNode.at(node) = static_cast<std::int32_t>(layout.skeleton.bones.size() - 1);
    }
    return layout;
}

std::optional<Influences> strongestInfluences(std::vector<std::pair<std::uint32_t, float>> influences) {
    std::erase_if(influences, [](const auto& influence) { return !(influence.second > 0.0F); });
    if (influences.empty()) {
        return std::nullopt;
    }
    std::ranges::stable_sort(influences, [](const auto& a, const auto& b) { return a.second > b.second; });
    influences.resize(std::min<std::size_t>(influences.size(), 4));
    float total = 0.0F;
    for (const auto& influence : influences) {
        total += influence.second;
    }
    std::array<std::uint16_t, 4> bones{};
    std::array<float, 4> weights{};
    for (std::size_t index = 0; index < influences.size(); ++index) {
        bones.at(index) = static_cast<std::uint16_t>(influences.at(index).first);
        weights.at(index) = influences.at(index).second / total;
    }
    return Influences{.bones = glm::u16vec4{bones.at(0), bones.at(1), bones.at(2), bones.at(3)},
                      .weights = glm::vec4{weights.at(0), weights.at(1), weights.at(2), weights.at(3)}};
}

}  // namespace aylo::model::detail
