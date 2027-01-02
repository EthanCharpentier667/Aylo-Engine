/*
** EPITECH PROJECT, 2027
** aylo
** File description:
** PartView
*/

#include "PartView.hpp"

#include <imgui.h>

#include <algorithm>
#include <cstddef>
#include <glm/ext/vector_float2.hpp>
#include <optional>
#include <string>
#include <utility>

#include "ClipFields.hpp"
#include "FieldEditor.hpp"
#include "GraphEditor.hpp"
#include "ModelPicture.hpp"
#include "Panels.hpp"
#include "ScenePreviews.hpp"
#include "aylo/contract/renderer/IRenderer.hpp"
#include "aylo/ecs/world/World.hpp"
#include "editor/EditorState.hpp"
#include "editor/anim/AnimationPreview.hpp"
#include "editor/anim/PartPreview.hpp"
#include "editor/gui/Text.hpp"
#include "plugins/animation/AnimGraph.hpp"

namespace aylo::editor::panels {
namespace {
namespace animation = plugins::animation;

/// @brief Ends the part played, if any.
void endPart(EditorState& state) {
    if (state.partPreview) {
        anim::endPreview(*state.world, state.partPreview->model);
        state.partPreview.reset();
    }
}

/// @return The model that plays a part this frame: the character the Animation panel previews, which is the one
/// selected, once more; null, said in the panel, when there is none.
anim::PartPreview* partOf(EditorState& state) {
    if (state.play.isPlaying()) {
        gui::textDisabled("Stop the game to preview it.");
        return nullptr;
    }
    followInPreview(state);  // the Animation panel may be closed, or behind another
    const anim::AnimationPreview* shown = previewOf(state);
    if (shown == nullptr) {
        gui::textDisabled("Select a character, or drop its model here, to preview it.");
        return nullptr;
    }
    if (state.partPreview &&
        (state.partPreview->model.source != shown->source || !anim::isAlive(*state.world, state.partPreview->model))) {
        endPart(state);
    }
    if (!state.partPreview) {
        std::string error;
        state.partPreview = anim::previewPart(*state.world, shown->source, error);
        if (!state.partPreview) {
            gui::textDisabled(error);
            return nullptr;
        }
    }
    state.partUsed = true;
    return &*state.partPreview;
}

/// @brief The picture of the part played, over the rest of the window. A model dropped on it plays it instead.
void drawPartPicture(EditorState& state, contract::renderer::IRenderer& renderer, const anim::PartPreview* part) {
    ImGui::BeginChild("##partPicture", ImVec2{0.0F, 0.0F}, ImGuiChildFlags_None,
                      ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
    if (part == nullptr) {
        const ImVec2 room = ImGui::GetContentRegionAvail();
        ImGui::Dummy(ImVec2{std::max(room.x, 1.0F), std::max(room.y, 1.0F)});
    } else {
        static_cast<void>(drawModelPicture(state, renderer,
                                           ModelView{.slot = PreviewSlot::kPart,
                                                     .camera = &state.partCamera,
                                                     .origin = anim::kPartOrigin,
                                                     .shown = &part->model},
                                           ImGui::GetContentRegionAvail()));
    }
    const std::optional<std::string> dropped = state.play.isPlaying() ? std::nullopt : droppedAsset();
    ImGui::EndChild();
    if (dropped) {
        openPreview(state, *dropped);
    }
}

/// @brief The slider of the parameter @p parameter of the part played, over @p range.
void drawAxis(const EditorState& state, const anim::PartPreview& part, const animation::GraphParameter& parameter,
              anim::AxisRange range) {
    float value = anim::graphParameter(*state.world, part.model, parameter);
    bool moved = false;
    if (parameter.type == animation::ParameterType::kInt) {
        int whole = static_cast<int>(value);
        moved =
            ImGui::SliderInt(parameter.name.c_str(), &whole, static_cast<int>(range.min), static_cast<int>(range.max));
        value = static_cast<float>(whole);
    } else {
        moved = ImGui::SliderFloat(parameter.name.c_str(), &value, range.min, range.max, "%.2f");
    }
    if (moved) {
        anim::setGraphParameter(*state.world, part.model, parameter, value);
    }
}

/// @brief The sliders of the parameters the blend @p blend follows.
void drawAxes(const GraphEditor& editor, const anim::PartPreview& part, const animation::GraphState& blend) {
    const float width = std::max(80.0F, (ImGui::GetContentRegionAvail().x * (blend.y ? 0.5F : 1.0F)) - 90.0F);
    ImGui::SetNextItemWidth(width);
    drawAxis(*editor.state, part, editor.current->parameters.at(*blend.x), anim::rangeOf(blend, false));
    if (blend.y && blend.y != blend.x) {
        ImGui::SameLine();
        ImGui::SetNextItemWidth(width);
        drawAxis(*editor.state, part, editor.current->parameters.at(*blend.y), anim::rangeOf(blend, true));
    }
}
}  // namespace

void drawBlendPreview(const GraphEditor& editor, contract::renderer::IRenderer& renderer, std::size_t blend) {
    EditorState& state = *editor.state;
    anim::PartPreview* part = partOf(state);
    if (part != nullptr) {
        anim::playState(*state.world, *part, editor.current, blend);
        if (ImGui::Button(part->playing ? "Pause" : "Play")) {
            part->playing = !part->playing;
        }
        anim::updatePart(*state.world, *part);
        ImGui::SameLine();
        drawAxes(editor, *part, editor.current->states.at(blend));
    }
    drawPartPicture(state, renderer, part);
}

void endUnusedPart(EditorState& state) {
    if (!std::exchange(state.partUsed, false)) {
        endPart(state);
    }
}

}  // namespace aylo::editor::panels
