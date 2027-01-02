/*
** EPITECH PROJECT, 2027
** aylo
** File description:
** PartView
*/

#include "PartView.hpp"

#include <imgui.h>

#include <algorithm>
#include <cfloat>
#include <cstddef>
#include <format>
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
#include "editor/EditorState.hpp"
#include "editor/anim/AnimationPreview.hpp"
#include "editor/anim/PartPreview.hpp"
#include "editor/gui/Text.hpp"
#include "editor/gui/Theme.hpp"
#include "plugins/animation/AnimGraph.hpp"

namespace aylo::editor::panels {
namespace {
namespace animation = plugins::animation;

constexpr float kBarHeight = 4.0F;      ///< The height of the bar under the slider of a transition, in window units.
constexpr float kPictureShape = 0.75F;  ///< The height of the picture of a transition, for a width of 1.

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

/// @brief The picture of the part played, @p height window units high (0: the rest of the window). A model dropped on
/// it plays it instead.
void drawPartPicture(EditorState& state, contract::renderer::IRenderer& renderer, const anim::PartPreview* part,
                     float height) {
    ImGui::BeginChild("##partPicture", ImVec2{0.0F, height}, ImGuiChildFlags_None,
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
    if (blend.x) {
        ImGui::SetNextItemWidth(width);
        drawAxis(*editor.state, part, editor.current->parameters.at(*blend.x), anim::rangeOf(blend, false));
    }
    if (blend.y && blend.y != blend.x) {
        ImGui::SameLine();
        ImGui::SetNextItemWidth(width);
        drawAxis(*editor.state, part, editor.current->parameters.at(*blend.y), anim::rangeOf(blend, true));
    }
}

/// @brief Play or pause.
void drawPlayButton(anim::PartPreview& part) {
    if (ImGui::Button(part.playing ? "Pause" : "Play")) {
        part.playing = !part.playing;
    }
}

/// @brief The slider through the picture of the transition @p part plays, over a bar of its three moments.
void drawTransitionTime(const EditorState& state, anim::PartPreview& part) {
    const anim::TransitionTimes times = anim::timesOf(*state.world, part);
    ImGui::SetNextItemWidth(-FLT_MIN);
    if (ImGui::SliderFloat("##transitionTime", &part.time, 0.0F, times.length, "%.2f s")) {
        part.playing = false;  // held where the slider is
    }
    const ImVec2 corner = ImGui::GetItemRectMin();
    const ImVec2 end = ImGui::GetItemRectMax();
    const auto at = [&](float seconds) { return corner.x + ((end.x - corner.x) * seconds / times.length); };
    ImDrawList& list = *ImGui::GetWindowDrawList();
    const auto bar = [&](float from, float to, gui::Tone tone) {
        list.AddRectFilled(ImVec2{at(from), end.y - kBarHeight}, ImVec2{at(to), end.y},
                           ImGui::GetColorU32(gui::toneColor(tone)));
    };
    bar(0.0F, times.leaves, gui::Tone::kInfo);
    bar(times.leaves, times.leaves + times.fade, gui::Tone::kWarning);
    bar(times.leaves + times.fade, times.length, gui::Tone::kSuccess);
}
}  // namespace

void drawBlendPreview(const GraphEditor& editor, contract::renderer::IRenderer& renderer, std::size_t blend) {
    EditorState& state = *editor.state;
    anim::PartPreview* part = partOf(state);
    if (part != nullptr) {
        anim::playState(*state.world, *part, editor.current, blend);
        drawPlayButton(*part);
        anim::updatePart(*state.world, *part, ImGui::GetIO().DeltaTime);
        ImGui::SameLine();
        drawAxes(editor, *part, editor.current->states.at(blend));
    }
    drawPartPicture(state, renderer, part, 0.0F);
}

void drawTransitionPreview(const GraphEditor& editor, contract::renderer::IRenderer& renderer, std::size_t transition) {
    EditorState& state = *editor.state;
    const animation::AnimGraph& graph = *editor.current;
    anim::PartPreview* part = partOf(state);
    if (part != nullptr) {
        anim::playTransition(*state.world, *part, editor.current, transition);
        drawPlayButton(*part);
        ImGui::SameLine();
        drawTransitionTime(state, *part);
        const std::size_t entered = graph.transitions.at(transition).to;
        if (!graph.transitions.at(transition).from) {
            gui::textDisabled(
                std::format("From {}, one of the states it may leave.", graph.states.at(part->state).name));
        }
        for (const std::size_t shown : {part->state, entered}) {
            if (graph.states.at(shown).isBlend() && (shown == part->state || entered != part->state)) {
                ImGui::PushID(static_cast<int>(shown));
                drawAxes(editor, *part, graph.states.at(shown));
                ImGui::PopID();
            }
        }
        anim::updatePart(*state.world, *part, ImGui::GetIO().DeltaTime);
    }
    drawPartPicture(state, renderer, part, ImGui::GetContentRegionAvail().x * kPictureShape);
}

void endUnusedPart(EditorState& state) {
    if (!std::exchange(state.partUsed, false)) {
        endPart(state);
    }
}

}  // namespace aylo::editor::panels
