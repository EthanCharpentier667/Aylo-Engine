/*
** EPITECH PROJECT, 2026
** aylo
** File description:
** GraphEditor
*/

#pragma once

#include <memory>
#include <optional>
#include <string>
#include <string_view>

#include "core/asset/AssetId.hpp"
#include "editor/EditorState.hpp"
#include "editor/anim/AnimationPreview.hpp"
#include "plugins/animation/AnimGraph.hpp"
#include "plugins/animation/AnimGraphAssets.hpp"

/// @brief What the panels that change an animation graph share: the Animator panel and the events timeline of the
/// Animation panel. Private to the panels.
namespace aylo::editor::panels {

/// @brief What a panel needs to change the graph the Animator panel edits.
struct GraphEditor {
    EditorState* state;
    plugins::animation::AnimGraphAssets* graphs;
    core::asset::AssetId id;
    std::shared_ptr<const plugins::animation::AnimGraph>
        current;  ///< Kept alive for the frame, whatever an edit replaces.
};

/// @brief Keeps the node selected in the Animator panel, and the blend it is in, on their state, once its graph goes
/// from @p before to @p after: a state renamed has another node.
void keepNodeSelected(EditorState& state, const plugins::animation::AnimGraph& before,
                      const plugins::animation::AnimGraph& after);

/// @brief Checks @p edited and, if the game can read it, puts it in place of the graph of @p editor as a step named
/// @p label: not saved, undone with Ctrl+Z.
/// @return Whether it was applied; else EditorState::animatorMessage says why.
bool applyGraph(const GraphEditor& editor, const plugins::animation::AnimGraph& edited, std::string_view label);

/// @brief Copies the graph of @p editor, lets @p change edit the copy, and applies it if @p change says it changed it.
template <typename Change>
bool editGraph(const GraphEditor& editor, std::string_view label, const Change& change) {
    plugins::animation::AnimGraph edited = *editor.current;
    return change(edited) && applyGraph(editor, edited, label);
}

/// @brief Writes the graph of @p editor to its file @p path, in the assets, and marks it saved.
void saveGraph(const GraphEditor& editor, const std::string& path);

/// @brief A text field showing @p text, which the user types into until Enter or a click elsewhere; Escape gives it
/// up.
/// @return What was typed, once it is; none otherwise.
std::optional<std::string> graphTextField(EditorState& state, const char* label, std::string_view text);

/// @return The editor of the graph the Animator panel edits, read; none: it edits none, or its file is broken.
[[nodiscard]] std::optional<GraphEditor> graphEditorOf(EditorState& state);

/// @brief The events timeline of the clip the Animation panel plays: the markers and intervals of its `[clip]`
/// section in the graph the Animator panel edits, placed, moved, renamed and given their side; a click on it scrubs.
void drawEventsTimeline(EditorState& state, anim::AnimationPreview& preview);

}  // namespace aylo::editor::panels
