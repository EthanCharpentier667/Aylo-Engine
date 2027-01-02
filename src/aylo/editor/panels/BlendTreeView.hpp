/*
** EPITECH PROJECT, 2027
** aylo
** File description:
** BlendTreeView
*/

#pragma once

#include <cstddef>
#include <optional>

#include "GraphEditor.hpp"
#include "editor/EditorState.hpp"
#include "plugins/animation/AnimGraph.hpp"

namespace aylo::contract::renderer {
class IRenderer;
}  // namespace aylo::contract::renderer

/// @brief A blend state entered in the Animator panel: its motions as a graph of their own, between its start and its
/// end. Private to the panels.
namespace aylo::editor::panels {

/// @brief Shows the blend state @p state of @p graph in place of its layer, its motion @p motion selected if given.
void enterBlend(EditorState& state, const plugins::animation::AnimGraph& graph, std::size_t blend,
                std::optional<std::size_t> motion = std::nullopt);

/// @return The blend state shown, its index; none: the layer is, or the state entered is gone or blends no more.
[[nodiscard]] std::optional<std::size_t> enteredBlend(const GraphEditor& editor);

/// @return The motion of the blend @p blend selected in it, if one is.
[[nodiscard]] std::optional<std::size_t> selectedMotion(const GraphEditor& editor, std::size_t blend);

/// @brief The way back to the layer, and the graph of the blend @p blend: its motions are selected, added, removed.
/// Under it, the blend plays alone (drawBlendPreview()), and the graph says the weight of each motion.
void drawBlendTree(const GraphEditor& editor, contract::renderer::IRenderer& renderer, std::size_t blend);

/// @brief What the blend @p blend follows, and its motions, each a click away from its settings.
void drawBlendInspector(const GraphEditor& editor, std::size_t blend);

/// @brief The settings of the motion @p motion of the blend @p blend: its clip, its file, its place on the axes.
void drawMotionInspector(const GraphEditor& editor, std::size_t blend, std::size_t motion);

}  // namespace aylo::editor::panels
