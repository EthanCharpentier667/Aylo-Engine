/*
** EPITECH PROJECT, 2027
** aylo
** File description:
** ClipFields
*/

#pragma once

#include <optional>
#include <string>
#include <vector>

#include "GraphEditor.hpp"
#include "editor/EditorState.hpp"
#include "editor/anim/AnimGraphEdit.hpp"
#include "editor/anim/AnimationPreview.hpp"
#include "plugins/animation/AnimGraph.hpp"

/// @brief The fields that choose a clip and its file, which a state and a motion of a blend share. Private to the
/// panels.
namespace aylo::editor::panels {

/// @return The preview the Animation panel shows, while its model is there; null otherwise.
[[nodiscard]] const anim::AnimationPreview* previewOf(const EditorState& state);

/// @return The model file dropped from the Assets panel on the last item, when one is: its path in the assets.
[[nodiscard]] std::optional<std::string> droppedModel();

/// @return The clips to choose from for a state or a motion of the file @p file: the file's, or for one that names
/// none, the preview's; empty when they are not known.
[[nodiscard]] std::vector<std::string> clipChoices(EditorState& state, const std::string& file);

/// @brief The clip field of a state or a motion: a combo of the clips of its file, or a text field when they are not
/// known.
[[nodiscard]] std::optional<std::string> clipField(EditorState& state, const std::string& clip,
                                                   const std::string& file);

/// @brief The file of the clip of a state or a motion: picked in the list of the models, or dropped from the Assets.
/// @return The one the user chose, empty for the model's own file.
[[nodiscard]] std::optional<std::string> clipFileField(const EditorState& state, const std::string& file);

/// @brief The clip and the file of @p shown, a state or a motion, which @p pick finds again in the graph to edit.
template <typename Played, typename Pick>
void drawClipFields(const GraphEditor& editor, const Played& shown, const Pick& pick) {
    EditorState& state = *editor.state;
    if (const auto clip = clipField(state, shown.clip, shown.animationsPath)) {
        editGraph(editor, "Change a clip", [&](plugins::animation::AnimGraph& graph) {
            pick(graph).clip = *clip;
            return true;
        });
    }
    if (const auto file = clipFileField(state, shown.animationsPath)) {
        const std::vector<std::string> clips = clipChoices(state, *file);
        editGraph(editor, "Change a clip's file", [&](plugins::animation::AnimGraph& graph) {
            Played& played = pick(graph);
            played.animationsPath = *file;
            played.clip = anim::clipAmong(clips, played.clip);
            return true;
        });
    }
}

}  // namespace aylo::editor::panels
