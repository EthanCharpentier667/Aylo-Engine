/*
** EPITECH PROJECT, 2026
** aylo
** File description:
** AssetsPanel
*/

#include <imgui.h>

#include <algorithm>
#include <cfloat>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <format>
#include <fstream>
#include <iterator>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>
#include <vector>

#include "AssetKind.hpp"
#include "AssetRenaming.hpp"
#include "AssetSelection.hpp"
#include "FieldEditor.hpp"
#include "Panels.hpp"
#include "SceneActions.hpp"
#include "aylo/contract/renderer/drawing/Texture.hpp"
#include "aylo/ecs/resource/Resources.hpp"
#include "aylo/ecs/world/World.hpp"
#include "editor/EditorState.hpp"
#include "editor/behaviour/BehaviourFiles.hpp"
#include "editor/gui/GuiMesh.hpp"
#include "editor/gui/Text.hpp"
#include "editor/preview/Thumbnails.hpp"
#include "editor/scene/Isolation.hpp"
#include "editor/scene/SceneEdit.hpp"
#include "editor/shell/TextEditor.hpp"
#include "plugins/capsule/Capsule.hpp"
#include "plugins/capsule/Capsules.hpp"
#include "plugins/capsule/format/CapsuleText.hpp"
#include "plugins/shader/BuiltinShaders.hpp"
#include "plugins/shader/MaterialFile.hpp"

namespace aylo::editor::panels {

namespace {
namespace capsule = plugins::capsule;
constexpr const char* kMovePayload =
    "AYLO_MOVE";  ///< What a folder or a script dragged carries: the panel alone takes it.
constexpr const char* kPopup = "Asset##popup";  ///< The popup every action of the panel goes through.
constexpr float kMinIcon = 32.0F;               ///< The smallest icon the slider gives, in pixels.
constexpr float kMaxIcon = 128.0F;              ///< The biggest.
constexpr float kIconScale = 0.8F;              ///< The glyph's size relative to its cell, so it fits with margin.

/// @return The folder of the game @p root is: its assets or its scripts.
const std::filesystem::path& rootPath(const EditorState& state, AssetRoot root) {
    return root == AssetRoot::kScripts ? state.scripts : state.assets;
}

/// @return The name the panel gives @p root.
const char* rootName(AssetRoot root) { return root == AssetRoot::kScripts ? "scripts" : "assets"; }

/// @return @p path in @p root, with forward slashes; "" for the root itself.
std::string relativeOf(const EditorState& state, AssetRoot root, const std::filesystem::path& path) {
    const std::string relative = path.lexically_relative(rootPath(state, root)).generic_string();
    return relative == "." ? std::string{} : relative;
}

/// @return The kind of the entry @p relative of @p root: a script by what it is to the game, any other file by its
/// extension.
AssetKind kindIn(const EditorState& state, AssetRoot root, const std::string& relative, bool isFolder) {
    return root == AssetRoot::kScripts ? scriptKindOf(relative, state.scriptEntries, isFolder)
                                       : kindOf(relative, isFolder);
}

/// @return Whether @p kind is Luau, which a double-click opens in the text editor.
bool isLuau(AssetKind kind) {
    return kind == AssetKind::kScript || kind == AssetKind::kBehaviour || kind == AssetKind::kEntry ||
           kind == AssetKind::kTypes;
}

/// @brief Opens @p file in the text editor; why not goes to the status line.
void openText(EditorState& state, const std::filesystem::path& file) {
    if (!shell::openInTextEditor(state.textEditor, file)) {
        state.refuse(std::format("Could not run '{}'", state.textEditor));
    }
}

/// @return @p folder and @p name joined, in the assets.
std::string join(std::string_view folder, std::string_view name) {
    return folder.empty() ? std::string{name} : std::format("{}/{}", folder, name);
}

/// @brief Asks for the popup of @p action on @p target, in @p root.
void request(EditorState& state, AssetRoot root, AssetAction action, std::string target, std::string_view text = {}) {
    state.assetAction = action;
    state.assetActionRoot = root;
    state.assetTarget = std::move(target);
    state.assetName.fill('\0');
    std::memcpy(state.assetName.data(), text.data(), std::min(text.size(), state.assetName.size() - 1));
    state.openAssetPopup = true;
}

/// @brief Asks, in the popup, to confirm that the files and folders @p paths of @p root are deleted.
void requestDelete(EditorState& state, AssetRoot root, std::vector<std::string> paths) {
    state.assetDoomed = std::move(paths);
    request(state, root, AssetAction::kDelete, {});
}

/// @brief Stops editing the capsule @p id, deleted: its prefab mode ends, or its scene closes.
void forget(EditorState& state, capsule::CapsuleId id) {
    closeActor(state, id);
    state.history.forget(id);  // a file of that name made later starts with no history
    std::erase(state.unsaved, id);
    if (state.scene == id) {
        state.scene.reset();
        state.selectedNode.reset();
    }
}

/// @return Whether the capsules know @p path, reading it first if they do not; why not goes to the status line.
bool ensureLoaded(EditorState& state, const std::string& path) {
    const auto* capsules = state.world->getResources().get<capsule::Capsules>();
    if (capsules == nullptr) {
        state.refuse("The game has no capsules: list aylo.Capsule in its plugins");
        return false;
    }
    if (capsules->find(capsule::CapsuleId::fromPath(path)) != nullptr) {
        return true;
    }
    if (const std::vector<std::string> errors = scene::readFiles(*state.world, std::span{&path, 1}); !errors.empty()) {
        state.refuse(errors.front());
        return false;
    }
    return true;
}

/// @brief Starts to drag the last item, the file or folder @p relative of @p root shown as @p label, when the mouse
/// does: to a folder of the panel, with @p carried (@p relative too, when it is one of several), or, for a file of the
/// assets, alone to a field, the Scene or the Hierarchy.
void dragItem(EditorState& state, AssetRoot root, const std::string& relative, bool isFolder, const std::string& label,
              const std::vector<std::string>& carried = {}) {
    if (!ImGui::BeginDragDropSource()) {
        return;
    }
    const bool several = carried.size() > 1 && std::ranges::find(carried, relative) != carried.end();
    state.assetsDragged = several ? carried : std::vector{relative};
    state.assetsDraggedRoot = root;
    if (root == AssetRoot::kAssets && !isFolder) {
        ImGui::SetDragDropPayload(kAssetPayload, relative.data(), relative.size());
    } else {
        ImGui::SetDragDropPayload(kMovePayload, nullptr, 0);
    }
    ImGui::TextUnformatted((several ? std::format("{}  and {} more", label, carried.size() - 1) : label).c_str());
    ImGui::EndDragDropSource();
}

/// @return Whether the files dragged from the panel, if any are, can be dropped in @p folder of @p root.
bool takesDragged(const EditorState& state, AssetRoot root, const std::string& folder) {
    const ImGuiPayload* held = ImGui::GetDragDropPayload();
    return held != nullptr && (held->IsDataType(kAssetPayload) || held->IsDataType(kMovePayload)) &&
           root == state.assetsDraggedRoot &&
           std::ranges::any_of(state.assetsDragged,
                               [&folder](const std::string& path) { return canMoveAsset(path, folder); });
}

/// @brief What is dropped on the last item, which shows @p folder of @p root: files and folders of the panel are moved
/// there; a node of the Hierarchy is saved there as a capsule, at once under its name, or asking for another name when
/// a file has it.
void acceptDrop(EditorState& state, AssetRoot root, const std::string& folder) {
    const bool takes = takesDragged(state, root, folder);
    if ((root != AssetRoot::kAssets && !takes) || !ImGui::BeginDragDropTarget()) {
        return;
    }
    std::uint32_t node = 0;
    if (const ImGuiPayload* payload = ImGui::AcceptDragDropPayload(kNodePayload)) {
        std::memcpy(&node, payload->Data, sizeof(node));  // before the end of the target, which empties the payload
    }
    if (takes && (ImGui::AcceptDragDropPayload(kAssetPayload) != nullptr ||
                  ImGui::AcceptDragDropPayload(kMovePayload) != nullptr)) {
        state.assetsDroppedIn = folder;  // later: the panel is drawing the folders
    }
    ImGui::EndDragDropTarget();
    const capsule::Capsule* edited = editedCapsule(state);
    if (edited == nullptr) {
        return;
    }
    if (node == 0 || node >= edited->getNodes().size()) {
        return;
    }
    const std::string path = join(folder, std::next(edited->getNodes().begin(), node)->name + ".capsule");
    if (freeCapsulePath(state, folder, std::next(edited->getNodes().begin(), node)->name) == path) {
        static_cast<void>(saveAsCapsule(state, node, path));
    } else {
        askSaveCapsule(state, node, folder);
    }
}

/// @brief The menu of a folder of @p root: what can be made in it.
void folderMenu(EditorState& state, AssetRoot root, const std::string& folder) {
    if (root == AssetRoot::kAssets) {
        if (ImGui::MenuItem("New scene")) {
            request(state, root, AssetAction::kNewScene, folder, "level");
        }
        if (ImGui::MenuItem("New actor")) {
            request(state, root, AssetAction::kNewActor, folder, "actor");
        }
        if (ImGui::MenuItem("New material")) {
            request(state, root, AssetAction::kNewMaterial, folder, "material");
        }
    } else if (ImGui::MenuItem("New script")) {
        request(state, root, AssetAction::kNewScript, folder, "module");
    }
    if (ImGui::MenuItem("New folder")) {
        request(state, root, AssetAction::kNewFolder, folder, "folder");
    }
    ImGui::Separator();
    if (ImGui::MenuItem("New Behaviour")) {
        request(state, root, AssetAction::kNewBehaviour, folder, "Spinner");
    }
    if (ImGui::IsItemHovered()) {
        gui::tooltip("A script to attach to nodes, written in scripts/behaviours/ and opened in the text editor");
    }
}

/// @return The entries of @p folder but the hidden ones, folders first, by name.
std::vector<std::filesystem::directory_entry> listFolder(const std::filesystem::path& folder) {
    std::error_code error;
    std::vector<std::filesystem::directory_entry> entries;
    for (const auto& entry : std::filesystem::directory_iterator{folder, error}) {
        if (!entry.path().filename().string().starts_with('.')) {
            entries.push_back(entry);
        }
    }
    std::ranges::sort(entries, [](const auto& left, const auto& right) {
        if (left.is_directory() != right.is_directory()) {
            return left.is_directory();
        }
        return left.path().filename() < right.path().filename();
    });
    return entries;
}

/// @brief Opens the capsule file @p relative: a scene as the level; an actor, or any other capsule, alone (prefab
/// mode).
void openCapsule(EditorState& state, const std::string& relative) {
    if (std::filesystem::path{relative}.extension() == ".scene") {
        openScene(state, relative);
    } else {
        openPrefab(state, relative);
    }
}

/// @brief The menu of the file @p relative of @p root.
void fileMenu(EditorState& state, AssetRoot root, const std::string& relative, bool isCapsule) {
    const bool isScene = std::filesystem::path{relative}.extension() == ".scene";
    if (isCapsule && ImGui::MenuItem(isScene ? "Open" : "Open alone")) {
        openCapsule(state, relative);
    }
    if (ImGui::MenuItem("Open in text editor")) {
        openText(state, rootPath(state, root) / relative);
    }
    if (ImGui::MenuItem("Rename")) {
        request(state, root, AssetAction::kRename, relative, std::filesystem::path{relative}.stem().string());
    }
    if (ImGui::MenuItem("Delete")) {
        requestDelete(state, root, {relative});
    }
}

/// @return The color @p rgb (0xRRGGBB) as ImGui wants it.
ImU32 toImColor(std::uint32_t rgb) {
    constexpr float kByte = 255.0F;
    return ImGui::ColorConvertFloat4ToU32(ImVec4{static_cast<float>((rgb >> 16U) & 0xFFU) / kByte,
                                                 static_cast<float>((rgb >> 8U) & 0xFFU) / kByte,
                                                 static_cast<float>(rgb & 0xFFU) / kByte, 1.0F});
}

/// @brief Shows the folder @p relative of @p root in the content area, with nothing selected.
void enter(EditorState& state, AssetRoot root, const std::string& relative) {
    state.assetRoot = root;
    state.assetFolder = relative;
    state.assetSelection.clear();
}

/// @return The flags of a node of the folder tree.
// NOLINTBEGIN(bugprone-signed-bitwise): ImGui's flags are ints.
ImGuiTreeNodeFlags treeFlags(bool isLeaf, bool isShown, ImGuiTreeNodeFlags extra = 0) {
    ImGuiTreeNodeFlags flags = ImGuiTreeNodeFlags_SpanAvailWidth | ImGuiTreeNodeFlags_OpenOnArrow | extra;
    if (isLeaf) {
        flags |= ImGuiTreeNodeFlags_Leaf | ImGuiTreeNodeFlags_NoTreePushOnOpen;
    }
    if (isShown) {
        flags |= ImGuiTreeNodeFlags_Selected;
    }
    return flags;
}
// NOLINTEND(bugprone-signed-bitwise)

/// @brief The menu of the folder @p relative of @p root, named @p name, right-clicked.
void folderItemMenu(EditorState& state, AssetRoot root, const std::string& relative, const std::string& name) {
    folderMenu(state, root, relative);
    ImGui::Separator();
    if (ImGui::MenuItem("Rename")) {
        request(state, root, AssetAction::kRename, relative, name);
    }
    if (ImGui::MenuItem("Delete")) {
        requestDelete(state, root, {relative});
    }
}

/// @brief Draws the tree of the folders under @p folder of @p root (the files are in the content area), the one shown
/// selected.
// NOLINTNEXTLINE(misc-no-recursion): the depth is the depth of the game's folders.
void drawTree(EditorState& state, AssetRoot root, const std::filesystem::path& folder) {
    const bool browsed = root == state.assetRoot;
    for (const auto& entry : listFolder(folder)) {
        if (!entry.is_directory()) {
            continue;
        }
        const std::string relative = relativeOf(state, root, entry.path());
        const std::string name = entry.path().filename().string();
        const bool isShown = browsed && relative == state.assetFolder;
        const bool isLeaf =
            std::ranges::none_of(listFolder(entry.path()), [](const auto& child) { return child.is_directory(); });
        const bool onPath = browsed && state.assetFolder.starts_with(relative + "/");
        ImGui::PushID(relative.c_str());
        if (onPath) {
            ImGui::SetNextItemOpen(true, ImGuiCond_Once);
        }
        const std::string label = std::format("{}  {}", toUtf8(iconOf(AssetKind::kFolder, isShown)), name);
        ImGui::PushStyleColor(ImGuiCol_Text, ImGui::GetStyleColorVec4(ImGuiCol_Text));
        // NOLINTNEXTLINE(cppcoreguidelines-pro-type-vararg): a constant format.
        const bool open = ImGui::TreeNodeEx("##folder", treeFlags(isLeaf, isShown), "%s", label.c_str());
        ImGui::PopStyleColor();
        if (ImGui::IsItemClicked() && !ImGui::IsItemToggledOpen()) {
            enter(state, root, relative);
        }
        dragItem(state, root, relative, true, label);
        acceptDrop(state, root, relative);
        if (ImGui::BeginPopupContextItem()) {
            folderItemMenu(state, root, relative, name);
            ImGui::EndPopup();
        }
        if (open && !isLeaf) {
            drawTree(state, root, entry.path());
            ImGui::TreePop();
        }
        ImGui::PopID();
    }
}

/// @brief The folders on the way to the folder shown, as buttons that go back to them, and the icon size slider.
void drawPathBar(EditorState& state) {
    if (ImGui::SmallButton(toUtf8(U'\uf062').c_str()) && !state.assetFolder.empty()) {
        enter(state, state.assetRoot, std::filesystem::path{state.assetFolder}.parent_path().generic_string());
    }
    ImGui::SameLine();
    std::optional<std::string> target;
    bool first = true;
    const auto crumb = [&](const std::string& label, const std::string& path) {
        if (!first) {
            ImGui::SameLine(0.0F, 2.0F);
            ImGui::TextUnformatted(toUtf8(U'\uf054').c_str());
            ImGui::SameLine(0.0F, 2.0F);
        }
        first = false;
        ImGui::PushID(path.c_str());
        if (ImGui::SmallButton(label.c_str())) {
            target = path;
        }
        acceptDrop(state, state.assetRoot, path);
        ImGui::PopID();
    };
    crumb(rootName(state.assetRoot), "");
    std::string path;
    for (const auto& part : std::filesystem::path{state.assetFolder}) {
        path = join(path, part.string());
        crumb(part.string(), path);
    }
    if (target) {
        enter(state, state.assetRoot, *target);
    }
    constexpr float kSliderWidth = 90.0F;
    ImGui::SameLine();
    // From where the path ends, to the right edge of the column.
    ImGui::SetCursorPosX(ImGui::GetCursorPosX() + std::max(ImGui::GetContentRegionAvail().x - kSliderWidth, 0.0F));
    ImGui::SetNextItemWidth(kSliderWidth);
    ImGui::SliderFloat("##iconSize", &state.assetIconSize, kMinIcon, kMaxIcon, "");
}

/// @brief What a double-click on @p entry of @p root, of kind @p kind, does: enter a folder, open a capsule, an effect
/// in the Particles panel, a graph in the Animator panel, a script in the text editor.
void openItem(EditorState& state, AssetRoot root, const std::filesystem::directory_entry& entry, AssetKind kind) {
    const std::string relative = relativeOf(state, root, entry.path());
    const bool inAssets = root == AssetRoot::kAssets;
    if (entry.is_directory()) {
        enter(state, root, relative);
    } else if (inAssets && capsule::format::isCapsuleFile(relative)) {
        openCapsule(state, relative);
    } else if (inAssets && kind == AssetKind::kParticles) {
        openEffect(state, relative);
    } else if (inAssets && kind == AssetKind::kAnimGraph) {
        openAnimGraph(state, relative);
    } else if (isLuau(kind)) {
        openText(state, entry.path());
    }
}

/// @brief Draws the icon of @p kind in the middle of the square of @p side pixels at @p min, @p scale of its size.
void drawIcon(AssetKind kind, const ImVec2& min, float side, float scale) {
    ImFont* font = ImGui::GetFont();
    const std::string icon = toUtf8(iconOf(kind));
    const ImVec2 extent = font->CalcTextSizeA(side * scale, FLT_MAX, 0.0F, icon.c_str());
    ImGui::GetWindowDrawList()->AddText(font, side * scale,
                                        {min.x + ((side - extent.x) * 0.5F), min.y + ((side - extent.y) * 0.5F)},
                                        toImColor(colorOf(kind)), icon.c_str());
}

/// @brief Draws @p thumbnail in the square of @p side pixels at @p min, its proportions kept, and in the corner the
/// icon of @p kind, which still says what the file is.
void drawThumbnail(const preview::Thumbnails::Thumbnail& thumbnail, AssetKind kind, const ImVec2& min, float side) {
    constexpr ImU32 kBehind = IM_COL32(255, 255, 255, 10);  // so the edges of a transparent image are seen
    constexpr ImU32 kBadge = IM_COL32(20, 21, 24, 200);
    constexpr float kRounding = 4.0F;
    const float longest = static_cast<float>(std::max({thumbnail.size.x, thumbnail.size.y, 1U}));
    const ImVec2 half{static_cast<float>(thumbnail.size.x) / longest * side * 0.5F,
                      static_cast<float>(thumbnail.size.y) / longest * side * 0.5F};
    const ImVec2 middle{min.x + (side * 0.5F), min.y + (side * 0.5F)};
    ImDrawList* draw = ImGui::GetWindowDrawList();
    draw->AddRectFilled(min, {min.x + side, min.y + side}, kBehind, kRounding);
    draw->AddImage(ImTextureRef{gui::toImGuiTexture(thumbnail.texture)}, {middle.x - half.x, middle.y - half.y},
                   {middle.x + half.x, middle.y + half.y});
    const float badge = std::max(side * 0.26F, 14.0F);
    const ImVec2 corner{min.x + side - badge, min.y + side - badge};
    draw->AddRectFilled(corner, {min.x + side, min.y + side}, kBadge, kRounding);
    drawIcon(kind, corner, badge, kIconScale);
}

/// @brief The menu of the item drawn last, the file or the folder @p relative of @p root: a right-click opens it.
void itemMenu(EditorState& state, AssetRoot root, const std::string& relative, const std::string& name,
              AssetKind kind) {
    if (!ImGui::BeginPopupContextItem()) {
        return;
    }
    if (!state.assetSelection.contains(relative)) {
        state.assetSelection.selectOnly(relative);
    }
    if (const std::vector<std::string>& selected = state.assetSelection.getPaths(); selected.size() > 1) {
        if (ImGui::MenuItem(std::format("Delete {} items", selected.size()).c_str(), "Del")) {
            requestDelete(state, root, selected);
        }
    } else if (kind == AssetKind::kFolder) {
        if (ImGui::MenuItem("Open")) {
            enter(state, root, relative);
        }
        ImGui::Separator();
        folderItemMenu(state, root, relative, name);
    } else {
        const bool isCapsule = root == AssetRoot::kAssets && capsule::format::isCapsuleFile(relative);
        fileMenu(state, root, relative, isCapsule);
    }
    ImGui::EndPopup();
}

/// @return What a click does to the selection, with the keys held.
AssetSelection::Click clickOf(const ImGuiIO& io) {
    if (io.KeyShift) {
        return AssetSelection::Click::kExtend;
    }
    return io.KeyCtrl ? AssetSelection::Click::kToggle : AssetSelection::Click::kAlone;
}

/// @brief Draws one entry of the folder shown, whose paths are @p shown, as its picture, or its icon, with its name: a
/// click selects it, a double-click enters a folder, opens a capsule or a script, a drag carries an asset's path, a
/// right-click opens its menu.
void drawItem(EditorState& state, const std::filesystem::directory_entry& entry, const ImVec2& cell,
              const std::vector<std::string>& shown) {
    const AssetRoot root = state.assetRoot;
    const bool inAssets = root == AssetRoot::kAssets;
    const std::string relative = relativeOf(state, root, entry.path());
    const std::string name = entry.path().filename().string();
    const bool isFolder = entry.is_directory();
    const AssetKind kind = kindIn(state, root, relative, isFolder);
    const bool isCapsule = inAssets && !isFolder && capsule::format::isCapsuleFile(relative);
    const bool isOpen = isCapsule && state.getEdited() == capsule::CapsuleId::fromPath(relative);
    ImGui::PushID(relative.c_str());
    const bool released = ImGui::Selectable("##item", state.assetSelection.contains(relative) || isOpen,
                                            ImGuiSelectableFlags_AllowDoubleClick, cell);
    const ImVec2 min = ImGui::GetItemRectMin();
    const bool hasPicture = inAssets && !isFolder && preview::Thumbnails::hasPicture(kind);
    const preview::Thumbnails::Thumbnail* thumbnail = nullptr;
    // A scene is a place, not a thing: its icon says it better than a small picture of it. The Inspector has the
    // picture.
    if (hasPicture && kind != AssetKind::kScene && ImGui::IsItemVisible()) {
        std::error_code error;
        thumbnail = &state.thumbnails.find(relative, kind, entry.last_write_time(error));
    }
    const AssetSelection::Click click = clickOf(ImGui::GetIO());
    if (ImGui::IsItemClicked()) {
        static_cast<void>(state.assetSelection.press(shown, relative, click));
    }
    // On the release, and not at the end of a drag: a file dragged onto a field of the Inspector leaves it as it is.
    const bool single = ImGui::GetIO().MouseClickedLastCount[ImGuiMouseButton_Left] < 2;  // a double-click opens it
    if (released && single && click == AssetSelection::Click::kAlone && ImGui::GetDragDropPayload() == nullptr) {
        state.assetSelection.selectOnly(relative);  // it may have been one of several
        if (hasPicture) {
            state.inspectAsset(relative, kind);
        }
    }
    if (ImGui::IsItemHovered() && ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left)) {
        openItem(state, root, entry, kind);
    }
    if (ImGui::IsItemHovered() && !isFolder) {
        const std::string problem =
            thumbnail != nullptr && !thumbnail->error.empty() ? "\n" + thumbnail->error : std::string{};
        gui::tooltip(std::format("{}: {}/{}{}", labelOf(kind), rootName(root), relative, problem));
    }
    if (isFolder) {
        acceptDrop(state, root, relative);
    }
    dragItem(state, root, relative, isFolder, std::format("{}  {}", toUtf8(iconOf(kind)), relative),
             state.assetSelection.getPaths());
    itemMenu(state, root, relative, name, kind);

    const ImVec2 iconMin{min.x + ((cell.x - state.assetIconSize) * 0.5F), min.y + 4.0F};
    if (thumbnail != nullptr && thumbnail->texture != contract::renderer::TextureId{}) {
        drawThumbnail(*thumbnail, kind, iconMin, state.assetIconSize);
    } else {
        drawIcon(kind, iconMin, state.assetIconSize, kIconScale);
    }
    ImDrawList* draw = ImGui::GetWindowDrawList();
    const float labelY = min.y + state.assetIconSize + 6.0F;
    const std::string label = shownName(name, kind);
    const ImVec2 labelExtent = ImGui::CalcTextSize(label.c_str());
    const float labelX = labelExtent.x < cell.x - 4.0F ? min.x + ((cell.x - labelExtent.x) * 0.5F) : min.x + 2.0F;
    draw->PushClipRect({min.x + 2.0F, labelY}, {min.x + cell.x - 2.0F, labelY + ImGui::GetTextLineHeight()}, true);
    draw->AddText({labelX, labelY}, ImGui::GetColorU32(ImGuiCol_Text), label.c_str());
    draw->PopClipRect();
    ImGui::PopID();
}

/// @brief The keys of the panel on what is selected, once it is focused and no text is typed: F2 renames it, Delete or
/// Backspace deletes it, Ctrl+A selects everything in the folder, whose paths are @p shown.
void useAssetKeys(EditorState& state, const std::vector<std::string>& shown) {
    if (!ImGui::IsWindowFocused(ImGuiFocusedFlags_RootAndChildWindows) || ImGui::GetIO().WantTextInput ||
        ImGui::IsPopupOpen(nullptr, ImGuiPopupFlags_AnyPopup)) {
        return;
    }
    const std::vector<std::string>& selected = state.assetSelection.getPaths();
    if (ImGui::IsKeyChordPressed(ImGuiMod_Ctrl | ImGuiKey_A)) {
        state.assetSelection.selectAll(shown);
    } else if (ImGui::IsKeyPressed(ImGuiKey_F2, false) && selected.size() == 1) {
        const std::filesystem::path path{selected.front()};
        std::error_code error;
        const bool isFolder = std::filesystem::is_directory(rootPath(state, state.assetRoot) / path, error);
        request(state, state.assetRoot, AssetAction::kRename, selected.front(),
                (isFolder ? path.filename() : path.stem()).string());
    } else if (!selected.empty() &&
               (ImGui::IsKeyPressed(ImGuiKey_Delete, false) || ImGui::IsKeyPressed(ImGuiKey_Backspace, false))) {
        requestDelete(state, state.assetRoot, selected);
    }
}

/// @brief The content area: the files and folders of the folder shown, as a grid of icons.
void drawGrid(EditorState& state) {
    const std::filesystem::path folder = rootPath(state, state.assetRoot) / state.assetFolder;
    const std::vector<std::filesystem::directory_entry> entries = listFolder(folder);
    const ImVec2 cell{state.assetIconSize + 20.0F, state.assetIconSize + ImGui::GetTextLineHeight() + 14.0F};
    const float spacing = ImGui::GetStyle().ItemSpacing.x;
    const int columns =
        std::max(1, static_cast<int>((ImGui::GetContentRegionAvail().x + spacing) / (cell.x + spacing)));
    std::vector<std::string> shown;
    shown.reserve(entries.size());
    for (const auto& entry : entries) {
        shown.push_back(relativeOf(state, state.assetRoot, entry.path()));
    }
    state.assetSelection.keepOnly(shown);
    useAssetKeys(state, shown);
    int index = 0;
    for (const auto& entry : entries) {
        if (index % columns != 0) {
            ImGui::SameLine();
        }
        drawItem(state, entry, cell, shown);
        ++index;
    }
    if (entries.empty()) {
        gui::textDisabled("This folder is empty. Right-click to make something.");
    }
    // Clicking the empty space selects nothing; right-clicking it makes something in the folder.
    ImGui::SetCursorPos(ImVec2{0.0F, 0.0F});
    if (ImGui::BeginPopupContextWindow("##background",
                                       ImGuiPopupFlags_MouseButtonRight | ImGuiPopupFlags_NoOpenOverItems)) {
        folderMenu(state, state.assetRoot, state.assetFolder);
        ImGui::EndPopup();
    }
    if (ImGui::IsWindowHovered() && ImGui::IsMouseClicked(ImGuiMouseButton_Left) && !ImGui::IsAnyItemHovered() &&
        clickOf(ImGui::GetIO()) == AssetSelection::Click::kAlone) {
        state.assetSelection.clear();
    }
}

/// @brief The explorer: the folders in a narrow tree on the left, the folder shown as a grid of icons on the right.
void drawExplorer(EditorState& state) {
    std::error_code error;
    if (!std::filesystem::is_directory(rootPath(state, state.assetRoot) / state.assetFolder, error)) {
        enter(state, AssetRoot::kAssets, "");  // it was renamed or deleted
    }
    constexpr float kTreeWidth = 180.0F;
    // NOLINTBEGIN(bugprone-signed-bitwise): ImGui's flags are ints.
    constexpr ImGuiTableFlags kTableFlags =
        ImGuiTableFlags_Resizable | ImGuiTableFlags_BordersInnerV | ImGuiTableFlags_NoSavedSettings;
    // NOLINTEND(bugprone-signed-bitwise)
    if (!ImGui::BeginTable("##explorer", 2, kTableFlags)) {
        return;
    }
    ImGui::TableSetupColumn("##tree", ImGuiTableColumnFlags_WidthFixed, kTreeWidth);
    ImGui::TableSetupColumn("##content", ImGuiTableColumnFlags_WidthStretch);
    ImGui::TableNextRow();
    ImGui::TableSetColumnIndex(0);
    if (ImGui::BeginChild("##tree", ImVec2{0.0F, 0.0F})) {
        for (const AssetRoot root : {AssetRoot::kAssets, AssetRoot::kScripts}) {
            if (!std::filesystem::is_directory(rootPath(state, root), error)) {
                continue;  // a game with no scripts folder yet
            }
            const bool rootShown = state.assetRoot == root && state.assetFolder.empty();
            const std::string label =
                std::format("{}  {}", toUtf8(iconOf(AssetKind::kFolder, rootShown)), rootName(root));
            ImGui::PushID(rootName(root));
            // NOLINTNEXTLINE(cppcoreguidelines-pro-type-vararg): a constant format.
            if (ImGui::TreeNodeEx("##root", treeFlags(false, rootShown, ImGuiTreeNodeFlags_DefaultOpen), "%s",
                                  label.c_str())) {
                if (ImGui::IsItemClicked() && !ImGui::IsItemToggledOpen()) {
                    enter(state, root, "");
                }
                acceptDrop(state, root, "");
                if (ImGui::BeginPopupContextItem()) {
                    folderMenu(state, root, "");
                    ImGui::EndPopup();
                }
                drawTree(state, root, rootPath(state, root));
                ImGui::TreePop();
            } else if (ImGui::IsItemClicked() && !ImGui::IsItemToggledOpen()) {
                enter(state, root, "");
            }
            ImGui::PopID();
        }
    }
    ImGui::EndChild();
    ImGui::TableSetColumnIndex(1);
    drawPathBar(state);
    ImGui::Separator();
    if (ImGui::BeginChild("##items", ImVec2{0.0F, 0.0F})) {
        drawGrid(state);
    }
    ImGui::EndChild();
    acceptDrop(state, state.assetRoot, state.assetFolder);  // anywhere in the content but on a folder of it
    ImGui::EndTable();
}

/// @brief Writes the module @p text in the folder of `scripts/` the popup is on, and opens it.
void newScript(EditorState& state, const std::filesystem::path& base, const std::string& text) {
    const std::string path = join(state.assetTarget, text.ends_with(".luau") ? text : text + ".luau");
    if (std::filesystem::exists(base / path)) {
        state.refuse(std::format("scripts/{} exists already", path));
        return;
    }
    std::error_code error;
    std::filesystem::create_directories((base / path).parent_path(), error);
    std::ofstream{base / path} << std::format(
        "-- scripts/{}: a module. Another file runs it with require(\"@scripts/{}\").\n\nlocal Module = {{}}\n\n"
        "return Module\n",
        path, std::filesystem::path{path}.replace_extension().generic_string());
    openText(state, base / path);
}

/// @brief Writes the material @p text in the folder of the assets the popup is on, and inspects it.
void newMaterial(EditorState& state, const std::string& text) {
    const std::string_view extension = plugins::shader::kMaterialExtension;
    const std::string path = join(state.assetTarget, text.ends_with(extension) ? text : text + std::string{extension});
    if (std::filesystem::exists(state.assets / path)) {
        state.refuse(std::format("{} exists already", path));
        return;
    }
    std::ofstream{state.assets / path}
        << plugins::shader::MaterialFile{.shader = std::string{plugins::shader::kDefaultModelShader}}.write();
    state.inspectAsset(path, AssetKind::kMaterial);
}

/// @brief Writes the Behaviour @p text in `scripts/behaviours/`, and opens it.
void newBehaviour(EditorState& state, const std::string& text) {
    std::filesystem::path file;
    if (std::string failure = behaviour::createBehaviour(behaviour::behavioursFolder(state.assets), text, file);
        !failure.empty()) {
        state.refuse(std::move(failure));
        return;
    }
    const std::string name = file.stem().string();
    state.status = std::format("Wrote scripts/behaviours/{}.luau: game.{} is in Add component once the game reloads it",
                               name, name);
    if (!shell::openInTextEditor(state.textEditor, file)) {
        state.refuse(std::format("Wrote {}, but could not run '{}'", file.generic_string(), state.textEditor));
    }
}

/// @brief Writes the scene or actor @p text in the folder of the assets the popup is on, and opens it.
void newCapsule(EditorState& state, const std::string& text) {
    const std::string_view extension = state.assetAction == AssetAction::kNewScene ? ".scene" : ".actor";
    const std::string path = join(state.assetTarget, text.ends_with(extension) ? text : text + std::string{extension});
    if (const auto failure = scene::createCapsuleFile(*state.world, state.assets, path, state.sceneCamera.mode)) {
        state.refuse(*failure);
        return;
    }
    if (state.assetAction == AssetAction::kNewScene) {
        openScene(state, path);
    } else {
        openPrefab(state, path);  // in a tab of its own: the scene stays open
    }
}

/// @brief Does what the popup asked for, once confirmed.
void runAction(EditorState& state) {
    std::error_code error;
    const std::string text{state.assetName.data()};
    const std::filesystem::path& base = rootPath(state, state.assetActionRoot);
    switch (state.assetAction) {
        case AssetAction::kNewScene:
        case AssetAction::kNewActor:
            newCapsule(state, text);
            return;
        case AssetAction::kNewFolder:
            std::filesystem::create_directories(base / join(state.assetTarget, text), error);
            break;
        case AssetAction::kNewScript:
            newScript(state, base, text);
            return;
        case AssetAction::kNewMaterial:
            newMaterial(state, text);
            return;
        case AssetAction::kNewBehaviour:
            newBehaviour(state, text);
            return;
        case AssetAction::kRename:
            static_cast<void>(renameAsset(state, state.assetActionRoot, state.assetTarget, text));
            return;
        case AssetAction::kDelete:
            static_cast<void>(deleteAssets(state, state.assetActionRoot, state.assetDoomed));
            return;
        case AssetAction::kNone:
            return;
    }
    state.status.clear();
    if (error) {
        state.refuse(std::format("'{}': {}", state.assetTarget, error.message()));
    }
}

/// @return What the popup asks to type for its action.
std::string nameLabel(const EditorState& state) {
    const AssetAction action = state.assetAction;
    if (action == AssetAction::kRename) {
        const std::filesystem::path target = rootPath(state, state.assetActionRoot) / state.assetTarget;
        std::error_code error;
        const std::string extension = target.extension().string();
        return extension.empty() || std::filesystem::is_directory(target, error)
                   ? "New name"
                   : std::format("New name (it stays a {} file)", extension);
    }
    if (action == AssetAction::kNewScript) {
        return "Name (a module, in this folder of scripts/)";
    }
    return action == AssetAction::kNewBehaviour ? "Name (game.<Name>, in scripts/behaviours/)" : "Name";
}

/// @brief What the popup asks to delete: the one, or how many there are and the first of them.
void drawDoomed(const EditorState& state) {
    constexpr std::size_t kListed = 8;
    const std::vector<std::string>& doomed = state.assetDoomed;
    if (doomed.size() == 1) {
        ImGui::TextUnformatted(std::format("Delete '{}'? This cannot be undone.", doomed.front()).c_str());
        return;
    }
    ImGui::TextUnformatted(std::format("Delete these {} items? This cannot be undone.", doomed.size()).c_str());
    for (const std::string& path : std::span{doomed}.first(std::min(doomed.size(), kListed))) {
        gui::textDisabled(path);
    }
    if (doomed.size() > kListed) {
        gui::textDisabled(std::format("and {} more", doomed.size() - kListed));
    }
}

/// @brief The popup of the panel's action: a name to type, or a deletion to confirm.
void drawPopup(EditorState& state) {
    if (state.openAssetPopup) {
        ImGui::OpenPopup(kPopup);
        state.openAssetPopup = false;
    }
    if (!ImGui::BeginPopupModal(kPopup, nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
        return;
    }
    bool confirmed = false;
    if (state.assetAction == AssetAction::kDelete) {
        drawDoomed(state);
    } else {
        ImGui::TextUnformatted(nameLabel(state).c_str());
        if (ImGui::IsWindowAppearing()) {
            ImGui::SetKeyboardFocusHere();
        }
        confirmed = ImGui::InputText("##name", state.assetName.data(), state.assetName.size(),
                                     ImGuiInputTextFlags_EnterReturnsTrue);
    }
    confirmed = ImGui::Button("OK") || confirmed;
    ImGui::SameLine();
    if (ImGui::Button("Cancel")) {
        state.assetAction = AssetAction::kNone;
        ImGui::CloseCurrentPopup();
    }
    if (confirmed && (state.assetAction == AssetAction::kDelete || state.assetName.front() != '\0')) {
        runAction(state);
        state.assetAction = AssetAction::kNone;
        ImGui::CloseCurrentPopup();
    }
    ImGui::EndPopup();
}

/// @return The capsule files the file or folder @p relative of the assets is or holds.
std::vector<std::string> capsulesIn(const EditorState& state, const std::string& relative) {
    std::vector<std::string> found;
    if (capsule::format::isCapsuleFile(relative)) {
        found.push_back(relative);
    }
    std::error_code error;
    for (const auto& entry : std::filesystem::recursive_directory_iterator{state.assets / relative, error}) {
        if (std::string path = relativeOf(state, AssetRoot::kAssets, entry.path());
            capsule::format::isCapsuleFile(path)) {
            found.push_back(std::move(path));
        }
    }
    return found;
}
}  // namespace

std::size_t deleteAssets(EditorState& state, AssetRoot root, const std::vector<std::string>& paths) {
    state.status.clear();
    std::size_t done = 0;
    std::string failure;
    for (const std::string& path : paths) {
        const std::vector<std::string> capsules =
            root == AssetRoot::kAssets ? capsulesIn(state, path) : std::vector<std::string>{};
        std::error_code error;
        std::filesystem::remove_all(rootPath(state, root) / path, error);
        if (error) {
            failure = failure.empty() ? std::format("'{}': {}", path, error.message()) : std::move(failure);
            continue;
        }
        for (const std::string& one : capsules) {
            forget(state, capsule::CapsuleId::fromPath(one));
        }
        ++done;
    }
    if (!failure.empty()) {
        state.refuse(std::move(failure));
    }
    return done;
}

void openScene(EditorState& state, const std::string& path) {
    if (state.play.isPlaying()) {
        state.refuse("Stop the game before opening a scene");
        return;
    }
    if (!ensureLoaded(state, path)) {
        return;
    }
    closePrefab(state);
    const capsule::CapsuleId id = capsule::CapsuleId::fromPath(path);
    if (const auto error = scene::open(*state.world, id)) {
        state.refuse(*error);
        return;
    }
    state.scene = id;
    state.selectedNode = 0;
    state.inspectNoAsset();
    state.status = std::format("Editing {}", path);
}

void openPrefab(EditorState& state, const std::string& path) {
    if (state.play.isPlaying()) {
        state.refuse("Stop the game before opening a capsule");
        return;
    }
    if (!ensureLoaded(state, path)) {
        return;
    }
    const capsule::CapsuleId id = capsule::CapsuleId::fromPath(path);
    const bool known = std::ranges::find(state.actors, id) != state.actors.end();
    if (!state.prefab || state.prefab->capsule != id) {
        if (state.prefab) {
            scene::endIsolation(*state.world, *state.prefab);
            state.prefab.reset();
        }
        std::string error;
        auto isolation = scene::isolate(*state.world, id, error);
        if (!isolation) {
            state.refuse(error);
            if (known) {
                std::erase(state.actors, id);
            }
            return;
        }
        state.prefab = *isolation;
        state.selectedNode = 0;
    }
    if (!known) {
        state.actors.push_back(id);
    }
    state.focusActor = id;
    state.dockActor = !known;
    state.inspectNoAsset();
    state.status = std::format("Editing {} alone", path);
}

void closeActor(EditorState& state, capsule::CapsuleId id) {
    std::erase(state.actors, id);
    state.actorViews.erase(id);
    if (state.focusActor == id) {
        state.focusActor.reset();
    }
    if (state.prefab && state.prefab->capsule == id) {
        editScene(state);
    }
}

void editScene(EditorState& state) {
    if (!state.prefab) {
        return;
    }
    scene::endIsolation(*state.world, *state.prefab);
    state.prefab.reset();
    state.selectedNode = state.scene ? std::optional<std::uint32_t>{0} : std::nullopt;
    const auto* capsules = std::as_const(*state.world).getResources().get<capsule::Capsules>();
    const auto* scene = state.scene && capsules != nullptr ? capsules->find(*state.scene) : nullptr;
    if (scene != nullptr) {
        state.status = std::format("Editing {}", scene->getPath());
    }
}

void closePrefab(EditorState& state) {
    state.actors.clear();
    state.actorViews.clear();
    state.focusActor.reset();
    editScene(state);
}

void drawAssetsPanel(EditorState& state) {
    if (!state.showAssets) {
        return;
    }
    if (ImGui::Begin("Assets", &state.showAssets)) {
        if (state.assets.empty()) {
            ImGui::TextUnformatted("The game has no assets folder.");
        } else {
            drawExplorer(state);
        }
        if (const auto folder = std::exchange(state.assetsDroppedIn, std::nullopt)) {
            static_cast<void>(moveAssets(state, state.assetsDraggedRoot, state.assetsDragged, *folder));
        }
        drawPopup(state);
    }
    ImGui::End();
}

}  // namespace aylo::editor::panels
