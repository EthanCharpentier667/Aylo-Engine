/*
** EPITECH PROJECT, 2027
** aylo
** File description:
** ClipFields
*/

#include "ClipFields.hpp"

#include <imgui.h>

#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "AssetChoices.hpp"
#include "AssetKind.hpp"
#include "FieldEditor.hpp"
#include "GraphEditor.hpp"
#include "editor/EditorState.hpp"
#include "editor/anim/AnimationPreview.hpp"

namespace aylo::editor::panels {

const anim::AnimationPreview* previewOf(const EditorState& state) {
    return state.animationPreview && anim::isAlive(*state.world, *state.animationPreview) ? &*state.animationPreview
                                                                                          : nullptr;
}

std::optional<std::string> droppedModel() {
    const std::optional<std::string> held = draggedAsset();
    return held && kindOf(*held, false) == AssetKind::kModel ? droppedAsset() : std::nullopt;
}

std::vector<std::string> clipChoices(EditorState& state, const std::string& file) {
    if (!file.empty()) {
        return anim::clipsOf(*state.world, file).names;
    }
    const anim::AnimationPreview* preview = previewOf(state);
    return preview != nullptr ? preview->clips : std::vector<std::string>{};
}

std::optional<std::string> clipField(EditorState& state, const std::string& clip, const std::string& file) {
    const std::vector<std::string> clips = clipChoices(state, file);
    if (clips.empty()) {
        return graphTextField(state, "clip", clip);
    }
    std::optional<std::string> chosen;
    if (ImGui::BeginCombo("clip", clip.empty() ? "(rest pose)" : clip.c_str())) {
        for (const std::string& name : clips) {
            if (ImGui::Selectable(name.c_str(), name == clip)) {
                chosen = name;
            }
        }
        ImGui::EndCombo();
    }
    return chosen;
}

std::optional<std::string> clipFileField(const EditorState& state, const std::string& file) {
    std::optional<std::string> chosen;
    if (ImGui::BeginCombo("file", file.empty() ? "(the model's own)" : file.c_str())) {
        if (ImGui::Selectable("(the model's own)", file.empty())) {
            chosen.emplace();
        }
        for (const std::string& choice : findAssetChoices(state.assets, "animations")) {
            if (ImGui::Selectable(choice.c_str(), choice == file)) {
                chosen = choice;
            }
        }
        ImGui::EndCombo();
    }
    if (std::optional<std::string> dropped = droppedModel()) {
        chosen = std::move(dropped);
    }
    return chosen;
}

}  // namespace aylo::editor::panels
