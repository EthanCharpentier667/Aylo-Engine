/*
** EPITECH PROJECT, 2026
** aylo
** File description:
** HierarchyPanel
*/

#include <imgui.h>

#include <algorithm>
#include <array>
#include <cfloat>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <format>
#include <iterator>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "FieldEditor.hpp"
#include "Panels.hpp"
#include "WorldView.hpp"
#include "aylo/ecs/component/Components.hpp"
#include "aylo/ecs/entity/Entity.hpp"
#include "aylo/ecs/entity/Name.hpp"
#include "aylo/ecs/hierarchy/Children.hpp"
#include "aylo/ecs/hierarchy/Parent.hpp"
#include "aylo/ecs/resource/Resources.hpp"
#include "aylo/ecs/world/World.hpp"
#include "core/asset/AssetFiles.hpp"
#include "editor/EditorState.hpp"
#include "editor/gui/Shortcut.hpp"
#include "editor/gui/Text.hpp"
#include "editor/gui/Theme.hpp"
#include "editor/scene/SceneEdit.hpp"
#include "editor/shell/TextEditor.hpp"
#include "plugins/capsule/Capsule.hpp"
#include "plugins/capsule/Capsules.hpp"
#include "plugins/capsule/exceptions/CapsuleException.hpp"
#include "plugins/capsule/format/CapsuleText.hpp"

namespace aylo::editor::panels {

namespace {
namespace capsule = plugins::capsule;

/// @brief What the tree asked for while it was drawn, applied once it is: changing the capsule while walking it would
/// move its nodes.
struct TreeRequest {
    enum class Kind : std::uint8_t { kNone, kAdd, kInstance, kRemove, kMove, kDuplicate };
    Kind kind{Kind::kNone};
    std::uint32_t node{0};             ///< The node acted on: the parent of an added node, the node moved.
    std::uint32_t target{0};           ///< kMove: the new parent.
    std::string path;                  ///< kInstance: the capsule file placed.
    std::vector<std::uint32_t> nodes;  ///< kRemove, kDuplicate: the nodes.
};

/// @brief What a frame of the tree knows: the nodes selected when it began, and the order it draws them in.
struct TreeFrame {
    std::vector<std::uint32_t> selected;  ///< EditorState::getSelectedNodes() when the frame began.
    std::vector<std::uint32_t> order;     ///< The nodes drawn so far, top to bottom.
};

/// @return The nodes a menu entry on @p index acts on: the selection if @p index is in it, else @p index alone.
std::vector<std::uint32_t> actedOn(const TreeFrame& frame, std::uint32_t index) {
    if (std::ranges::find(frame.selected, index) != frame.selected.end()) {
        return frame.selected;
    }
    return {index};
}

/// @brief Selects as a click on @p index asks: alone; with Ctrl, added to or taken out of the selection; with Shift,
/// with every node drawn between the one selected first and it (in the order the tree was drawn last frame).
void clickNode(EditorState& state, const TreeFrame& frame, std::uint32_t index) {
    const ImGuiIO& io = ImGui::GetIO();
    std::vector<std::uint32_t> selected = frame.selected;
    if (io.KeyShift && !selected.empty()) {
        const auto& order = state.hierarchyOrder;
        const auto from = std::ranges::find(order, selected.front());
        const auto to = std::ranges::find(order, index);
        if (from != order.end() && to != order.end()) {
            std::vector<std::uint32_t> range{selected.front()};
            const auto [low, high] = std::minmax(from, to);
            for (auto node = low; node != std::next(high); ++node) {
                if (*node != selected.front()) {
                    range.push_back(*node);
                }
            }
            state.selectNodes(range);
            return;
        }
    }
    if (io.KeyCtrl || io.KeySuper) {
        if (const auto found = std::ranges::find(selected, index); found != selected.end()) {
            selected.erase(found);
        } else {
            selected.insert(selected.begin(), index);  // the node clicked is the one the Inspector shows
        }
        state.selectNodes(selected);
        return;
    }
    const std::array<std::uint32_t, 1> alone{index};
    state.selectNodes(alone);
}

/// @return The text of a payload of the Assets panel.
std::string payloadPath(const ImGuiPayload& payload) {
    return core::asset::normalizePath(std::filesystem::path{
        std::string{static_cast<const char*>(payload.Data), static_cast<std::size_t>(payload.DataSize)}});
}

/// @brief Records in @p request what is dropped on node @p index: another node moves under it, a capsule file from the
/// Assets panel is placed under it.
void acceptDrop(const capsule::Capsule& capsule, std::uint32_t index, TreeRequest& request) {
    if (const ImGuiPayload* payload = ImGui::AcceptDragDropPayload(kNodePayload)) {
        std::uint32_t moved = 0;
        std::memcpy(&moved, payload->Data, sizeof(moved));
        if (!scene::isInSubtree(capsule, index, moved)) {
            request = TreeRequest{.kind = TreeRequest::Kind::kMove, .node = moved, .target = index};
        }
    }
    if (const ImGuiPayload* payload = ImGui::AcceptDragDropPayload(kAssetPayload)) {
        const std::string path = payloadPath(*payload);
        if (capsule::format::isCapsuleFile(path) && path != capsule.getPath()) {
            request = TreeRequest{.kind = TreeRequest::Kind::kInstance, .node = index, .path = path};
        }
    }
}

/// @brief Draws node @p index of @p capsule and its subtree, recording what the user asks for in @p request.
// NOLINTNEXTLINE(misc-no-recursion): the depth is the depth of the scene's tree.
void drawNode(EditorState& state, const capsule::Capsule& capsule, std::uint32_t index, TreeFrame& frame,
              TreeRequest& request) {
    const capsule::CapsuleNode& node = capsule.getNodes().subspan(index).front();
    const std::vector<std::uint32_t> children = scene::childrenOf(capsule, index);
    ImGuiTreeNodeFlags flags = ImGuiTreeNodeFlags_OpenOnArrow | ImGuiTreeNodeFlags_OpenOnDoubleClick |
                               ImGuiTreeNodeFlags_DefaultOpen | ImGuiTreeNodeFlags_SpanAvailWidth;
    if (children.empty()) {
        flags |= ImGuiTreeNodeFlags_Leaf;
    }
    if (std::ranges::find(frame.selected, index) != frame.selected.end()) {
        flags |= ImGuiTreeNodeFlags_Selected;
    }
    frame.order.push_back(index);
    const std::string name =
        index == 0 ? std::filesystem::path{std::string{capsule.getPath()}}.stem().string() : node.name;
    const std::string label = node.instance ? std::format("{}  [{}]", name, node.instance->path) : name;
    ImGui::PushID(static_cast<int>(index));
    // NOLINTNEXTLINE(cppcoreguidelines-pro-type-vararg): a constant format.
    const bool open = ImGui::TreeNodeEx("##node", flags, "%s", label.c_str());
    if (ImGui::IsItemClicked() && !ImGui::IsItemToggledOpen()) {
        clickNode(state, frame, index);
        state.inspectedMaterial.clear();
    }
    if (index != 0 && ImGui::BeginDragDropSource()) {
        ImGui::SetDragDropPayload(kNodePayload, &index, sizeof(index));
        ImGui::TextUnformatted(label.c_str());
        ImGui::EndDragDropSource();
    }
    if (ImGui::BeginDragDropTarget()) {
        acceptDrop(capsule, index, request);
        ImGui::EndDragDropTarget();
    }
    if (ImGui::BeginPopupContextItem()) {
        if (ImGui::MenuItem("Add child")) {
            request = TreeRequest{.kind = TreeRequest::Kind::kAdd, .node = index};
        }
        if (ImGui::MenuItem("Duplicate", gui::shortcutText("D").c_str(), false, index != 0)) {
            request = TreeRequest{.kind = TreeRequest::Kind::kDuplicate, .nodes = actedOn(frame, index)};
        }
        if (ImGui::MenuItem("Delete", "Delete", false, index != 0)) {
            request = TreeRequest{.kind = TreeRequest::Kind::kRemove, .nodes = actedOn(frame, index)};
        }
        ImGui::EndPopup();
    }
    if (open) {
        for (const std::uint32_t child : children) {
            drawNode(state, capsule, child, frame, request);
        }
        ImGui::TreePop();
    }
    ImGui::PopID();
}

/// @return The name of node @p index of @p capsule, for a step of the history: the file's name for the root.
std::string nodeName(const capsule::Capsule& capsule, std::uint32_t index) {
    if (index == 0 || index >= capsule.getNodes().size()) {
        return std::filesystem::path{capsule.getPath()}.stem().string();
    }
    return std::next(capsule.getNodes().begin(), index)->name;
}

/// @return "<verb> 'name'" for one of @p nodes, "<verb> N nodes" for several.
std::string nodesLabel(const capsule::Capsule& capsule, const char* verb, const std::vector<std::uint32_t>& nodes) {
    if (nodes.size() == 1) {
        return std::format("{} '{}'", verb, nodeName(capsule, nodes.front()));
    }
    return std::format("{} {} nodes", verb, nodes.size());
}

/// @return The step of the history @p request makes in @p current.
std::string labelOf(const capsule::Capsule& current, const TreeRequest& request) {
    switch (request.kind) {
        case TreeRequest::Kind::kAdd:
            return std::format("Add a node to '{}'", nodeName(current, request.node));
        case TreeRequest::Kind::kInstance:
            return std::format("Place '{}'", std::filesystem::path{request.path}.stem().string());
        case TreeRequest::Kind::kRemove:
            return nodesLabel(current, "Delete", scene::topmostNodes(current, request.nodes));
        case TreeRequest::Kind::kDuplicate:
            return nodesLabel(current, "Duplicate", scene::topmostNodes(current, request.nodes));
        case TreeRequest::Kind::kMove:
            return std::format("Move '{}' under '{}'", nodeName(current, request.node),
                               nodeName(current, request.target));
        case TreeRequest::Kind::kNone:
            break;
    }
    return {};
}

/// @brief Applies what the tree asked for to the scene, and selects what it made.
void apply(EditorState& state, const capsule::Capsule& current, const TreeRequest& request) {
    const ecs::Components& components = state.world->getComponents();
    capsule::Capsule changed{current.getPath()};
    std::vector<std::uint32_t> selected{0};
    switch (request.kind) {
        case TreeRequest::Kind::kNone:
            return;
        case TreeRequest::Kind::kAdd:
        case TreeRequest::Kind::kInstance: {
            changed = scene::copyCapsule(current, components);
            std::optional<capsule::CapsuleRef> instance;
            std::string name = "Node";
            if (request.kind == TreeRequest::Kind::kInstance) {
                instance = capsule::CapsuleRef{.id = capsule::CapsuleId::fromPath(request.path), .path = request.path};
                name = std::filesystem::path{request.path}.stem().string();
            }
            selected = {scene::addChild(changed, request.node, name, std::move(instance))};
            break;
        }
        case TreeRequest::Kind::kRemove:
            changed = scene::copyCapsule(current, components, {.removed = scene::topmostNodes(current, request.nodes)});
            break;
        case TreeRequest::Kind::kDuplicate:
            changed = scene::copyCapsule(current, components);
            selected = scene::duplicateNodes(changed, components, request.nodes);
            if (selected.empty()) {
                return;
            }
            break;
        case TreeRequest::Kind::kMove: {
            const std::string target = current.getNodePath(request.target);
            changed = scene::copyCapsule(current, components, {.moved = std::pair{request.node, request.target}});
            const std::uint32_t parent = changed.findNode(target).value_or(0);
            selected = {scene::childrenOf(changed, parent).back()};
            break;
        }
    }
    const std::string label = labelOf(current, request);  // before the commit: current is the version it replaces
    scene::commit(*state.world, std::move(changed));
    state.selectNodes(selected);  // after the commit: the selection belongs to the new version
    state.markEditedUnsaved(label);
}

/// @return The capsule being edited, while editing; null: none, or playing.
const capsule::Capsule* editedCapsule(const EditorState& state) {
    const auto edited = state.getEdited();
    const auto* capsules = state.world->getResources().get<capsule::Capsules>();
    if (state.play.isPlaying() || !edited || capsules == nullptr) {
        return nullptr;
    }
    return capsules->find(*edited);
}

/// @brief Applies @p request to the capsule being edited, the message of a failure in the status line.
void applyToEdited(EditorState& state, const TreeRequest& request) {
    const capsule::Capsule* current = editedCapsule(state);
    if (current == nullptr) {
        return;
    }
    try {
        apply(state, *current, request);
    } catch (const capsule::exceptions::CapsuleException& error) {
        state.status = error.what();
    }
}

/// @brief The tree of the capsule being edited, @p id.
void drawSceneTree(EditorState& state, capsule::CapsuleId id) {
    const auto* capsules = state.world->getResources().get<capsule::Capsules>();
    const capsule::Capsule* edited = capsules != nullptr ? capsules->find(id) : nullptr;
    if (edited == nullptr) {
        ImGui::TextUnformatted("The capsule is not loaded.");
        return;
    }
    if (state.prefab) {
        // The way back to the scene, as a breadcrumb: the scene, then the capsule shown alone over it.
        if (ImGui::SmallButton("< Back")) {
            closeActor(state, state.prefab->capsule);
            return;
        }
        ImGui::SameLine();
        const capsule::Capsule* behind = state.scene ? capsules->find(*state.scene) : nullptr;
        gui::textDisabled(behind != nullptr ? std::format("{} >", behind->getPath()) : std::string{"(no scene) >"});
        ImGui::SameLine();
    }
    ImGui::TextUnformatted(std::string{edited->getPath()}.c_str());
    if (state.isEditedUnsaved()) {
        ImGui::SameLine();
        gui::textDisabled("(not saved)");
    }
    if (ImGui::SmallButton("Open in text editor")) {
        const std::filesystem::path file = state.assets / std::string{edited->getPath()};
        if (!shell::openInTextEditor(state.textEditor, file)) {
            state.status = std::format("Could not run '{}'", state.textEditor);
        }
    }
    ImGui::Separator();
    TreeRequest request;
    TreeFrame frame{.selected = state.getSelectedNodes(), .order = {}};
    gui::pushTreeMetrics();
    drawNode(state, *edited, 0, frame, request);
    gui::popTreeMetrics();
    state.hierarchyOrder = std::move(frame.order);
    // The Delete key, while the tree has the keyboard and no text is typed.
    if (ImGui::IsWindowFocused(ImGuiFocusedFlags_RootAndChildWindows) && !ImGui::GetIO().WantTextInput &&
        (ImGui::IsKeyPressed(ImGuiKey_Delete, false) || ImGui::IsKeyPressed(ImGuiKey_Backspace, false)) &&
        request.kind == TreeRequest::Kind::kNone) {
        request = TreeRequest{.kind = TreeRequest::Kind::kRemove, .nodes = frame.selected};
    }
    applyToEdited(state, request);
}

/// @return What the world tree shows for @p entity: its Name, or its index and first components.
std::string labelOf(const ecs::World& world, ecs::Entity entity) {
    if (const auto* name = world.getComponents().get<ecs::Name>(entity); name != nullptr && !name->value.empty()) {
        return std::format("{}  #{}", name->value.view(), entity.getIndex());
    }
    return describeEntity(world, entity);
}

/// @brief Draws @p entity and its children, by their Children.
// NOLINTNEXTLINE(misc-no-recursion): the depth is the depth of the world's hierarchy.
void drawEntityTree(EditorState& state, ecs::Entity entity) {
    const ecs::World& world = *state.world;
    const auto* children = world.getComponents().get<ecs::Children>(entity);
    ImGuiTreeNodeFlags flags = ImGuiTreeNodeFlags_OpenOnArrow | ImGuiTreeNodeFlags_SpanAvailWidth;
    if (children == nullptr || children->entities.empty()) {
        flags |= ImGuiTreeNodeFlags_Leaf;
    }
    if (entity == state.selected) {
        flags |= ImGuiTreeNodeFlags_Selected;
    }
    const std::string label = labelOf(world, entity);
    ImGui::PushID(static_cast<int>(entity.getIndex()));
    // NOLINTNEXTLINE(cppcoreguidelines-pro-type-vararg): a constant format.
    const bool open = ImGui::TreeNodeEx("##entity", flags, "%s", label.c_str());
    if (ImGui::IsItemClicked() && !ImGui::IsItemToggledOpen()) {
        state.selected = entity;
        state.inspectedMaterial.clear();
    }
    if (open) {
        if (children != nullptr) {
            const std::vector<ecs::Entity> below = children->entities;  // drawing may not change it, but stay safe
            for (const ecs::Entity child : below) {
                drawEntityTree(state, child);
            }
        }
        ImGui::TreePop();
    }
    ImGui::PopID();
}

/// @brief The entities of the running world: a tree by their parents, or, with a filter, a flat list.
void drawWorldTree(EditorState& state) {
    ImGui::SetNextItemWidth(-FLT_MIN);
    ImGui::InputTextWithHint("##filter", "Filter by component", state.filter.data(), state.filter.size());
    ImGui::Separator();
    const std::vector<ecs::Entity> entities = collectEntities(*state.world, state.filter.data());
    if (!ImGui::BeginChild("##entities")) {
        ImGui::EndChild();
        return;
    }
    if (state.filter.front() != '\0') {
        for (const ecs::Entity entity : entities) {
            const std::string label = labelOf(*state.world, entity);
            ImGui::PushID(static_cast<int>(entity.getIndex()));
            if (ImGui::Selectable(label.c_str(), entity == state.selected)) {
                state.selected = entity;
                state.inspectedMaterial.clear();
                state.inspectedMaterial.clear();
            }
            ImGui::PopID();
        }
    } else {
        gui::pushTreeMetrics();
        for (const ecs::Entity entity : entities) {
            if (state.world->getComponents().get<ecs::Parent>(entity) == nullptr) {
                drawEntityTree(state, entity);
            }
        }
        gui::popTreeMetrics();
    }
    ImGui::EndChild();
}
}  // namespace

void duplicateSelection(EditorState& state) {
    applyToEdited(state, TreeRequest{.kind = TreeRequest::Kind::kDuplicate, .nodes = state.getSelectedNodes()});
}

void deleteSelection(EditorState& state) {
    applyToEdited(state, TreeRequest{.kind = TreeRequest::Kind::kRemove, .nodes = state.getSelectedNodes()});
}

void drawHierarchyPanel(EditorState& state) {
    if (!state.showHierarchy) {
        return;
    }
    if (ImGui::Begin("Hierarchy", &state.showHierarchy)) {
        if (const auto edited = state.getEdited(); !state.play.isPlaying() && edited) {
            drawSceneTree(state, *edited);
        } else {
            drawWorldTree(state);
        }
    }
    ImGui::End();
}

}  // namespace aylo::editor::panels
