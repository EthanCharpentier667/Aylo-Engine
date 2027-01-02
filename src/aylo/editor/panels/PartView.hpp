/*
** EPITECH PROJECT, 2027
** aylo
** File description:
** PartView
*/

#pragma once

#include <cstddef>

#include "GraphEditor.hpp"

namespace aylo::contract::renderer {
class IRenderer;
}  // namespace aylo::contract::renderer

/// @brief What the Animator panel plays alone: the blend entered. Private to the panels.
namespace aylo::editor::panels {

/// @brief Plays the blend @p blend alone on the character previewed, over the rest of the window: a slider per
/// parameter it follows, and its picture.
void drawBlendPreview(const GraphEditor& editor, contract::renderer::IRenderer& renderer, std::size_t blend);

/// @brief Ends what no panel played alone this frame: call it once they are drawn.
void endUnusedPart(EditorState& state);

}  // namespace aylo::editor::panels
