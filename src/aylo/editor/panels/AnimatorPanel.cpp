/*
** EPITECH PROJECT, 2026
** aylo
** File description:
** AnimatorPanel
*/

#include <imgui.h>
#include <imgui_internal.h>

#include <algorithm>
#include <array>
#include <cfloat>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <exception>
#include <filesystem>
#include <format>
#include <fstream>
#include <functional>
#include <glm/common.hpp>
#include <glm/ext/vector_float2.hpp>
#include <ios>
#include <iterator>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>
#include <vector>

#include "AssetChoices.hpp"
#include "AssetKind.hpp"
#include "BoneField.hpp"
#include "FieldEditor.hpp"
#include "GraphEditor.hpp"
#include "MissingPlugins.hpp"
#include "Panels.hpp"
#include "aylo/ecs/resource/Resources.hpp"
#include "aylo/ecs/world/World.hpp"
#include "core/asset/AssetId.hpp"
#include "editor/EditorState.hpp"
#include "editor/anim/AnimGraphEdit.hpp"
#include "editor/anim/AnimationDebug.hpp"
#include "editor/anim/AnimationPreview.hpp"
#include "editor/anim/Bones.hpp"
#include "editor/graph/NodeGraph.hpp"
#include "editor/gui/NodeGraphWidget.hpp"
#include "editor/gui/Text.hpp"
#include "editor/gui/Theme.hpp"
#include "plugins/animation/AnimGraph.hpp"
#include "plugins/animation/AnimGraphAssets.hpp"
#include "plugins/animation/AnimationPlugin.hpp"
#include "plugins/animation/Animator.hpp"
#include "plugins/animation/StateMachine.hpp"

namespace aylo::editor::panels {
namespace {
namespace animation = plugins::animation;
using animation::AnimGraph;
using animation::ParameterType;

constexpr float kDragSpeed = 0.01F;      ///< How much a value changes per pixel of a drag.
constexpr float kListShare = 0.2F;       ///< The share of the panel the parameters take.
constexpr float kInspectorShare = 0.3F;  ///< The share of what is left the inspector takes.
constexpr std::array<const char*, 4> kTypeNames{"float", "int", "bool", "trigger"};
constexpr std::array<ParameterType, 4> kTypes{ParameterType::kFloat, ParameterType::kInt, ParameterType::kBool,
                                              ParameterType::kTrigger};

/// @return The index of @p type in kTypes.
int typeIndex(ParameterType type) { return static_cast<int>(std::ranges::find(kTypes, type) - kTypes.begin()); }

/// @return The preview the Animation panel shows, while its model is there; null otherwise.
const anim::AnimationPreview* previewOf(const EditorState& state) {
    return state.animationPreview && anim::isAlive(*state.world, *state.animationPreview) ? &*state.animationPreview
                                                                                          : nullptr;
}

/// @brief The animator whose run of the graph the panel shows: a game entity's while playing, or the preview's.
struct Live {
    const animation::Animator* animator{nullptr};  ///< Null: none runs the graph shown.
    bool game{false};                              ///< Whether it is the game's: shown, not driven.
};

/// @return The animator running the graph of @p editor that the panel follows: while playing, the selected entity's;
/// else the preview's, when it runs that graph.
Live liveOf(const GraphEditor& editor) {
    const EditorState& state = *editor.state;
    if (state.play.isPlaying()) {
        const animation::Animator* animator =
            anim::graphAnimatorOf(*state.world, anim::animatedOf(*state.world, state.selected));
        return animator != nullptr && animator->graph == editor.id ? Live{.animator = animator, .game = true} : Live{};
    }
    const anim::AnimationPreview* preview = previewOf(state);
    if (preview == nullptr || !anim::runsGraph(*state.world, *preview, editor.id)) {
        return {};
    }
    return Live{.animator = state.world->getComponents().get<animation::Animator>(preview->animated)};
}

/// @brief Writes the graph @p graph to its file in the assets.
/// @return Why it could not, or nothing.
std::optional<std::string> writeGraph(const EditorState& state, const AnimGraph& graph, const std::string& path) {
    if (state.assets.empty()) {
        return "The game has no assets folder";
    }
    const std::filesystem::path relative = std::filesystem::path{path}.lexically_normal();
    if (relative.empty() || relative.is_absolute() || *relative.begin() == "..") {
        return std::format("'{}' is not a path in the assets", path);
    }
    const std::filesystem::path file = state.assets / relative;
    std::error_code error;
    std::filesystem::create_directories(file.parent_path(), error);
    std::ofstream out{file, std::ios::binary | std::ios::trunc};
    out << animation::writeAnimGraph(graph);
    if (!out) {
        return std::format("Cannot write {}", file.generic_string());
    }
    return std::nullopt;
}

/// @brief The New popup: asks for the path of a `.animgraph` file, writes a graph of one state there and opens it.
void drawNewGraphPopup(EditorState& state) {
    if (std::exchange(state.openGraphPopup, false)) {
        ImGui::OpenPopup("Animation graph file");
    }
    if (!ImGui::BeginPopupModal("Animation graph file", nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
        return;
    }
    ImGui::TextUnformatted("New animation graph (in assets/):");
    if (ImGui::IsWindowAppearing()) {
        ImGui::SetKeyboardFocusHere();
    }
    bool confirmed = ImGui::InputText("##path", state.graphPath.data(), state.graphPath.size(),
                                      ImGuiInputTextFlags_EnterReturnsTrue);
    confirmed = ImGui::Button("OK") || confirmed;
    ImGui::SameLine();
    const bool cancelled = ImGui::Button("Cancel");
    if (confirmed && state.graphPath.front() != '\0') {
        std::string path{state.graphPath.data()};
        if (std::filesystem::path{path}.extension() != animation::kAnimGraphExtension) {
            path += animation::kAnimGraphExtension;
        }
        const AnimGraph graph = animation::readAnimGraph(anim::kNewGraph, path);
        if (const auto error = writeGraph(state, graph, path)) {
            state.refuse(*error);
        } else {
            openAnimGraph(state, path);
        }
    }
    if (confirmed || cancelled) {
        ImGui::CloseCurrentPopup();
    }
    ImGui::EndPopup();
}

/// @brief The row above the graph: its file, New, Save and the preview's switch.
void drawHeader(const GraphEditor& editor, const std::string& path) {
    EditorState& state = *editor.state;
    const bool unsaved = std::ranges::find(state.unsavedGraphs, editor.id) != state.unsavedGraphs.end();
    ImGui::TextUnformatted(std::format("{}{}", path, unsaved ? " *" : "").c_str());
    ImGui::SameLine();
    if (ImGui::Button("Save")) {
        saveGraph(editor, path);
    }
    ImGui::SameLine();
    if (ImGui::Checkbox("Auto-save", &state.autoSaveGraphs)) {
        state.graphChangedAt = std::chrono::steady_clock::now();  // what was waiting for Save is saved too
    }
    if (ImGui::IsItemHovered()) {
        gui::tooltip("Writes the graph shortly after each change, and before Play. Off: only Save writes it.");
    }
    ImGui::SameLine();
    if (ImGui::Button("New...")) {
        state.graphPath.fill('\0');
        std::string{"characters/new.animgraph"}.copy(state.graphPath.data(), state.graphPath.size() - 1);
        state.openGraphPopup = true;
    }
    ImGui::SameLine();
    const anim::AnimationPreview* preview = previewOf(state);
    ImGui::BeginDisabled(preview == nullptr);
    bool running = preview != nullptr && anim::runsGraph(*state.world, *preview, editor.id);
    if (ImGui::Checkbox("Preview", &running) && preview != nullptr) {
        if (running) {
            anim::runGraph(*state.world, *preview, editor.id);
        } else {
            anim::stopGraph(*state.world, *preview);
        }
    }
    ImGui::EndDisabled();
    if (preview == nullptr) {
        ImGui::SameLine();
        gui::textDisabled("(drop a model on the Animation panel to preview the graph on it)");
    }
    if (liveOf(editor).game) {
        gui::textTone(
            "Following the selected entity: its states, transitions, parameters and layer weights as the "
            "game runs them.",
            gui::Tone::kOnline);
    }
    if (!state.animatorMessage.empty()) {
        gui::textTone(state.animatorMessage, gui::Tone::kDanger);
    }
}

/// @brief The value @p value of @p parameter in a game's animator, shown and not changed.
void showGameValue(const animation::GraphParameter& parameter, float value) {
    switch (parameter.type) {
        case ParameterType::kTrigger:
            gui::textTone(value != 0.0F ? "set" : "unset", value != 0.0F ? gui::Tone::kWarning : gui::Tone::kMuted);
            break;
        case ParameterType::kBool:
            gui::textTone(value != 0.0F ? "true" : "false", gui::Tone::kOnline);
            break;
        case ParameterType::kInt:
        case ParameterType::kFloat:
            gui::textTone(std::format("{:.3f}", value), gui::Tone::kOnline);
            break;
    }
}

/// @brief The value of @p parameter: its default, or while the preview runs the graph, its value there.
void drawParameterValue(const GraphEditor& editor, std::size_t index, const Live& live) {
    const EditorState& state = *editor.state;
    const animation::GraphParameter& parameter = editor.current->parameters.at(index);
    if (live.game) {
        showGameValue(parameter, animation::parameterValue(*live.animator, parameter));
        return;
    }
    if (live.animator != nullptr) {
        const anim::AnimationPreview& preview = *previewOf(state);
        float value = anim::graphParameter(*state.world, preview, parameter);
        bool changed = false;
        if (parameter.type == ParameterType::kTrigger) {
            changed = ImGui::Button(value != 0.0F ? "set" : "Fire");
            value = 1.0F;
        } else if (parameter.type == ParameterType::kBool) {
            bool on = value != 0.0F;
            changed = ImGui::Checkbox("##value", &on);
            value = on ? 1.0F : 0.0F;
        } else {
            changed = ImGui::DragFloat("##value", &value, parameter.type == ParameterType::kInt ? 1.0F : kDragSpeed);
        }
        if (changed) {
            anim::setGraphParameter(*state.world, preview, parameter, value);
        }
        return;
    }
    if (parameter.type == ParameterType::kTrigger) {
        gui::textDisabled("trigger");
        return;
    }
    float value = parameter.defaultValue;
    bool changed = false;
    if (parameter.type == ParameterType::kBool) {
        bool on = value != 0.0F;
        changed = ImGui::Checkbox("##default", &on);
        value = on ? 1.0F : 0.0F;
    } else if (parameter.type == ParameterType::kInt) {
        int whole = static_cast<int>(value);
        changed = ImGui::DragInt("##default", &whole);
        value = static_cast<float>(whole);
    } else {
        changed = ImGui::DragFloat("##default", &value, kDragSpeed);
    }
    if (changed) {
        editGraph(editor, "Change a parameter's default", [index, value](AnimGraph& graph) {
            graph.parameters.at(index).defaultValue = value;
            return true;
        });
    }
}

/// @brief The parameters of the graph: their names, types and defaults (their values, while previewing).
void drawParameters(const GraphEditor& editor) {
    EditorState& state = *editor.state;
    ImGui::SeparatorText("Parameters");
    if (ImGui::Button("+ Parameter")) {
        ImGui::OpenPopup("##addParameter");
    }
    if (ImGui::BeginPopup("##addParameter")) {
        for (std::size_t type = 0; type < kTypes.size(); ++type) {
            if (ImGui::MenuItem(kTypeNames.at(type))) {
                editGraph(editor, "Add a parameter", [type](AnimGraph& graph) {
                    static_cast<void>(anim::addParameter(graph, kTypes.at(type)));
                    return true;
                });
            }
        }
        ImGui::EndPopup();
    }
    const Live live = liveOf(editor);
    for (std::size_t index = 0; index < editor.current->parameters.size(); ++index) {
        const animation::GraphParameter& parameter = editor.current->parameters.at(index);
        ImGui::PushID(static_cast<int>(index));
        if (const auto name = graphTextField(state, "##name", parameter.name)) {
            editGraph(editor, "Rename a parameter", [index, &name](AnimGraph& graph) {
                graph.parameters.at(index).name = *name;
                return true;
            });
        }
        int type = typeIndex(parameter.type);
        ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x * 0.5F);
        if (ImGui::Combo("##type", &type, kTypeNames.data(), static_cast<int>(kTypeNames.size()))) {
            editGraph(editor, "Change a parameter's type", [index, type](AnimGraph& graph) {
                anim::setParameterType(graph, index, kTypes.at(static_cast<std::size_t>(type)));
                return true;
            });
        }
        ImGui::SameLine();
        ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x - (ImGui::GetFrameHeight() * 1.5F));
        drawParameterValue(editor, index, live);
        ImGui::SameLine();
        if (ImGui::SmallButton("x")) {
            editGraph(editor, "Remove a parameter", [index, &state](AnimGraph& graph) {
                const std::string error = anim::removeParameter(graph, index);
                state.animatorMessage = error;
                return error.empty();
            });
        }
        ImGui::PopID();
    }
}

/// @brief The tabs of the layers, and the one to add a layer.
void drawLayerTabs(const GraphEditor& editor) {
    EditorState& state = *editor.state;
    if (!ImGui::BeginTabBar("##layers")) {
        return;
    }
    state.animatorLayer = std::min(state.animatorLayer, editor.current->layers.size() - 1);
    const Live live = liveOf(editor);
    for (std::size_t index = 0; index < editor.current->layers.size(); ++index) {
        const std::string& name = editor.current->layers.at(index).name;
        const std::string label =
            live.animator != nullptr
                ? std::format("{} ({:.2f})###layer{}", name,
                              animation::layerWeight(*live.animator, *editor.current, index), index)
                : std::format("{}###layer{}", name, index);
        if (ImGui::BeginTabItem(label.c_str())) {
            if (state.animatorLayer != index) {
                state.animatorLayer = index;
                state.animatorGraph.select(std::nullopt);
                state.animatorFrame = true;
            }
            ImGui::EndTabItem();
        }
    }
    if (ImGui::TabItemButton("+", ImGuiTabItemFlags_Trailing | ImGuiTabItemFlags_NoTooltip)) {
        editGraph(editor, "Add a layer", [](AnimGraph& graph) {
            static_cast<void>(anim::addLayer(graph));
            return true;
        });
    }
    ImGui::EndTabBar();
}

/// @brief The nodes and links of one layer, as the node graph widget takes them.
struct LayerView {
    std::vector<graph::GraphNode> nodes;
    std::vector<gui::NodeLook> looks;
    std::vector<graph::GraphLink> links;
    std::vector<gui::LinkLook> linkLooks;
    std::vector<std::size_t> transitions;  ///< The transition of each link, its index in the graph.
};

/// @return The color of the node of @p state: the entry state's, a blend's or a clip's.
gui::Tone toneOf(const animation::GraphState& state, bool entry) {
    if (entry) {
        return gui::Tone::kWarning;
    }
    return state.isBlend() ? gui::Tone::kOnline : gui::Tone::kInfo;
}

/// @return The nodes of the layer @p layer of @p graph, its Any state first, lit as @p cursor says.
LayerView viewOf(const AnimGraph& graph, std::size_t layer, const anim::GraphCursor& cursor) {
    LayerView view;
    const std::vector<std::size_t>& states = graph.layers.at(layer).states;
    view.nodes.push_back(graph::GraphNode{
        .id = anim::kAnyStateNode, .position = anim::anyStatePlaceOf(graph, layer), .label = "Any state"});
    view.looks.push_back(gui::NodeLook{.tone = gui::Tone::kMuted});
    for (const std::size_t state : states) {
        const animation::GraphState& read = graph.states.at(state);
        const bool playing = cursor.state == std::optional{state};
        view.nodes.push_back(
            graph::GraphNode{.id = anim::nodeIdOf(read),
                             .position = anim::placeOf(graph, state),
                             .label = read.isBlend() ? std::format("{} (blend)", read.name) : read.name});
        view.looks.push_back(gui::NodeLook{.tone = toneOf(read, state == states.front()),
                                           .highlighted = playing,
                                           .progress = playing ? cursor.part : -1.0F});
    }
    for (std::size_t index = 0; index < graph.transitions.size(); ++index) {
        const animation::GraphTransition& transition = graph.transitions.at(index);
        if (graph.states.at(transition.to).layer != layer) {
            continue;
        }
        view.links.push_back(graph::GraphLink{
            .from = transition.from ? anim::nodeIdOf(graph.states.at(*transition.from)) : anim::kAnyStateNode,
            .to = anim::nodeIdOf(graph.states.at(transition.to))});
        const bool fading = cursor.fromState && cursor.state == std::optional{transition.to} &&
                            (!transition.from || transition.from == cursor.fromState);
        view.linkLooks.push_back(gui::LinkLook{.tone = gui::Tone::kMuted, .highlighted = fading});
        view.transitions.push_back(index);
    }
    return view;
}

/// @brief Applies the deletions the widget asked for: links first, then states.
void deleteSelected(const GraphEditor& editor, const LayerView& view, const graph::GraphEvents& events) {
    editGraph(editor, "Delete", [&](AnimGraph& graph) {
        std::vector<std::size_t> transitions;
        transitions.reserve(events.deletedLinks.size());
        for (const std::size_t link : events.deletedLinks) {
            transitions.push_back(view.transitions.at(link));
        }
        std::ranges::sort(transitions, std::greater{});
        for (const std::size_t transition : transitions) {
            anim::removeTransition(graph, transition);
        }
        std::vector<std::size_t> states;
        for (const std::uint32_t node : events.deletedNodes) {
            if (const auto state = anim::stateOfNode(graph, node)) {
                states.push_back(*state);
            }
        }
        std::ranges::sort(states, std::greater{});
        bool kept = false;
        for (const std::size_t state : states) {
            kept = !anim::removeState(graph, state) || kept;
        }
        if (kept) {
            editor.state->status = "A layer keeps one state at least";
        }
        return !transitions.empty() || states.size() > (kept ? 1U : 0U);
    });
}

/// @brief Puts the nodes the widget moved at their new places.
void moveStates(const GraphEditor& editor, const LayerView& view, const graph::GraphEvents& events) {
    editGraph(editor, "Move states", [&](AnimGraph& graph) {
        std::vector<anim::NodePlace> places;
        for (const graph::GraphNode& node : view.nodes) {
            if (std::ranges::find(events.moved, node.id) != events.moved.end()) {
                places.push_back(anim::NodePlace{.node = node.id, .place = node.position});
            }
        }
        anim::placeNodes(graph, editor.state->animatorLayer, places);
        return true;
    });
}

/// @brief Adds the transition the widget asked for, between two nodes of the layer.
void connect(const GraphEditor& editor, const graph::GraphLink& link) {
    const std::optional<std::size_t> to = anim::stateOfNode(*editor.current, link.to);
    const std::optional<std::size_t> from = anim::stateOfNode(*editor.current, link.from);
    if (!to || (!from && link.from != anim::kAnyStateNode)) {
        editor.state->animatorMessage = "A transition enters a state, not Any state";
        return;
    }
    editGraph(editor, "Add a transition", [&](AnimGraph& graph) {
        static_cast<void>(anim::addTransition(graph, from, *to));
        return true;
    });
}

/// @brief The menu of a right click on a state.
void drawStateMenu(const GraphEditor& editor) {
    EditorState& state = *editor.state;
    if (ImGui::BeginPopup("##stateMenu")) {
        const std::optional<std::uint32_t> node = state.animatorGraph.focusedNode();
        const std::optional<std::size_t> index = node ? anim::stateOfNode(*editor.current, *node) : std::nullopt;
        if (ImGui::MenuItem("Make transition") && node) {
            state.animatorGraph.beginConnect(*node);
        }
        if (index && ImGui::MenuItem("Set as entry state")) {
            editGraph(editor, "Set the entry state", [&](AnimGraph& graph) {
                anim::setEntryState(graph, *index);
                return true;
            });
        }
        if (index && ImGui::MenuItem("Delete")) {
            editGraph(editor, "Delete a state", [&](AnimGraph& graph) { return anim::removeState(graph, *index); });
        }
        ImGui::EndPopup();
    }
}

/// @brief The menus a right click opens: on a state, on a transition, on nothing.
void drawContextMenus(const GraphEditor& editor, const LayerView& view) {
    EditorState& state = *editor.state;
    drawStateMenu(editor);
    if (ImGui::BeginPopup("##linkMenu")) {
        const std::optional<std::size_t> link = state.animatorGraph.focusedLink();
        if (link && *link < view.transitions.size() && ImGui::MenuItem("Delete")) {
            editGraph(editor, "Delete a transition", [&](AnimGraph& graph) {
                anim::removeTransition(graph, view.transitions.at(*link));
                return true;
            });
        }
        ImGui::EndPopup();
    }
    if (ImGui::BeginPopup("##canvasMenu")) {
        const auto add = [&](bool blend) {
            editGraph(editor, "Add a state", [&](AnimGraph& graph) {
                const std::size_t added = anim::addState(graph, state.animatorLayer, state.animatorMenuAt);
                state.animatorMessage = blend ? anim::makeBlend(graph, added) : std::string{};
                return state.animatorMessage.empty();
            });
        };
        if (ImGui::MenuItem("New state")) {
            add(false);
        }
        if (ImGui::MenuItem("New blend state")) {
            add(true);
        }
        if (ImGui::MenuItem("Frame all")) {
            state.animatorFrame = true;
        }
        ImGui::EndPopup();
    }
}

/// @return The model file dropped from the Assets panel on the last item, when one is: its path in the assets.
std::optional<std::string> droppedModel() {
    const std::optional<std::string> held = draggedAsset();
    return held && kindOf(*held, false) == AssetKind::kModel ? droppedAsset() : std::nullopt;
}

/// @brief Adds the clips of the file @p file to the layer shown, a state each, from @p place.
void addClips(const GraphEditor& editor, const std::string& file, glm::vec2 place) {
    EditorState& state = *editor.state;
    const anim::FileClips clips = anim::clipsOf(*state.world, file);
    if (clips.names.empty()) {
        state.refuse(clips.error.empty() ? std::format("{} has no animation", file) : clips.error);
        return;
    }
    std::size_t added = 0;
    const bool applied = editGraph(editor, "Add the clips of a file", [&](AnimGraph& graph) {
        added = anim::addClipStates(graph, state.animatorLayer, file, clips.names, place);
        return added != 0;
    });
    if (applied) {
        if (state.animationPreview && previewOf(state) != nullptr) {  // so that Preview and the panel play them
            static_cast<void>(anim::addClips(*state.world, *state.animationPreview, file));
        }
        state.animatorFrame = true;
        state.status = std::format("{} {} added from {}", added, added == 1 ? "state" : "states", file);
    } else if (added == 0) {
        state.status = std::format("Every clip of {} has its state already", file);
    }
}

/// @brief Opens a graph of the clips of the file @p file, made next to it; the one that is there, if there is one.
void openGraphOf(EditorState& state, const std::string& file) {
    const anim::FileClips clips = anim::clipsOf(*state.world, file);
    if (clips.names.empty()) {
        state.refuse(clips.error.empty() ? std::format("{} has no animation", file) : clips.error);
        return;
    }
    const std::string path =
        std::filesystem::path{file}.replace_extension(animation::kAnimGraphExtension).generic_string();
    std::error_code error;
    if (std::filesystem::exists(state.assets / path, error)) {
        openAnimGraph(state, path);
        state.status = std::format("{} was there already: drop the file on it to add its clips", path);
        return;
    }
    AnimGraph graph = animation::readAnimGraph(anim::kNewGraph, path);
    static_cast<void>(anim::addClipStates(graph, 0, file, clips.names, glm::vec2{0.0F}));
    if (const auto failed = writeGraph(state, graph, path)) {
        state.refuse(*failed);
        return;
    }
    openAnimGraph(state, path);
}

/// @brief The node graph of the layer shown, and what its gestures ask.
void drawLayerGraph(const GraphEditor& editor) {
    EditorState& state = *editor.state;
    const Live live = liveOf(editor);
    const anim::GraphCursor cursor =
        live.animator != nullptr ? anim::cursorOf(*state.world, *live.animator, *editor.current, state.animatorLayer)
                                 : anim::GraphCursor{};
    LayerView view = viewOf(*editor.current, state.animatorLayer, cursor);
    if (std::exchange(state.animatorFrame, false)) {
        const ImVec2 room = ImGui::GetContentRegionAvail();
        state.animatorGraph.frame(view.nodes, glm::vec2{room.x, room.y});
    }
    const graph::GraphEvents events =
        gui::drawNodeGraph("##animatorGraph", state.animatorGraph, view.nodes, view.links, view.looks, view.linkLooks);
    if (const auto file = droppedModel()) {
        const ImVec2 mouse = ImGui::GetMousePos();
        addClips(editor, *file, state.animatorGraph.view().toGraph(glm::vec2{mouse.x, mouse.y}));
    }
    if (!events.moved.empty()) {
        moveStates(editor, view, events);
    }
    if (events.connected) {
        connect(editor, *events.connected);
    }
    if (!events.deletedNodes.empty() || !events.deletedLinks.empty()) {
        deleteSelected(editor, view, events);
    }
    if (events.contextNode) {
        ImGui::OpenPopup("##stateMenu");
    } else if (events.contextLink) {
        ImGui::OpenPopup("##linkMenu");
    } else if (events.contextCanvas) {
        state.animatorMenuAt = *events.contextCanvas;
        ImGui::OpenPopup("##canvasMenu");
    }
    drawContextMenus(editor, view);
}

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

/// @return The clips to choose from for a state or a motion of the file @p file: the file's, or for one that names
/// none, the preview's; empty when they are not known.
std::vector<std::string> clipChoices(EditorState& state, const std::string& file) {
    if (!file.empty()) {
        return anim::clipsOf(*state.world, file).names;
    }
    const anim::AnimationPreview* preview = previewOf(state);
    return preview != nullptr ? preview->clips : std::vector<std::string>{};
}

/// @brief The clip field of a state or a motion: a combo of the clips of its file, or a text field when they are not
/// known.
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

/// @brief The file of the clip of a state or a motion: picked in the list of the models, or dropped from the Assets.
/// @return The one the user chose, empty for the model's own file.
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

/// @brief The clip and the file of @p shown, a state or a motion, which @p pick finds again in the graph to edit.
template <typename Played, typename Pick>
void drawClipFields(const GraphEditor& editor, const Played& shown, const Pick& pick) {
    EditorState& state = *editor.state;
    if (const auto clip = clipField(state, shown.clip, shown.animationsPath)) {
        editGraph(editor, "Change a clip", [&](AnimGraph& graph) {
            pick(graph).clip = *clip;
            return true;
        });
    }
    if (const auto file = clipFileField(state, shown.animationsPath)) {
        const std::vector<std::string> clips = clipChoices(state, *file);
        editGraph(editor, "Change a clip's file", [&](AnimGraph& graph) {
            Played& played = pick(graph);
            played.animationsPath = *file;
            played.clip = anim::clipAmong(clips, played.clip);
            return true;
        });
    }
}

/// @brief The motions of the blend state @p index: their clips and places on the axes.
void drawMotions(const GraphEditor& editor, std::size_t index) {
    const animation::GraphState& read = editor.current->states.at(index);
    ImGui::SeparatorText("Motions");
    for (std::size_t motion = 0; motion < read.motions.size(); ++motion) {
        const animation::GraphMotion& shown = read.motions.at(motion);
        ImGui::PushID(static_cast<int>(motion));
        drawClipFields(editor, shown, [index, motion](AnimGraph& graph) -> animation::GraphMotion& {
            return graph.states.at(index).motions.at(motion);
        });
        glm::vec2 at{shown.x, shown.y};
        const bool moved =
            read.y ? ImGui::DragFloat2("at", &at.x, kDragSpeed) : ImGui::DragFloat("at", &at.x, kDragSpeed);
        if (moved) {
            editGraph(editor, "Move a motion", [&](AnimGraph& graph) {
                graph.states.at(index).motions.at(motion).x = at.x;
                graph.states.at(index).motions.at(motion).y = at.y;
                return true;
            });
        }
        if (read.motions.size() > 1 && ImGui::SmallButton("Remove motion")) {
            editGraph(editor, "Remove a motion", [&](AnimGraph& graph) {
                auto& motions = graph.states.at(index).motions;
                motions.erase(std::next(motions.begin(), static_cast<std::ptrdiff_t>(motion)));
                return true;
            });
        }
        ImGui::PopID();
    }
    if (ImGui::Button("+ Motion")) {
        editGraph(editor, "Add a motion", [&](AnimGraph& graph) {
            animation::GraphState& blend = graph.states.at(index);
            float right = 0.0F;
            for (const animation::GraphMotion& motion : blend.motions) {
                right = std::max(right, motion.x);
            }
            blend.motions.push_back(animation::GraphMotion{.clip = blend.motions.front().clip,
                                                           .animationsPath = blend.motions.front().animationsPath,
                                                           .x = right + 1.0F});
            return true;
        });
    }
}

/// @brief What a blend state follows and blends.
void drawBlend(const GraphEditor& editor, std::size_t index) {
    const animation::GraphState& read = editor.current->states.at(index);
    if (const auto x = axisCombo(*editor.current, "x", read.x, false); x && *x) {
        editGraph(editor, "Change a blend's axis", [&](AnimGraph& graph) {
            graph.states.at(index).x = *x;
            return true;
        });
    }
    if (const auto y = axisCombo(*editor.current, "y", read.y, true)) {
        editGraph(editor, "Change a blend's axis", [&](AnimGraph& graph) {
            animation::GraphState& blend = graph.states.at(index);
            blend.y = *y;
            for (std::size_t motion = 0; motion < blend.motions.size(); ++motion) {  // apart on the new axis
                blend.motions.at(motion).y = *y ? static_cast<float>(motion % 2) : 0.0F;
            }
            return true;
        });
    }
    drawMotions(editor, index);
}

/// @brief The settings of the state @p index.
void drawStateInspector(const GraphEditor& editor, std::size_t index) {
    EditorState& state = *editor.state;
    const animation::GraphState& read = editor.current->states.at(index);
    ImGui::SeparatorText("State");
    if (const auto name = graphTextField(state, "name", read.name)) {
        editGraph(editor, "Rename a state", [&](AnimGraph& graph) {
            graph.states.at(index).name = *name;
            return true;
        });
    }
    const bool entry = editor.current->layers.at(read.layer).states.front() == index;
    ImGui::BeginDisabled(entry);
    if (ImGui::Button(entry ? "Entry state" : "Set as entry state")) {
        editGraph(editor, "Set the entry state", [&](AnimGraph& graph) {
            anim::setEntryState(graph, index);
            return true;
        });
    }
    ImGui::EndDisabled();
    bool blend = read.isBlend();
    if (ImGui::Checkbox("blend clips", &blend)) {
        editGraph(editor, blend ? "Make a blend state" : "Make a one-clip state", [&](AnimGraph& graph) {
            if (!blend) {
                anim::makeSingle(graph, index);
                return true;
            }
            state.animatorMessage = anim::makeBlend(graph, index);
            return state.animatorMessage.empty();
        });
    }
    if (!read.isBlend()) {
        drawClipFields(editor, read,
                       [index](AnimGraph& graph) -> animation::GraphState& { return graph.states.at(index); });
    }
    float speed = read.speed;
    bool loop = read.loop;
    bool rootMotion = read.rootMotion;
    bool changed = ImGui::DragFloat("speed", &speed, kDragSpeed);
    changed = ImGui::Checkbox("loop", &loop) || changed;
    ImGui::BeginDisabled(read.layer != 0);
    changed = ImGui::Checkbox("root motion", &rootMotion) || changed;
    ImGui::EndDisabled();
    if (changed) {
        editGraph(editor, "Change a state", [&](AnimGraph& graph) {
            animation::GraphState& edited = graph.states.at(index);
            edited.speed = speed;
            edited.loop = loop;
            edited.rootMotion = rootMotion;
            return true;
        });
    }
    if (read.isBlend()) {
        drawBlend(editor, index);
    }
}

/// @brief How @p changed, a condition on @p parameter (not a trigger), compares: the comparison and the value.
/// @return Whether the user changed them.
bool editComparison(const animation::GraphParameter& parameter, animation::GraphCondition& changed) {
    static constexpr std::array<const char*, 6> kComparisons{"above",   "below",  "at least",
                                                             "at most", "equals", "differs"};
    const bool isBool = parameter.type == ParameterType::kBool;
    const std::size_t first = isBool ? 4 : 0;  // a bool is tested with equals or differs only
    const std::span<const char* const> shown = std::span<const char* const>{kComparisons}.subspan(first);
    int choice = static_cast<int>(changed.comparison) - 1 - static_cast<int>(first);  // kSet is not shown
    ImGui::SameLine();
    ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x * 0.45F);
    bool edited = ImGui::Combo("##comparison", &choice, shown.data(), static_cast<int>(shown.size()));
    if (edited) {
        changed.comparison = static_cast<animation::Comparison>(choice + 1 + static_cast<int>(first));
    }
    ImGui::SameLine();
    ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x - (ImGui::GetFrameHeight() * 1.5F));
    if (isBool) {
        bool on = changed.value != 0.0F;
        edited = ImGui::Checkbox("##value", &on) || edited;
        changed.value = on ? 1.0F : 0.0F;
    } else {
        edited = ImGui::DragFloat("##value", &changed.value, kDragSpeed) || edited;
    }
    return edited;
}

/// @brief One condition of the transition @p index: its parameter, how it compares, and its remove button.
void drawCondition(const GraphEditor& editor, std::size_t index, std::size_t condition) {
    const AnimGraph& graph = *editor.current;
    const animation::GraphCondition& read = graph.transitions.at(index).conditions.at(condition);
    const animation::GraphParameter& parameter = graph.parameters.at(read.parameter);
    ImGui::PushID(static_cast<int>(condition));
    ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x * 0.35F);
    if (ImGui::BeginCombo("##parameter", parameter.name.c_str())) {
        for (std::size_t other = 0; other < graph.parameters.size(); ++other) {
            if (ImGui::Selectable(graph.parameters.at(other).name.c_str(), other == read.parameter)) {
                editGraph(editor, "Change a condition", [&](AnimGraph& edited) {
                    anim::setConditionParameter(edited.transitions.at(index).conditions.at(condition), edited, other);
                    return true;
                });
            }
        }
        ImGui::EndCombo();
    }
    animation::GraphCondition changed = read;
    if (parameter.type == ParameterType::kTrigger) {
        ImGui::SameLine();
        gui::textDisabled("is set");
    } else if (editComparison(parameter, changed)) {
        editGraph(editor, "Change a condition", [&](AnimGraph& edited) {
            edited.transitions.at(index).conditions.at(condition) = changed;
            return true;
        });
    }
    ImGui::SameLine();
    if (ImGui::SmallButton("x")) {
        editGraph(editor, "Remove a condition", [&](AnimGraph& edited) {
            anim::removeCondition(edited, index, condition);
            return true;
        });
    }
    ImGui::PopID();
}

/// @brief The settings of the transition @p index: its fade, its exit, its conditions and its priority.
void drawTransitionInspector(const GraphEditor& editor, std::size_t index) {
    const AnimGraph& graph = *editor.current;
    const animation::GraphTransition& read = graph.transitions.at(index);
    ImGui::SeparatorText("Transition");
    ImGui::TextUnformatted(std::format("{} -> {}", read.from ? graph.states.at(*read.from).name : "Any state",
                                       graph.states.at(read.to).name)
                               .c_str());
    float fade = read.fade;
    bool hasExit = read.exit.has_value();
    float exit = read.exit.value_or(1.0F);
    bool changed = ImGui::DragFloat("fade (s)", &fade, kDragSpeed, 0.0F, FLT_MAX);
    changed = ImGui::Checkbox("exit time", &hasExit) || changed;
    if (hasExit) {
        ImGui::SameLine();
        changed = ImGui::SliderFloat("##exit", &exit, 0.0F, 1.0F) || changed;
    }
    if (changed) {
        editGraph(editor, "Change a transition", [&](AnimGraph& edited) {
            animation::GraphTransition& transition = edited.transitions.at(index);
            transition.fade = fade;
            transition.exit = hasExit ? std::optional{exit} : std::nullopt;
            return true;
        });
    }
    ImGui::SeparatorText("Conditions (all hold)");
    for (std::size_t condition = 0; condition < read.conditions.size(); ++condition) {
        drawCondition(editor, index, condition);
    }
    if (ImGui::Button("+ Condition")) {
        editGraph(editor, "Add a condition", [&](AnimGraph& edited) {
            editor.state->animatorMessage = graph.parameters.empty() ? "Add a parameter to test first" : "";
            return anim::addCondition(edited, index);
        });
    }
    ImGui::SeparatorText("Priority");
    gui::textDisabled(std::format("{} of {}: the first that holds passes", index + 1, graph.transitions.size()));
    const auto move = [&](bool earlier) {
        std::size_t moved = index;
        if (editGraph(editor, "Change a transition's priority", [&](AnimGraph& edited) {
                moved = anim::moveTransition(edited, index, earlier);
                return moved != index;
            })) {
            editor.state->animatorGraph.selectLink(moved);
        }
    };
    if (ImGui::Button("Earlier")) {
        move(true);
    }
    ImGui::SameLine();
    if (ImGui::Button("Later")) {
        move(false);
    }
}

/// @return The bones of the model the Animation panel shows, or none: nothing says which rig a graph is for.
std::vector<std::string> previewBones(const EditorState& state) {
    const anim::AnimationPreview* preview = previewOf(state);
    const auto* animator =
        preview != nullptr ? state.world->getComponents().get<animation::Animator>(preview->animated) : nullptr;
    return animator != nullptr ? anim::boneNamesOf(*state.world, animator->skeleton) : std::vector<std::string>{};
}

/// @brief The field of a bone's name to add to a mask.
/// @return The name typed, once the field is left, whichever way: Enter, Escape, or a click elsewhere.
std::optional<std::string> typedMaskBone(EditorState& state) {
    const bool entered = ImGui::InputTextWithHint("##maskBone", "Type a bone's name", state.maskBone.data(),
                                                  state.maskBone.size(), ImGuiInputTextFlags_EnterReturnsTrue);
    if (ImGui::IsItemActive()) {
        state.maskBoneTyped = state.maskBone.data();
        state.graphTyping = true;
    }
    if (!entered && !ImGui::IsItemDeactivated()) {
        return std::nullopt;
    }
    const bool escaped = ImGui::IsKeyPressed(ImGuiKey_Escape, false);
    std::string bone = escaped ? state.maskBoneTyped : std::string{state.maskBone.data()};
    state.maskBone.fill('\0');
    state.maskBoneTyped.clear();
    return bone;
}

/// @brief The bones @p bones of the mask of the layer @p index, each with the buttons that remove it and take the bones
/// under it or not (@p subtree: it does).
void drawMaskBones(const GraphEditor& editor, std::size_t index, bool subtree, std::span<const std::string> known) {
    const animation::GraphLayer& layer = editor.current->layers.at(index);
    const std::vector<std::string>& bones = subtree ? layer.subtrees : layer.bones;
    ImGui::PushID(subtree ? "##subtrees" : "##bones");
    for (std::size_t bone = 0; bone < bones.size(); ++bone) {
        ImGui::PushID(static_cast<int>(bone));
        if (ImGui::SmallButton("x")) {
            editGraph(editor, "Change a mask", [&](AnimGraph& graph) {
                std::vector<std::string>& edited =
                    subtree ? graph.layers.at(index).subtrees : graph.layers.at(index).bones;
                edited.erase(std::next(edited.begin(), static_cast<std::ptrdiff_t>(bone)));
                return true;
            });
        }
        ImGui::SameLine();
        if (ImGui::SmallButton(subtree ? "and under" : "alone")) {
            editGraph(editor, "Change a mask", [&](AnimGraph& graph) {
                anim::switchMaskBone(graph, index, bone, subtree);
                return true;
            });
        }
        ImGui::SetItemTooltip("%s", "Whether the layer also moves the bones under this one");
        ImGui::SameLine();
        ImGui::TextUnformatted(bones.at(bone).c_str());
        if (!known.empty() && std::ranges::find(known, bones.at(bone)) == known.end()) {
            ImGui::SameLine();
            gui::textTone("not in the model shown", gui::Tone::kWarning);
        }
        ImGui::PopID();
    }
    ImGui::PopID();
}

/// @brief The mask of the layer @p index: the bones it plays on.
void drawMask(const GraphEditor& editor, std::size_t index) {
    EditorState& state = *editor.state;
    ImGui::SeparatorText("Mask (none: every bone)");
    const std::vector<std::string> known = previewBones(state);
    drawMaskBones(editor, index, true, known);
    drawMaskBones(editor, index, false, known);
    std::optional<std::string> added = typedMaskBone(state);
    if (!known.empty()) {
        if (std::optional<std::string> picked = pickBone("##pickBone", "Pick a bone", known, state.boneSearch)) {
            added = std::move(picked);
        }
    }
    if (added) {
        editGraph(editor, "Change a mask",
                  [&](AnimGraph& graph) { return anim::addMaskBone(graph, index, *added, true); });
    }
    gui::textDisabled(known.empty() ? "Show a model in the Animation panel to pick its bones in a list."
                                    : "A bone added takes those under it: its button leaves it alone.");
}

/// @brief The settings of the layer shown and of the graph, when nothing is selected.
void drawLayerInspector(const GraphEditor& editor) {
    EditorState& state = *editor.state;
    const std::size_t index = state.animatorLayer;
    const AnimGraph& graph = *editor.current;
    ImGui::SeparatorText("Graph");
    float fade = graph.fade;
    if (ImGui::DragFloat("default fade (s)", &fade, kDragSpeed, 0.0F, FLT_MAX)) {
        editGraph(editor, "Change the graph's fade", [&](AnimGraph& edited) {
            edited.fade = fade;
            return true;
        });
    }
    if (const auto root = graphTextField(state, "root bone", graph.root)) {
        editGraph(editor, "Change the root bone", [&](AnimGraph& edited) {
            edited.root = *root;
            return true;
        });
    }
    if (index == 0) {
        gui::textDisabled("The base layer: select a state or a transition to edit it.");
        return;
    }
    const animation::GraphLayer& layer = graph.layers.at(index);
    ImGui::SeparatorText("Layer");
    if (const auto name = graphTextField(state, "layer name", layer.name)) {
        editGraph(editor, "Rename a layer", [&](AnimGraph& edited) {
            edited.layers.at(index).name = *name;
            return true;
        });
    }
    bool additive = layer.mode == animation::LayerMode::kAdditive;
    float weight = layer.weight;
    bool changed = ImGui::Checkbox("additive", &additive);
    changed = ImGui::SliderFloat("weight", &weight, 0.0F, 1.0F) || changed;
    if (changed) {
        editGraph(editor, "Change a layer", [&](AnimGraph& edited) {
            edited.layers.at(index).mode = additive ? animation::LayerMode::kAdditive : animation::LayerMode::kOverride;
            edited.layers.at(index).weight = weight;
            return true;
        });
    }
    drawMask(editor, index);
    if (ImGui::Button("Remove layer")) {
        if (editGraph(editor, "Remove a layer", [&](AnimGraph& edited) {
                anim::removeLayer(edited, index);
                return true;
            })) {
            state.animatorLayer = 0;
        }
    }
}

/// @brief The inspector: the state or transition selected, else the layer and the graph.
void drawInspector(const GraphEditor& editor) {
    const graph::NodeGraph& selection = editor.state->animatorGraph;
    if (const auto node = selection.focusedNode()) {
        if (const auto state = anim::stateOfNode(*editor.current, *node)) {
            drawStateInspector(editor, *state);
            return;
        }
        gui::textDisabled("Any state: a transition from it may pass from every state of the layer.");
        return;
    }
    if (const auto link = selection.focusedLink()) {
        const LayerView view = viewOf(*editor.current, editor.state->animatorLayer, {});
        if (*link < view.transitions.size()) {
            drawTransitionInspector(editor, view.transitions.at(*link));
            return;
        }
    }
    drawLayerInspector(editor);
}

/// @brief The graph @p id, read: its parameters, its layers' graphs and the inspector side by side.
void drawGraph(const GraphEditor& editor, const std::string& path) {
    EditorState& state = *editor.state;
    const bool typing = std::exchange(state.graphTyping, false);
    graph::NodeGraph selection = state.animatorGraph;
    std::size_t layer = state.animatorLayer;
    drawHeader(editor, path);
    const float width = ImGui::GetContentRegionAvail().x;
    if (ImGui::BeginChild("##parameters", ImVec2{width * kListShare, 0.0F},
                          ImGuiChildFlags_ResizeX | ImGuiChildFlags_Borders)) {
        drawParameters(editor);
    }
    ImGui::EndChild();
    ImGui::SameLine();
    const float rest = ImGui::GetContentRegionAvail().x;
    if (ImGui::BeginChild("##layer", ImVec2{rest * (1.0F - kInspectorShare), 0.0F}, ImGuiChildFlags_Borders)) {
        drawLayerTabs(editor);
        drawLayerGraph(editor);
    }
    ImGui::EndChild();
    ImGui::SameLine();
    if (ImGui::BeginChild("##inspector", ImVec2{0.0F, 0.0F}, ImGuiChildFlags_Borders)) {
        if (!typing) {
            drawInspector(editor);
        } else {
            // A click that selects another node also leaves the field typed in, which is given what was typed in this
            // frame: the inspector shows what it did once more, or the other node would get it.
            std::swap(state.animatorGraph, selection);
            std::swap(state.animatorLayer, layer);
            drawInspector(editor);
            std::swap(state.animatorGraph, selection);
            std::swap(state.animatorLayer, layer);
            if (const auto edited = editor.graphs->get(editor.id); edited != nullptr && edited->graph != nullptr) {
                keepNodeSelected(state, *editor.current, *edited->graph);
                state.animatorLayer = std::min(state.animatorLayer, edited->graph->layers.size() - 1);
            }
        }
    }
    ImGui::EndChild();
}

/// @brief Shows the graph @p id in the panel: its first layer, whole, with nothing selected.
void showGraph(EditorState& state, core::asset::AssetId id) {
    if (state.selectedGraph == id) {
        return;
    }
    state.selectedGraph = id;
    state.animatorGraph = graph::NodeGraph{};
    state.animatorLayer = 0;
    state.animatorFrame = true;
    state.animatorMessage.clear();
}
}  // namespace

std::optional<std::string> graphTextField(EditorState& state, const char* label, std::string_view text) {
    if (ImGui::GetActiveID() != ImGui::GetID(label)) {
        state.textField.fill('\0');
        text.copy(state.textField.data(), std::min(text.size(), state.textField.size() - 1));
    }
    const bool entered =
        ImGui::InputText(label, state.textField.data(), state.textField.size(), ImGuiInputTextFlags_EnterReturnsTrue);
    state.graphTyping = state.graphTyping || ImGui::IsItemActive();
    std::string typed{state.textField.data()};
    // Left with a click elsewhere, the field still holds what was typed; with Escape, what it had.
    if (entered || (ImGui::IsItemDeactivatedAfterEdit() && typed != text)) {
        return typed;
    }
    return std::nullopt;
}

void saveGraph(const GraphEditor& editor, const std::string& path) {
    EditorState& state = *editor.state;
    if (const auto error = writeGraph(state, *editor.current, path)) {
        state.refuse(*error);
        return;
    }
    std::erase(state.unsavedGraphs, editor.id);
    state.graphHistory.markSaved(editor.id);
    state.status = std::format("Saved {}", path);
}

void keepNodeSelected(EditorState& state, const AnimGraph& before, const AnimGraph& after) {
    const std::optional<std::uint32_t> node = state.animatorGraph.focusedNode();
    if (!node) {
        return;
    }
    if (const std::optional<std::uint32_t> now = anim::nodeAfter(before, after, *node); now != node) {
        state.animatorGraph.select(now);
    }
}

bool applyGraph(const GraphEditor& editor, const AnimGraph& edited, std::string_view label) {
    anim::GraphCheck check = anim::checked(edited);
    if (!check.graph) {
        editor.state->animatorMessage = std::move(check.error);
        return false;
    }
    keepNodeSelected(*editor.state, *editor.current, *check.graph);
    static_cast<void>(editor.graphs->replace(editor.id, std::move(*check.graph)));
    editor.state->markGraphChanged(editor.id, label);
    editor.state->animatorMessage.clear();
    return true;
}

bool saveChangedGraphs(EditorState& state) {
    const auto* graphs = std::as_const(*state.world).getResources().get<animation::AnimGraphAssets>();
    if (!state.autoSaveGraphs || graphs == nullptr) {
        return state.unsavedGraphs.empty();
    }
    std::erase_if(state.unsavedGraphs, [&](const core::asset::AssetId id) {
        const animation::AnimGraphAssets::Entry* entry = graphs->get(id);
        if (entry == nullptr || entry->graph == nullptr) {
            return true;
        }
        if (const auto error = writeGraph(state, *entry->graph, entry->path)) {
            state.refuse(*error);
            return false;
        }
        state.graphHistory.markSaved(id);
        return true;
    });
    return state.unsavedGraphs.empty();
}

void autoSaveGraphs(EditorState& state) {
    constexpr std::chrono::milliseconds kQuiet{500};  // several changes in a row are written once
    if (!state.graphChangedAt || std::chrono::steady_clock::now() - *state.graphChangedAt < kQuiet) {
        return;
    }
    state.graphChangedAt.reset();  // a file that cannot be written is tried again at the next change, not each frame
    static_cast<void>(saveChangedGraphs(state));
}

std::optional<GraphEditor> graphEditorOf(EditorState& state) {
    auto graphs = state.world->getResources().getMut<animation::AnimGraphAssets>();
    const animation::AnimGraphAssets::Entry* entry =
        graphs && state.selectedGraph ? graphs->read(*state.selectedGraph) : nullptr;
    if (entry == nullptr || entry->graph == nullptr) {
        return std::nullopt;
    }
    return GraphEditor{.state = &state,
                       .graphs = &*graphs,
                       .id = core::asset::AssetId::fromPath(entry->path),
                       .current = entry->graph};
}

void followInAnimator(EditorState& state) {
    std::optional<AnimatedSelection> selected = state.getSelectedAnimated();
    if (selected == state.followedGraph) {
        return;  // a graph opened by hand since stays open
    }
    auto graphs = state.world->getResources().getMut<animation::AnimGraphAssets>();
    const bool opens = selected && graphs && std::optional{selected->graph} != state.selectedGraph &&
                       graphs->read(selected->graph) != nullptr;
    if (opens && !saveChangedGraphs(state)) {
        return;  // it would leave the screen with changes only Save keeps: followed once saved
    }
    state.followedGraph = std::move(selected);
    if (opens) {
        showGraph(state, state.followedGraph->graph);
    }
}

void drawAnimatorPanel(EditorState& state) {
    if (!state.showAnimator) {
        return;
    }
    if (!ImGui::Begin("Animator", &state.showAnimator)) {
        ImGui::End();
        return;
    }
    auto graphs = state.world->getResources().getMut<animation::AnimGraphAssets>();
    if (!graphs) {
        ImGui::TextUnformatted("The game has no animation: list aylo.Animation in its plugins.");
        ImGui::End();
        return;
    }
    followInAnimator(state);
    const animation::AnimGraphAssets::Entry* entry = state.selectedGraph ? graphs->read(*state.selectedGraph) : nullptr;
    if (entry == nullptr) {
        ImGui::TextUnformatted("Double-click a .animgraph in the Assets to edit it, or make one:");
        ImGui::SameLine();
        if (ImGui::Button("New...")) {
            state.graphPath.fill('\0');
            std::string{"characters/new.animgraph"}.copy(state.graphPath.data(), state.graphPath.size() - 1);
            state.openGraphPopup = true;
        }
        gui::textDisabled("Or drop a model or a file of animations here: each of its clips becomes a state.");
        const ImVec2 room = ImGui::GetContentRegionAvail();
        ImGui::InvisibleButton("##dropClips", ImVec2{std::max(room.x, 1.0F), std::max(room.y, 1.0F)});
        if (const auto file = droppedModel()) {
            openGraphOf(state, *file);
        }
    } else if (entry->graph == nullptr) {
        gui::textTone(entry->error, gui::Tone::kDanger);
        if (ImGui::Button("Read again")) {
            const std::string path = entry->path;
            openAnimGraph(state, path);
        }
    } else {
        const GraphEditor editor{.state = &state,
                                 .graphs = &*graphs,
                                 .id = core::asset::AssetId::fromPath(entry->path),
                                 .current = entry->graph};
        drawGraph(editor, entry->path);
    }
    drawNewGraphPopup(state);
    ImGui::End();
}

void openAnimGraph(EditorState& state, const std::string& path) {
    auto graphs = state.world->getResources().getMut<animation::AnimGraphAssets>();
    if (!graphs) {
        const std::vector<std::string> plugins{std::string{animation::AnimationPlugin::kName}};
        addPlugins(state, plugins, path, [path = path](EditorState& next) { openAnimGraph(next, path); });
        return;
    }
    const core::asset::AssetId id = graphs->load(path);
    const animation::AnimGraphAssets::Entry* entry = graphs->read(id);
    if (entry != nullptr && entry->graph == nullptr) {  // it failed before: the file may be fixed since
        try {
            static_cast<void>(graphs->reload(path));
        } catch (const std::exception& error) {
            state.refuse(error.what());
        }
    }
    showGraph(state, id);
    state.showAnimator = true;
    ImGui::SetWindowFocus("Animator");
    state.status = std::format("Editing {}", path);
}

}  // namespace aylo::editor::panels
