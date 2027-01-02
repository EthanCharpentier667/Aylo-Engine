/*
** EPITECH PROJECT, 2027
** aylo
** File description:
** BlendTree
*/

#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "editor/Export.hpp"
#include "editor/graph/NodeGraph.hpp"
#include "plugins/animation/AnimGraph.hpp"

/// @brief A blend state shown as a graph of its own, and the edits made there, with no ImGui, so tests drive them.
namespace aylo::editor::anim {

inline constexpr std::uint32_t kBlendStart = 0xFFFFFFFEU;  ///< The node a blend starts from: the parameters it reads.
inline constexpr std::uint32_t kBlendEnd = 0xFFFFFFFDU;    ///< The node its motions end in: the pose they give.

/// @brief A blend as the node graph widget takes it: its start, its motions in the file's order, its end.
struct BlendNodes {
    std::vector<graph::GraphNode> nodes;  ///< A motion's id is its index.
    std::vector<graph::GraphLink> links;  ///< From the start to each motion, and from each to the end.
};

/// @return The blend state @p state of @p graph as nodes, laid out from left to right.
[[nodiscard]] AYLO_EDITOR_API BlendNodes blendNodesOf(const plugins::animation::AnimGraph& graph, std::size_t state);

/// @return The motion of @p blend whose node is @p node; none for the start, the end, or one since removed.
[[nodiscard]] AYLO_EDITOR_API std::optional<std::size_t> motionOfNode(const plugins::animation::GraphState& blend,
                                                                      std::uint32_t node) noexcept;

/// @brief Adds a motion to the blend state @p state, past the others on its first axis, playing the clip of the first.
/// @return Its index.
AYLO_EDITOR_API std::size_t addMotion(plugins::animation::AnimGraph& graph, std::size_t state);

/// @brief Adds a motion per clip of @p clips, the clips of the file @p file, past the others on the first axis. A clip
/// of that file the blend has already gets none.
/// @return How many were added.
AYLO_EDITOR_API std::size_t addClipMotions(plugins::animation::AnimGraph& graph, std::size_t state,
                                           std::string_view file, std::span<const std::string> clips);

/// @brief Removes the motion @p motion of the blend state @p state.
/// @return False, and nothing changed, when it is the last: a blend has one at least.
AYLO_EDITOR_API bool removeMotion(plugins::animation::AnimGraph& graph, std::size_t state, std::size_t motion);

/// @brief Makes the blend state @p state follow the parameter @p parameter on its second axis, its motions put apart on
/// it; none: it has one axis again.
AYLO_EDITOR_API void setSecondAxis(plugins::animation::AnimGraph& graph, std::size_t state,
                                   std::optional<std::size_t> parameter);

}  // namespace aylo::editor::anim
