/*
** EPITECH PROJECT, 2027
** aylo
** File description:
** BlendTree
*/

#include "editor/anim/BlendTree.hpp"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <format>
#include <glm/ext/vector_float2.hpp>
#include <iterator>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>

#include "editor/graph/NodeGraph.hpp"
#include "plugins/animation/AnimGraph.hpp"

namespace aylo::editor::anim {
namespace {
namespace animation = plugins::animation;
using animation::AnimGraph;

constexpr float kGap = 70.0F;                              ///< From one column to the next, for the arrows.
constexpr float kRow = 64.0F;                              ///< From one motion to the next.
constexpr glm::vec2 kNodeSize{180.0F, 40.0F};              ///< A motion's box.
constexpr glm::vec2 kEndsSize{150.0F, 40.0F};              ///< The start's and the end's.
constexpr float kMotionsAt = kEndsSize.x + kGap;           ///< Where the motions' column is.
constexpr float kEndAt = kMotionsAt + kNodeSize.x + kGap;  ///< Where the end is.

/// @return Where a motion after those of @p blend goes on its first axis.
float nextPlace(const animation::GraphState& blend) {
    float right = -1.0F;
    for (const animation::GraphMotion& motion : blend.motions) {
        right = std::max(right, motion.x);
    }
    return right + 1.0F;
}

/// @return The text of the node of @p motion, of a blend with a second axis (@p plane) or not.
std::string labelOf(const animation::GraphMotion& motion, bool plane) {
    const std::string_view clip = motion.clip.empty() ? std::string_view{"(rest pose)"} : motion.clip;
    return plane ? std::format("{}  ({:g}, {:g})", clip, motion.x, motion.y) : std::format("{}  {:g}", clip, motion.x);
}
}  // namespace

BlendNodes blendNodesOf(const AnimGraph& graph, std::size_t state) {
    const animation::GraphState& blend = graph.states.at(state);
    BlendNodes shown;
    const auto motions = static_cast<std::uint32_t>(blend.motions.size());
    const float middle = kRow * static_cast<float>(motions > 0 ? motions - 1 : 0) * 0.5F;
    std::string axes = blend.x ? graph.parameters.at(*blend.x).name : std::string{};
    if (blend.y) {
        axes += std::format(", {}", graph.parameters.at(*blend.y).name);
    }
    shown.nodes.push_back(graph::GraphNode{
        .id = kBlendStart, .position = {0.0F, middle}, .size = kEndsSize, .label = std::format("Start: {}", axes)});
    for (std::uint32_t motion = 0; motion < motions; ++motion) {
        shown.nodes.push_back(graph::GraphNode{.id = motion,
                                               .position = {kMotionsAt, kRow * static_cast<float>(motion)},
                                               .size = kNodeSize,
                                               .label = labelOf(blend.motions.at(motion), blend.y.has_value())});
        shown.links.push_back(graph::GraphLink{.from = kBlendStart, .to = motion});
        shown.links.push_back(graph::GraphLink{.from = motion, .to = kBlendEnd});
    }
    shown.nodes.push_back(
        graph::GraphNode{.id = kBlendEnd, .position = {kEndAt, middle}, .size = kEndsSize, .label = "End"});
    return shown;
}

std::optional<std::size_t> motionOfNode(const animation::GraphState& blend, std::uint32_t node) noexcept {
    return node < blend.motions.size() ? std::optional<std::size_t>{node} : std::nullopt;
}

std::size_t addMotion(AnimGraph& graph, std::size_t state) {
    animation::GraphState& blend = graph.states.at(state);
    animation::GraphMotion added{.x = nextPlace(blend)};
    if (!blend.motions.empty()) {
        added.clip = blend.motions.front().clip;
        added.animationsPath = blend.motions.front().animationsPath;
    }
    blend.motions.push_back(std::move(added));
    return blend.motions.size() - 1;
}

std::size_t addClipMotions(AnimGraph& graph, std::size_t state, std::string_view file,
                           std::span<const std::string> clips) {
    animation::GraphState& blend = graph.states.at(state);
    std::size_t added = 0;
    for (const std::string& clip : clips) {
        if (std::ranges::any_of(blend.motions, [&](const animation::GraphMotion& motion) {
                return motion.clip == clip && motion.animationsPath == file;
            })) {
            continue;
        }
        blend.motions.push_back(
            animation::GraphMotion{.clip = clip, .animationsPath = std::string{file}, .x = nextPlace(blend)});
        ++added;
    }
    return added;
}

bool removeMotion(AnimGraph& graph, std::size_t state, std::size_t motion) {
    auto& motions = graph.states.at(state).motions;
    if (motions.size() < 2 || motion >= motions.size()) {
        return false;
    }
    motions.erase(std::next(motions.begin(), static_cast<std::ptrdiff_t>(motion)));
    return true;
}

void setSecondAxis(AnimGraph& graph, std::size_t state, std::optional<std::size_t> parameter) {
    animation::GraphState& blend = graph.states.at(state);
    blend.y = parameter;
    for (std::size_t motion = 0; motion < blend.motions.size(); ++motion) {
        blend.motions.at(motion).y = parameter ? static_cast<float>(motion % 2) : 0.0F;
    }
}

}  // namespace aylo::editor::anim
