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
#include <functional>
#include <iterator>
#include <optional>
#include <span>
#include <string>
#include <utility>
#include <vector>

#include "FieldEditor.hpp"
#include "Panels.hpp"
#include "SceneActions.hpp"
#include "WorldView.hpp"
#include "aylo/ecs/component/Components.hpp"
#include "aylo/ecs/entity/Entity.hpp"
#include "aylo/ecs/entity/Name.hpp"
#include "aylo/ecs/hierarchy/Children.hpp"
#include "aylo/ecs/hierarchy/Parent.hpp"
#include "aylo/ecs/resource/Resources.hpp"
#include "aylo/ecs/world/World.hpp"
#include "aylo/model/Skeleton.hpp"
#include "core/asset/AssetFiles.hpp"
#include "editor/EditorState.hpp"
#include "editor/anim/Bones.hpp"
#include "editor/gui/Shortcut.hpp"
#include "editor/gui/Text.hpp"
#include "editor/gui/Theme.hpp"
#include "editor/scene/Instance.hpp"
#include "editor/scene/ObjectTemplates.hpp"
#include "editor/scene/Picking.hpp"
#include "editor/scene/SceneEdit.hpp"
#include "editor/shell/TextEditor.hpp"
#include "plugins/animation/Animator.hpp"
#include "plugins/animation/Bone.hpp"
#include "plugins/capsule/Capsule.hpp"
#include "plugins/capsule/Capsules.hpp"

namespace aylo::editor::panels {

namespace {
namespace animation = plugins::animation;
namespace capsule = plugins::capsule;

constexpr float kEdgeShare = 0.28F;     ///< The part of a row, at its top and bottom, that drops beside its node.
constexpr float kScrollEdge = 24.0F;    ///< How near the top or the bottom of the panel a drag scrolls it, in pixels.
constexpr float kScrollSpeed = 420.0F;  ///< How fast, in pixels per second.

/// @brief What a frame of the tree knows and is asked: changing the capsule while walking it would move its nodes, so
/// what the user asks is done once the tree is drawn.
struct TreeFrame {
    const capsule::Capsule* capsule;      ///< The capsule drawn.
    const capsule::Capsules* capsules;    ///< All of them: what its instances show.
    std::vector<std::uint32_t> selected;  ///< EditorState::getSelectedNodes() when the frame began.
    std::vector<std::uint32_t> unfolded;  ///< The nodes above the one to show, when the selection just changed.
    bool reveals{false};                  ///< Whether it just did: its row is scrolled to.
    std::vector<std::uint32_t> order;     ///< The nodes drawn so far, top to bottom.
    std::function<void()> asked;          ///< What the user asked for; empty: nothing.
};

/// @return The nodes a menu entry or a drag on @p index acts on: the selection if @p index is in it, else @p index
/// alone.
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

/// @brief What a drop on @p place does: the nodes dragged move there, or the file from the Assets panel is placed
/// there.
void accept(EditorState& state, TreeFrame& frame, const TreePlace& place, const ImGuiPayload& payload) {
    if (payload.IsDataType(kNodePayload)) {
        std::uint32_t dragged = 0;
        std::memcpy(&dragged, payload.Data, sizeof(dragged));
        frame.asked = [&state, nodes = actedOn(frame, dragged), place] { moveNodes(state, nodes, place); };
    } else if (payload.IsDataType(kAssetPayload)) {
        // On its parent, the root included, as in Unity: only a drop in the picture says where.
        frame.asked = [&state, path = payloadPath(payload), place] {
            placeAsset(state, path, place, {.at2D = glm::vec2{0.0F}, .at3D = glm::vec3{0.0F}});
        };
    }
}

/// @return The payload held over the last item, if it is a node or an asset: delivered or not, without ImGui's outline.
const ImGuiPayload* heldPayload() {
    // NOLINTNEXTLINE(bugprone-signed-bitwise): ImGui's flags are ints.
    constexpr ImGuiDragDropFlags kFlags =
        ImGuiDragDropFlags_AcceptBeforeDelivery | ImGuiDragDropFlags_AcceptNoDrawDefaultRect;
    if (const ImGuiPayload* node = ImGui::AcceptDragDropPayload(kNodePayload, kFlags)) {
        return node;
    }
    return ImGui::AcceptDragDropPayload(kAssetPayload, kFlags);
}

/// @brief The drop on the row of node @p index: at its top edge, before the node; at its bottom edge, after it, or
/// first in it when its children are shown; in the middle, in it. A line, or a frame, shows which.
void acceptDrop(EditorState& state, TreeFrame& frame, std::uint32_t index, bool open) {
    if (!ImGui::BeginDragDropTarget()) {
        return;
    }
    if (const ImGuiPayload* payload = heldPayload()) {
        const capsule::Capsule& capsule = *frame.capsule;
        const ImVec2 min = ImGui::GetItemRectMin();
        const ImVec2 max = ImGui::GetItemRectMax();
        const float share = (ImGui::GetIO().MousePos.y - min.y) / std::max(max.y - min.y, 1.0F);
        TreePlace place{.parent = index};
        std::optional<float> line;  // where the line is; none: a frame around the row
        if (index != 0 && share < kEdgeShare) {
            place = TreePlace{.parent = std::next(capsule.getNodes().begin(), index)->parent, .before = index};
            line = min.y;
        } else if (share > 1.0F - kEdgeShare) {
            const std::vector<std::uint32_t> children = scene::childrenOf(capsule, index);
            if (open && !children.empty()) {
                place.before = children.front();
                line = max.y;
            } else if (index != 0) {
                place.parent = std::next(capsule.getNodes().begin(), index)->parent;
                const std::vector<std::uint32_t> siblings = scene::childrenOf(capsule, place.parent);
                const auto next = std::ranges::upper_bound(siblings, index);
                place.before = next != siblings.end() ? std::optional{*next} : std::nullopt;
                line = max.y;
            }
        }
        ImDrawList& list = *ImGui::GetWindowDrawList();
        const ImU32 color = ImGui::GetColorU32(ImGuiCol_DragDropTarget);
        if (line) {
            list.AddLine({min.x, *line}, {max.x, *line}, color, 2.0F);
        } else {
            list.AddRect(min, max, color, 3.0F);
        }
        if (payload->IsDelivery()) {
            accept(state, frame, place, *payload);
        }
    }
    ImGui::EndDragDropTarget();
}

/// @brief The entries that make a node under @p parent: an empty one, the objects of the Create menu, a paste.
void creationItems(EditorState& state, TreeFrame& frame, std::uint32_t parent) {
    if (ImGui::MenuItem(parent == 0 ? "Create empty" : "Create empty child")) {
        frame.asked = [&state, parent] { createEmpty(state, parent); };
    }
    if (const scene::ObjectTemplate* object = createObjectItems(state)) {
        frame.asked = [&state, object, parent] { createObject(state, *object, parent); };
    }
}

/// @brief The menu of node @p index.
void nodeMenu(EditorState& state, TreeFrame& frame, std::uint32_t index) {
    creationItems(state, frame, index);
    ImGui::Separator();
    const bool isNode = index != 0;
    // The entries act on the selection: the node clicked, if it was not in it.
    const auto onSelection = [&](void (*act)(EditorState&)) {
        frame.asked = [&state, nodes = actedOn(frame, index), act] {
            state.selectNodes(nodes);
            act(state);
        };
    };
    if (ImGui::MenuItem("Rename", "F2", false, isNode)) {
        frame.asked = [&state, index] {
            state.selectNodes(std::array{index});
            startRename(state);
        };
    }
    if (ImGui::MenuItem("Cut", gui::shortcutText("X").c_str(), false, isNode)) {
        onSelection(&cutSelection);
    }
    if (ImGui::MenuItem("Copy", gui::shortcutText("C").c_str(), false, isNode)) {
        onSelection([](EditorState& editor) { static_cast<void>(copySelection(editor)); });
    }
    if (ImGui::MenuItem("Paste", gui::shortcutText("V").c_str(), false, state.copied.has_value())) {
        frame.asked = [&state, index] {
            state.selectNodes(std::array{index});
            pasteCopied(state);
        };
    }
    if (ImGui::MenuItem("Paste as child", gui::shortcutText("Shift+V").c_str(), false, state.copied.has_value())) {
        frame.asked = [&state, index] { pasteCopied(state, index); };
    }
    ImGui::Separator();
    if (ImGui::MenuItem("Duplicate", gui::shortcutText("D").c_str(), false, isNode)) {
        onSelection(&duplicateSelection);
    }
    if (ImGui::MenuItem("Delete", "Delete", false, isNode)) {
        onSelection(&deleteSelection);
    }
    ImGui::Separator();
    const bool plain = isNode && !std::next(frame.capsule->getNodes().begin(), index)->instance;
    if (ImGui::MenuItem("Save as capsule...", nullptr, false, plain)) {
        askSaveCapsule(state, index, state.assetRoot == AssetRoot::kAssets ? state.assetFolder : std::string{});
    }
    if (const auto& instance = std::next(frame.capsule->getNodes().begin(), index)->instance) {
        if (ImGui::MenuItem("Open its capsule")) {
            frame.asked = [&state, path = instance->path] { openPrefab(state, path); };
        }
    }
}

/// @brief The field of @p rename, which names node @p index in place of its label: Enter, or a click elsewhere, gives
/// the name; Escape keeps the old one.
void drawRename(EditorState& state, NodeRename& rename, TreeFrame& frame, std::uint32_t index) {
    ImGui::SameLine();
    ImGui::SetNextItemWidth(-FLT_MIN);
    if (!rename.started) {
        ImGui::SetKeyboardFocusHere();
        ImGui::SetScrollHereY();
    }
    const bool entered = ImGui::InputText("##rename", rename.text.data(), rename.text.size(),
                                          ImGuiInputTextFlags_EnterReturnsTrue | ImGuiInputTextFlags_AutoSelectAll);
    const bool left = rename.started && !ImGui::IsItemActive();
    rename.started = rename.started || ImGui::IsItemActive();
    if (!entered && !left) {
        return;
    }
    if (!ImGui::IsKeyPressed(ImGuiKey_Escape, false)) {
        frame.asked = [&state, index, name = std::string{rename.text.data()}] { renameNode(state, index, name); };
    }
    state.renaming.reset();
}

/// @return Whether @p inner, a capsule instanced, has nodes to unfold below its root: its own, or those of the capsule
/// its root instances.
bool hasInnerNodes(const capsule::Capsules& capsules, const capsule::Capsule* inner) {
    constexpr int kMaxDepth = 16;  // a capsule that instances itself
    for (int depth = 0; inner != nullptr && depth < kMaxDepth; ++depth) {
        if (inner->getNodes().size() > 1) {
            return true;
        }
        inner = scene::instancedBy(capsules, inner->getNodes().front());
    }
    return false;
}

/// @brief An instance being unfolded: which node of the capsule edited it is, and the way to the node drawn.
struct Unfolding {
    std::uint32_t instance;           ///< The node of the capsule edited.
    std::vector<std::uint32_t> path;  ///< The nodes entered so far (scene::findInner()).
};

/// @brief Scrolls to the row drawn last, if it is out of view.
void scrollToRow() {
    if (!ImGui::IsItemVisible()) {
        ImGui::SetScrollHereY();
    }
}

/// @return The skeleton the animator @p animator moves, when it has bones to list; null otherwise.
const model::Skeleton* listedSkeleton(EditorState& state, const animation::Animator* animator) {
    const model::Skeleton* skeleton =
        animator != nullptr ? anim::skeletonOf(*state.world, animator->skeleton) : nullptr;
    return skeleton != nullptr && !skeleton->bones.empty() ? skeleton : nullptr;
}

/// @brief The bones of a model in the tree: what they belong to, and what a click on one does.
struct BoneRows {
    const model::Skeleton* skeleton;                       ///< The bones.
    const animation::Animator* animator;                   ///< The animator that moves them: which ones it exposes.
    std::function<void()> select;                          ///< Selects what has the animator.
    std::function<void(const std::string&, bool)> expose;  ///< Exposes a bone or not; empty: it cannot be changed here.
};

/// @brief Draws the row of the bone @p index and those of the bones under it.
// NOLINTNEXTLINE(misc-no-recursion): the depth is the depth of the skeleton.
void drawBoneRow(EditorState& state, const BoneRows& rows, std::size_t index) {
    const model::Bone& bone = rows.skeleton->bones.at(index);
    std::vector<std::size_t> children;
    for (std::size_t other = index + 1; other < rows.skeleton->bones.size(); ++other) {  // a parent is before
        if (std::cmp_equal(rows.skeleton->bones.at(other).parent, index)) {
            children.push_back(other);
        }
    }
    const bool exposed = std::ranges::find(rows.animator->exposedBones, animation::boneId(bone.name)) !=
                         rows.animator->exposedBones.end();
    ImGuiTreeNodeFlags flags =
        ImGuiTreeNodeFlags_OpenOnArrow | ImGuiTreeNodeFlags_SpanAvailWidth | ImGuiTreeNodeFlags_DefaultOpen;
    flags |= children.empty() ? ImGuiTreeNodeFlags_Leaf : ImGuiTreeNodeFlags_None;
    flags |= bone.name == state.selectedBone ? ImGuiTreeNodeFlags_Selected : ImGuiTreeNodeFlags_None;
    ImGui::PushID(static_cast<int>(index));
    // NOLINTNEXTLINE(cppcoreguidelines-pro-type-vararg): a constant format.
    const bool open = ImGui::TreeNodeEx("##bone", flags, "%s%s", bone.name.c_str(), exposed ? "  (exposed)" : "");
    if (ImGui::IsItemClicked() && !ImGui::IsItemToggledOpen()) {
        rows.select();
        state.selectedBone = bone.name;
    }
    if (ImGui::BeginPopupContextItem()) {
        if (ImGui::MenuItem("Copy its name")) {
            ImGui::SetClipboardText(bone.name.c_str());
        }
        if (ImGui::MenuItem(exposed ? "Stop exposing it" : "Expose it", nullptr, false,
                            static_cast<bool>(rows.expose))) {
            rows.expose(bone.name, !exposed);
        }
        ImGui::EndPopup();
    }
    if (open) {
        for (const std::size_t child : children) {
            drawBoneRow(state, rows, child);
        }
        ImGui::TreePop();
    }
    ImGui::PopID();
}

/// @brief Draws the folded row "Bones" and, once unfolded, those of a model, greyed: they are no nodes.
void drawBoneRows(EditorState& state, const BoneRows& rows) {
    ImGui::PushStyleColor(ImGuiCol_Text, ImGui::GetStyleColorVec4(ImGuiCol_TextDisabled));
    // NOLINTNEXTLINE(cppcoreguidelines-pro-type-vararg): a constant format.
    if (ImGui::TreeNodeEx("##bones", ImGuiTreeNodeFlags_SpanAvailWidth, "Bones (%zu)", rows.skeleton->bones.size())) {
        for (std::size_t index = 0; index < rows.skeleton->bones.size(); ++index) {
            if (rows.skeleton->bones.at(index).parent == model::kNoParent) {
                drawBoneRow(state, rows, index);
            }
        }
        ImGui::TreePop();
    }
    ImGui::PopStyleColor();
}

/// @brief Draws the row of node @p child of @p inner, greyed: a click shows it in the Inspector, a double-click opens
/// the capsule that has it.
/// @return Whether it is unfolded.
bool drawInnerRow(EditorState& state, TreeFrame& frame, const capsule::Capsule& inner, const std::uint32_t child,
                  const Unfolding& unfolding) {
    const capsule::CapsuleNode& node = *std::next(inner.getNodes().begin(), child);
    ImGuiTreeNodeFlags flags = ImGuiTreeNodeFlags_OpenOnArrow | ImGuiTreeNodeFlags_SpanAvailWidth;
    const auto* animator = scene::valueOf<animation::Animator>(*frame.capsules, node, state.world->getComponents());
    if (scene::childrenOf(inner, child).empty() && listedSkeleton(state, animator) == nullptr &&
        !hasInnerNodes(*frame.capsules, scene::instancedBy(*frame.capsules, node))) {
        flags |= ImGuiTreeNodeFlags_Leaf;
    }
    const auto& shown = state.selectedInner;
    const bool selected = shown && shown->instance == unfolding.instance && shown->path == unfolding.path &&
                          state.selectedNode == unfolding.instance;
    if (selected) {
        flags |= ImGuiTreeNodeFlags_Selected;
    }
    const std::string label = node.instance ? std::format("{}  [{}]", node.name, node.instance->path) : node.name;
    if (frame.reveals && shown && shown->instance == unfolding.instance &&
        scene::isAbove(*frame.capsules, *std::next(frame.capsule->getNodes().begin(), unfolding.instance),
                       unfolding.path, shown->path)) {
        ImGui::SetNextItemOpen(true);
    }
    ImGui::PushStyleColor(ImGuiCol_Text, ImGui::GetStyleColorVec4(selected ? ImGuiCol_Text : ImGuiCol_TextDisabled));
    // NOLINTNEXTLINE(cppcoreguidelines-pro-type-vararg): a constant format.
    const bool open = ImGui::TreeNodeEx("##inner", flags, "%s", label.c_str());
    ImGui::PopStyleColor();
    if (frame.reveals && selected) {
        scrollToRow();
    }
    if (ImGui::IsItemHovered()) {
        gui::tooltip(std::format("In {}: double-click to open it and change this node", inner.getPath()));
        if (ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left) && !ImGui::IsItemToggledOpen()) {
            frame.asked = [&state, path = std::string{inner.getPath()}, child] {
                openPrefab(state, path);
                state.selectNodes(std::array{child});
            };
        }
    }
    if (ImGui::IsItemClicked() && !ImGui::IsItemToggledOpen()) {
        state.selectInner(unfolding.instance, unfolding.path);
        state.inspectNoAsset();
    }
    return open;
}

/// @brief Draws what is inside @p node, an instance: the nodes of its capsule, to look at.
// NOLINTNEXTLINE(misc-no-recursion): the depth is the depth of the instances, which the capsules keep finite.
void drawInside(EditorState& state, TreeFrame& frame, const capsule::CapsuleNode& node, Unfolding& unfolding) {
    constexpr std::size_t kMaxDepth = 32;
    const capsule::Capsule* inner = scene::instancedBy(*frame.capsules, node);
    if (inner == nullptr || unfolding.path.size() > kMaxDepth) {
        return;
    }
    // The capsule's root is the instance itself: what its root instances comes first, then its children.
    const capsule::CapsuleNode& root = inner->getNodes().front();
    unfolding.path.push_back(0);
    ImGui::PushID("##root");
    drawInside(state, frame, root, unfolding);
    ImGui::PopID();
    unfolding.path.pop_back();
    // NOLINTNEXTLINE(misc-no-recursion): the depth is the depth of the capsule's tree.
    const auto drawBelow = [&](const auto& self, const std::uint32_t parent) -> void {
        for (const std::uint32_t child : scene::childrenOf(*inner, parent)) {
            unfolding.path.push_back(child);
            ImGui::PushID(static_cast<int>(child));
            if (drawInnerRow(state, frame, *inner, child, unfolding)) {
                const capsule::CapsuleNode& shown = *std::next(inner->getNodes().begin(), child);
                const auto* animator =
                    scene::valueOf<animation::Animator>(*frame.capsules, shown, state.world->getComponents());
                if (const model::Skeleton* skeleton = listedSkeleton(state, animator)) {
                    drawBoneRows(state, {.skeleton = skeleton,
                                         .animator = animator,
                                         .select = [&] { state.selectInner(unfolding.instance, unfolding.path); },
                                         .expose = {}});
                }
                drawInside(state, frame, *std::next(inner->getNodes().begin(), child), unfolding);
                // The path names nodes of one capsule each: a child of the same capsule replaces its parent in it.
                unfolding.path.pop_back();
                self(self, child);
                unfolding.path.push_back(child);
                ImGui::TreePop();
            }
            ImGui::PopID();
            unfolding.path.pop_back();
        }
    };
    drawBelow(drawBelow, 0);
}

/// @return Whether the row of node @p index is the one selected, and not a node inside it.
bool isRowSelected(const EditorState& state, const TreeFrame& frame, std::uint32_t index) {
    return std::ranges::find(frame.selected, index) != frame.selected.end() &&
           (!state.selectedInner || state.selectedInner->instance != index);
}

/// @brief What the row of a node has under it.
struct NodeContent {
    bool unfolds{false};                           ///< Whether it is an instance with nodes inside.
    const animation::Animator* animator{nullptr};  ///< Its animator; null: none.
    const model::Skeleton* skeleton{nullptr};      ///< The bones it lists; null: none.
    std::span<const std::uint32_t> children;       ///< Its children.
};

/// @return How the row of node @p index looks, @p content under it, being renamed or not.
ImGuiTreeNodeFlags flagsOf(const EditorState& state, const TreeFrame& frame, std::uint32_t index,
                           const NodeContent& content, bool renamed) {
    ImGuiTreeNodeFlags flags =
        ImGuiTreeNodeFlags_OpenOnArrow | ImGuiTreeNodeFlags_OpenOnDoubleClick | ImGuiTreeNodeFlags_SpanAvailWidth;
    if (!content.unfolds || !content.children.empty()) {
        flags |= ImGuiTreeNodeFlags_DefaultOpen;  // an instance starts folded: what is inside is its capsule's
    }
    if (renamed) {
        flags |= ImGuiTreeNodeFlags_AllowOverlap;
    }
    if (content.children.empty() && !content.unfolds && content.skeleton == nullptr) {
        flags |= ImGuiTreeNodeFlags_Leaf;
    }
    if (isRowSelected(state, frame, index)) {
        flags |= ImGuiTreeNodeFlags_Selected;
    }
    return flags;
}

/// @brief Draws the bones of node @p index, whose row is open, and what is inside the instance it is.
void drawContent(EditorState& state, TreeFrame& frame, std::uint32_t index, const NodeContent& content) {
    if (content.skeleton != nullptr) {
        const auto expose = [&state, &frame, index](const std::string& bone, bool exposed) {
            frame.asked = [&state, index, name = std::string{bone}, exposed] {
                exposeBone(state, index, name, exposed);
            };
        };
        drawBoneRows(state, {.skeleton = content.skeleton,
                             .animator = content.animator,
                             .select = [&state, index] { state.selectNodes(std::array{index}); },
                             .expose = expose});
    }
    if (content.unfolds) {
        Unfolding unfolding{.instance = index, .path = {}};
        ImGui::PushID("##inside");
        drawInside(state, frame, frame.capsule->getNodes().subspan(index).front(), unfolding);
        ImGui::PopID();
    }
}

/// @brief Draws node @p index and its subtree, recording what the user asks for in @p frame.
// NOLINTNEXTLINE(misc-no-recursion): the depth is the depth of the scene's tree.
void drawNode(EditorState& state, TreeFrame& frame, std::uint32_t index) {
    const capsule::Capsule& capsule = *frame.capsule;
    const capsule::CapsuleNode& node = capsule.getNodes().subspan(index).front();
    const std::vector<std::uint32_t> children = scene::childrenOf(capsule, index);
    NodeRename* const rename = state.renaming && state.renaming->node == index ? &*state.renaming : nullptr;
    const auto* animator = scene::valueOf<animation::Animator>(*frame.capsules, node, state.world->getComponents());
    const NodeContent content{.unfolds = hasInnerNodes(*frame.capsules, scene::instancedBy(*frame.capsules, node)),
                              .animator = animator,
                              .skeleton = listedSkeleton(state, animator),
                              .children = children};
    const ImGuiTreeNodeFlags flags = flagsOf(state, frame, index, content, rename != nullptr);
    frame.order.push_back(index);
    const std::string name =
        index == 0 ? std::filesystem::path{std::string{capsule.getPath()}}.stem().string() : node.name;
    const std::string label = node.instance ? std::format("{}  [{}]", name, node.instance->path) : name;
    ImGui::PushID(static_cast<int>(index));
    if (std::ranges::find(frame.unfolded, index) != frame.unfolded.end()) {
        ImGui::SetNextItemOpen(true);
    }
    // NOLINTNEXTLINE(cppcoreguidelines-pro-type-vararg): a constant format.
    const bool open = ImGui::TreeNodeEx("##node", flags, "%s", rename != nullptr ? "" : label.c_str());
    if (frame.reveals && state.selectedNode == index && !state.getSelectedInner()) {
        scrollToRow();
    }
    if (ImGui::IsItemClicked() && !ImGui::IsItemToggledOpen()) {
        clickNode(state, frame, index);
        state.inspectNoAsset();
    }
    if (index != 0 && ImGui::BeginDragDropSource()) {
        ImGui::SetDragDropPayload(kNodePayload, &index, sizeof(index));
        const std::size_t count = scene::topmostNodes(capsule, actedOn(frame, index)).size();
        ImGui::TextUnformatted(count > 1 ? std::format("{} nodes", count).c_str() : label.c_str());
        ImGui::EndDragDropSource();
    }
    acceptDrop(state, frame, index, open);
    if (ImGui::BeginPopupContextItem()) {
        nodeMenu(state, frame, index);
        ImGui::EndPopup();
    }
    if (rename != nullptr) {
        drawRename(state, *rename, frame, index);
    }
    if (open) {
        drawContent(state, frame, index, content);
        for (const std::uint32_t child : children) {
            drawNode(state, frame, child);
        }
        ImGui::TreePop();
    }
    ImGui::PopID();
}

/// @brief The space under the tree: a click there selects the root, a right-click makes or pastes under it, a drop goes
/// last under it.
void drawEmptySpace(EditorState& state, TreeFrame& frame) {
    const ImVec2 left = ImGui::GetContentRegionAvail();
    constexpr float kLeast = 40.0F;  // always some, under a tree longer than the panel
    ImGui::InvisibleButton("##empty", {std::max(left.x, 1.0F), std::max(left.y, kLeast)});
    if (ImGui::IsItemClicked()) {
        state.selectNodes(std::array{0U});
        state.inspectNoAsset();
    }
    if (ImGui::BeginDragDropTarget()) {
        if (const ImGuiPayload* payload = heldPayload()) {
            const ImVec2 min = ImGui::GetItemRectMin();
            const float right = ImGui::GetItemRectMax().x;
            ImGui::GetWindowDrawList()->AddLine(min, {right, min.y}, ImGui::GetColorU32(ImGuiCol_DragDropTarget), 2.0F);
            if (payload->IsDelivery()) {
                accept(state, frame, TreePlace{}, *payload);
            }
        }
        ImGui::EndDragDropTarget();
    }
    if (ImGui::BeginPopupContextItem("##emptyMenu")) {
        creationItems(state, frame, 0);
        ImGui::Separator();
        if (ImGui::MenuItem("Paste", gui::shortcutText("V").c_str(), false, state.copied.has_value())) {
            frame.asked = [&state] { pasteCopied(state, 0); };
        }
        ImGui::EndPopup();
    }
}

/// @brief Scrolls the tree while something is dragged near its top or its bottom.
void scrollWhileDragging() {
    const ImGuiPayload* payload = ImGui::GetDragDropPayload();
    if (payload == nullptr || !ImGui::IsWindowHovered(ImGuiHoveredFlags_AllowWhenBlockedByActiveItem)) {
        return;
    }
    const float top = ImGui::GetWindowPos().y;
    const float bottom = top + ImGui::GetWindowHeight();
    const float mouse = ImGui::GetIO().MousePos.y;
    const float step = kScrollSpeed * ImGui::GetIO().DeltaTime;
    if (mouse < top + kScrollEdge) {
        ImGui::SetScrollY(std::max(ImGui::GetScrollY() - step, 0.0F));
    } else if (mouse > bottom - kScrollEdge) {
        ImGui::SetScrollY(std::min(ImGui::GetScrollY() + step, ImGui::GetScrollMaxY()));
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
            state.refuse(std::format("Could not run '{}'", state.textEditor));
        }
    }
    ImGui::Separator();
    TreeFrame frame{.capsule = edited,
                    .capsules = capsules,
                    .selected = state.getSelectedNodes(),
                    .unfolded = {},
                    .order = {},
                    .asked = {}};
    const std::optional<scene::PickedNode> inner = state.getSelectedInner();
    RevealedSelection now{.capsule = id,
                          .node = state.selectedNode,
                          .path = inner ? inner->path : std::vector<std::uint32_t>{},
                          .entity = {}};
    frame.reveals = now != state.revealed;
    if (frame.reveals && now.node && *now.node < edited->getNodes().size()) {
        if (inner) {
            frame.unfolded.push_back(*now.node);
        }
        for (std::uint32_t node = *now.node; node != 0;) {
            node = std::next(edited->getNodes().begin(), node)->parent;
            frame.unfolded.push_back(node);
        }
    }
    state.revealed = std::move(now);
    if (ImGui::BeginChild("##tree")) {
        gui::pushTreeMetrics();
        drawNode(state, frame, 0);
        gui::popTreeMetrics();
        drawEmptySpace(state, frame);
        scrollWhileDragging();
    }
    ImGui::EndChild();
    state.hierarchyOrder = std::move(frame.order);
    if (!frame.asked) {
        useEditKeys(state);  // the clipboard, Delete and F2, while the tree has the keyboard
    } else {
        frame.asked();
    }
}

/// @brief Says that no scene is open, over the entities the game has without one.
void drawNoScene(EditorState& state) {
    ImGui::TextUnformatted("No scene is open.");
    ImGui::BeginDisabled(state.assets.empty());
    if (ImGui::Button("New scene")) {
        askNewScene(state);
    }
    ImGui::SameLine();
    if (ImGui::Button("Open a scene")) {
        askOpenScene(state);
    }
    ImGui::EndDisabled();
    ImGui::Separator();
}

/// @return What the world tree shows for @p entity: its Name, or its index and first components.
std::string labelOf(const ecs::World& world, ecs::Entity entity) {
    if (const auto* name = world.getComponents().get<ecs::Name>(entity); name != nullptr && !name->value.empty()) {
        return std::format("{}  #{}", name->value.view(), entity.getIndex());
    }
    return describeEntity(world, entity);
}

/// @brief Draws @p entity and its children, by their Children.
/// @param unfolded The entities above the one selected, when it was selected since the last frame; its row is then
/// scrolled to (@p reveals).
// NOLINTNEXTLINE(misc-no-recursion): the depth is the depth of the world's hierarchy.
void drawEntityTree(EditorState& state, ecs::Entity entity, const std::vector<ecs::Entity>& unfolded, bool reveals) {
    const ecs::World& world = *state.world;
    const auto* children = world.getComponents().get<ecs::Children>(entity);
    ImGuiTreeNodeFlags flags = ImGuiTreeNodeFlags_OpenOnArrow | ImGuiTreeNodeFlags_SpanAvailWidth;
    const auto* animator = world.getComponents().get<animation::Animator>(entity);
    const model::Skeleton* skeleton = listedSkeleton(state, animator);
    if ((children == nullptr || children->entities.empty()) && skeleton == nullptr) {
        flags |= ImGuiTreeNodeFlags_Leaf;
    }
    if (entity == state.selected) {
        flags |= ImGuiTreeNodeFlags_Selected;
    }
    const std::string label = labelOf(world, entity);
    ImGui::PushID(static_cast<int>(entity.getIndex()));
    if (std::ranges::find(unfolded, entity) != unfolded.end()) {
        ImGui::SetNextItemOpen(true);
    }
    // NOLINTNEXTLINE(cppcoreguidelines-pro-type-vararg): a constant format.
    const bool open = ImGui::TreeNodeEx("##entity", flags, "%s", label.c_str());
    if (reveals && entity == state.selected) {
        scrollToRow();
    }
    if (ImGui::IsItemClicked() && !ImGui::IsItemToggledOpen()) {
        state.selected = entity;
        state.inspectNoAsset();
    }
    if (open) {
        if (skeleton != nullptr) {
            drawBoneRows(state, {.skeleton = skeleton,
                                 .animator = animator,
                                 .select = [&state, entity] { state.selected = entity; },
                                 .expose = {}});
        }
        if (children != nullptr) {
            const std::vector<ecs::Entity> below = children->entities;  // drawing may not change it, but stay safe
            for (const ecs::Entity child : below) {
                drawEntityTree(state, child, unfolded, reveals);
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
                state.inspectNoAsset();
            }
            ImGui::PopID();
        }
    } else {
        RevealedSelection now{.capsule = {}, .node = {}, .path = {}, .entity = state.selected};
        const bool reveals = now != state.revealed && state.world->isAlive(state.selected);
        state.revealed = std::move(now);
        std::vector<ecs::Entity> unfolded;
        for (const auto* above = reveals ? state.world->getComponents().get<ecs::Parent>(state.selected) : nullptr;
             above != nullptr; above = state.world->getComponents().get<ecs::Parent>(above->entity)) {
            unfolded.push_back(above->entity);
        }
        gui::pushTreeMetrics();
        for (const ecs::Entity entity : entities) {
            if (state.world->getComponents().get<ecs::Parent>(entity) == nullptr) {
                drawEntityTree(state, entity, unfolded, reveals);
            }
        }
        gui::popTreeMetrics();
    }
    ImGui::EndChild();
}
}  // namespace

void drawHierarchyPanel(EditorState& state) {
    if (!state.showHierarchy) {
        return;
    }
    if (ImGui::Begin("Hierarchy", &state.showHierarchy)) {
        if (const auto edited = state.getEdited(); !state.play.isPlaying() && edited) {
            drawSceneTree(state, *edited);
        } else {
            if (!state.play.isPlaying()) {
                drawNoScene(state);
            }
            drawWorldTree(state);
        }
    }
    ImGui::End();
}

}  // namespace aylo::editor::panels
