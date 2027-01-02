/*
** EPITECH PROJECT, 2027
** aylo
** File description:
** BlendTreeView
*/

#include "BlendTreeView.hpp"

#include <imgui.h>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <format>
#include <functional>
#include <glm/ext/vector_float2.hpp>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "ClipFields.hpp"
#include "GraphEditor.hpp"
#include "PartView.hpp"
#include "editor/EditorState.hpp"
#include "editor/anim/AnimGraphEdit.hpp"
#include "editor/anim/AnimationPreview.hpp"
#include "editor/anim/BlendTree.hpp"
#include "editor/anim/PartPreview.hpp"
#include "editor/graph/NodeGraph.hpp"
#include "editor/gui/NodeGraphWidget.hpp"
#include "editor/gui/Text.hpp"
#include "editor/gui/Theme.hpp"
#include "plugins/animation/AnimGraph.hpp"

namespace aylo::editor::panels {
namespace {
namespace animation = plugins::animation;
using animation::AnimGraph;
using animation::ParameterType;

constexpr float kDragSpeed = 0.01F;  ///< How much a place changes per pixel of a drag.
constexpr float kTreeShare = 0.5F;   ///< The share of the height the graph of a blend takes, over its preview.

/// @brief A combo of the number parameters of the graph, for a blend's axis; @p none adds "none" first.
/// @return The parameter chosen, when the user chose one: none for "none".
std::optional<std::optional<std::size_t>> axisCombo(const AnimGraph& graph, const char* label,
                                                    std::optional<std::size_t> axis, bool none) {
    std::optional<std::optional<std::size_t>> chosen;
    const std::string shown = axis ? graph.parameters.at(*axis).name : std::string{"none"};
    if (!ImGui::BeginCombo(label, shown.c_str())) {
        return chosen;
    }
    if (none && ImGui::Selectable("none", !axis)) {
        chosen = std::optional<std::size_t>{};
    }
    for (std::size_t index = 0; index < graph.parameters.size(); ++index) {
        const animation::GraphParameter& parameter = graph.parameters.at(index);
        if ((parameter.type == ParameterType::kFloat || parameter.type == ParameterType::kInt) &&
            ImGui::Selectable(parameter.name.c_str(), axis == std::optional{index})) {
            chosen = std::optional{index};
        }
    }
    ImGui::EndCombo();
    return chosen;
}

/// @brief Adds a motion to the blend @p blend, and selects it.
void addOne(const GraphEditor& editor, std::size_t blend) {
    std::size_t added = 0;
    if (editGraph(editor, "Add a motion", [&](AnimGraph& graph) {
            added = anim::addMotion(graph, blend);
            return true;
        })) {
        editor.state->blendGraph.select(static_cast<std::uint32_t>(added));
        editor.state->blendFrame = true;
    }
}

/// @brief Adds the clips of the file @p file to the blend @p blend, a motion each.
void addFile(const GraphEditor& editor, std::size_t blend, const std::string& file) {
    EditorState& state = *editor.state;
    const anim::FileClips clips = anim::clipsOf(*state.world, file);
    if (clips.names.empty()) {
        state.refuse(clips.error.empty() ? std::format("{} has no animation", file) : clips.error);
        return;
    }
    if (editGraph(editor, "Add the clips of a file",
                  [&](AnimGraph& graph) { return anim::addClipMotions(graph, blend, file, clips.names) > 0; })) {
        state.blendFrame = true;
    }
}

/// @brief Removes the motions @p nodes of the blend @p blend; the last one stays.
void removeNodes(const GraphEditor& editor, std::size_t blend, std::vector<std::uint32_t> nodes) {
    std::ranges::sort(nodes, std::greater{});  // the last first: the others keep their index
    const bool removed = editGraph(editor, "Remove a motion", [&](AnimGraph& graph) {
        bool any = false;
        for (const std::uint32_t node : nodes) {
            if (const auto motion = anim::motionOfNode(graph.states.at(blend), node)) {
                any = anim::removeMotion(graph, blend, *motion) || any;
            }
        }
        return any;
    });
    if (removed) {
        editor.state->blendGraph.select(std::nullopt);
    } else {
        editor.state->status = "A blend keeps one motion at least";
    }
}

/// @brief The way back: the layer's name, which leaves the blend, then the blend's.
void drawWayBack(const GraphEditor& editor, std::size_t blend) {
    EditorState& state = *editor.state;
    const animation::GraphState& shown = editor.current->states.at(blend);
    if (ImGui::Button(std::format("< {}", editor.current->layers.at(shown.layer).name).c_str())) {
        state.animatorBlend.reset();
    }
    if (ImGui::IsItemHovered()) {
        gui::tooltip("Back to the states of the layer");
    }
    ImGui::SameLine();
    ImGui::AlignTextToFramePadding();
    ImGui::TextUnformatted(std::format("/ {} (blend)", shown.name).c_str());
    ImGui::SameLine();
    if (ImGui::Button("+ Motion")) {
        addOne(editor, blend);
    }
}

/// @brief The menus of a right click in the blend: on a motion, on nothing.
void drawMenus(const GraphEditor& editor, std::size_t blend) {
    EditorState& state = *editor.state;
    if (ImGui::BeginPopup("##motionMenu")) {
        if (ImGui::MenuItem("Remove")) {
            removeNodes(editor, blend, state.blendGraph.selection());
        }
        ImGui::EndPopup();
    }
    if (ImGui::BeginPopup("##blendMenu")) {
        if (ImGui::MenuItem("Add a motion")) {
            addOne(editor, blend);
        }
        if (ImGui::MenuItem("Frame all")) {
            state.blendFrame = true;
        }
        if (ImGui::MenuItem("Back to the layer")) {
            state.animatorBlend.reset();
        }
        ImGui::EndPopup();
    }
}

/// @return How each node of @p nodes, the blend @p blend, looks: a motion with the weight the preview gives it.
std::vector<gui::NodeLook> looksOf(const GraphEditor& editor, std::size_t blend,
                                   const std::vector<graph::GraphNode>& nodes) {
    const EditorState& state = *editor.state;
    const bool plays =
        state.partPreview && state.partPreview->of == editor.current && state.partPreview->state == blend;
    const std::vector<float> weights = plays ? anim::weightsOf(*state.world, *state.partPreview) : std::vector<float>{};
    std::vector<gui::NodeLook> looks;
    looks.reserve(nodes.size());
    for (const graph::GraphNode& node : nodes) {
        const auto motion = anim::motionOfNode(editor.current->states.at(blend), node.id);
        if (!motion) {
            looks.push_back({.tone = node.id == anim::kBlendStart ? gui::Tone::kSuccess : gui::Tone::kDanger});
        } else if (*motion < weights.size()) {
            const float weight = weights.at(*motion);
            looks.push_back({.highlighted = weight > 0.0F, .progress = weight > 0.0F ? weight : -1.0F});
        } else {
            looks.push_back({});
        }
    }
    return looks;
}

/// @brief The graph of the blend @p blend, and what its gestures ask.
void drawMotionGraph(const GraphEditor& editor, std::size_t blend) {
    EditorState& state = *editor.state;
    anim::BlendNodes shown = anim::blendNodesOf(*editor.current, blend);
    const std::vector<gui::NodeLook> looks = looksOf(editor, blend, shown.nodes);
    if (std::exchange(state.blendFrame, false)) {
        const ImVec2 room = ImGui::GetContentRegionAvail();
        state.blendGraph.frame(shown.nodes, glm::vec2{room.x, room.y});
    }
    const graph::GraphEvents events =
        gui::drawNodeGraph("##blendGraph", state.blendGraph, shown.nodes, shown.links, looks);
    if (const auto file = droppedModel()) {
        addFile(editor, blend, *file);
    }
    if (!events.deletedNodes.empty()) {
        removeNodes(editor, blend, events.deletedNodes);
    }
    if (events.contextNode && anim::motionOfNode(editor.current->states.at(blend), *events.contextNode)) {
        ImGui::OpenPopup("##motionMenu");
    } else if (events.contextNode || events.contextLink || events.contextCanvas) {
        ImGui::OpenPopup("##blendMenu");
    }
    drawMenus(editor, blend);
}
}  // namespace

void enterBlend(EditorState& state, const AnimGraph& graph, std::size_t blend, std::optional<std::size_t> motion) {
    const std::uint32_t node = anim::nodeIdOf(graph.states.at(blend));
    if (state.animatorBlend != node) {
        state.blendFrame = true;
        state.blendGraph = graph::NodeGraph{};
    }
    state.animatorBlend = node;
    state.animatorGraph.select(node);  // what is selected when the blend is left
    state.blendGraph.select(motion ? std::optional{static_cast<std::uint32_t>(*motion)} : std::nullopt);
}

std::optional<std::size_t> enteredBlend(const GraphEditor& editor) {
    const std::optional<std::uint32_t> node = editor.state->animatorBlend;
    const std::optional<std::size_t> blend = node ? anim::stateOfNode(*editor.current, *node) : std::nullopt;
    if (!blend || !editor.current->states.at(*blend).isBlend() ||
        editor.current->states.at(*blend).layer != editor.state->animatorLayer) {
        return std::nullopt;
    }
    return blend;
}

std::optional<std::size_t> selectedMotion(const GraphEditor& editor, std::size_t blend) {
    const std::optional<std::uint32_t> node = editor.state->blendGraph.focusedNode();
    return node ? anim::motionOfNode(editor.current->states.at(blend), *node) : std::nullopt;
}

void drawBlendTree(const GraphEditor& editor, contract::renderer::IRenderer& renderer, std::size_t blend) {
    drawWayBack(editor, blend);
    const float height = ImGui::GetContentRegionAvail().y;
    if (ImGui::BeginChild("##motions", ImVec2{0.0F, height * kTreeShare}, ImGuiChildFlags_ResizeY)) {
        drawMotionGraph(editor, blend);
    }
    ImGui::EndChild();
    if (ImGui::BeginChild("##blendPreview", ImVec2{0.0F, 0.0F})) {
        drawBlendPreview(editor, renderer, blend);
    }
    ImGui::EndChild();
}

void drawBlendInspector(const GraphEditor& editor, std::size_t blend) {
    const animation::GraphState& read = editor.current->states.at(blend);
    ImGui::SeparatorText("Blend");
    if (const auto x = axisCombo(*editor.current, "x", read.x, false); x && *x) {
        editGraph(editor, "Change a blend's axis", [&](AnimGraph& graph) {
            graph.states.at(blend).x = *x;
            return true;
        });
    }
    if (const auto y = axisCombo(*editor.current, "y", read.y, true)) {
        editGraph(editor, "Change a blend's axis", [&](AnimGraph& graph) {
            anim::setSecondAxis(graph, blend, *y);
            return true;
        });
    }
    ImGui::SeparatorText("Motions");
    const anim::BlendNodes shown = anim::blendNodesOf(*editor.current, blend);
    for (const graph::GraphNode& node : shown.nodes) {
        const auto motion = anim::motionOfNode(read, node.id);
        ImGui::PushID(static_cast<int>(node.id));
        if (motion && ImGui::Selectable(node.label.c_str())) {
            enterBlend(*editor.state, *editor.current, blend, motion);
        }
        ImGui::PopID();
    }
    if (!enteredBlend(editor) && ImGui::Button("Open blend tree")) {
        enterBlend(*editor.state, *editor.current, blend);
    }
}

void drawMotionInspector(const GraphEditor& editor, std::size_t blend, std::size_t motion) {
    const animation::GraphState& read = editor.current->states.at(blend);
    const animation::GraphMotion& shown = read.motions.at(motion);
    ImGui::SeparatorText("Motion");
    ImGui::PushID(static_cast<int>(motion));
    drawClipFields(editor, shown, [blend, motion](AnimGraph& graph) -> animation::GraphMotion& {
        return graph.states.at(blend).motions.at(motion);
    });
    glm::vec2 at{shown.x, shown.y};
    bool moved = false;
    if (read.x) {
        const std::string& first = editor.current->parameters.at(*read.x).name;
        moved = ImGui::DragFloat(std::format("at {}###x", first).c_str(), &at.x, kDragSpeed);
    }
    if (read.y) {
        const std::string& second = editor.current->parameters.at(*read.y).name;
        moved = ImGui::DragFloat(std::format("at {}###y", second).c_str(), &at.y, kDragSpeed) || moved;
    }
    if (moved) {
        editGraph(editor, "Move a motion", [&](AnimGraph& graph) {
            animation::GraphMotion& edited = graph.states.at(blend).motions.at(motion);
            edited.x = at.x;
            edited.y = at.y;
            return true;
        });
    }
    gui::textDisabled("Where the clip plays alone: in between, the blend mixes its neighbors.");
    if (ImGui::Button("Remove motion")) {
        removeNodes(editor, blend, {static_cast<std::uint32_t>(motion)});
    }
    ImGui::PopID();
}

}  // namespace aylo::editor::panels
