/*
** EPITECH PROJECT, 2026
** aylo
** File description:
** ToolbarPanel
*/

#include <imgui.h>

#include <algorithm>
#include <array>
#include <cstdint>
#include <format>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "Panels.hpp"
#include "SceneActions.hpp"
#include "aylo/contract/platform/IPlatform.hpp"
#include "aylo/ecs/app/App.hpp"
#include "aylo/ecs/resource/Resources.hpp"
#include "aylo/ecs/schedule/Schedules.hpp"
#include "aylo/ecs/world/World.hpp"
#include "editor/EditorState.hpp"
#include "editor/gui/Shortcut.hpp"
#include "editor/gui/Text.hpp"
#include "editor/gui/Theme.hpp"
#include "editor/play/OnlinePlay.hpp"
#include "editor/scene/ObjectTemplates.hpp"
#include "editor/scene/SceneEdit.hpp"
#include "plugins/capsule/Capsules.hpp"

namespace aylo::editor::panels {

namespace {
constexpr float kModeWidth = 130.0F;  ///< Width of the Standalone / Online choice, in pixels.
constexpr float kMenuGap = 4.0F;      ///< Space between a menu button and its popup, in pixels.

// Nerd Font icons (Font Awesome, UTF-8 bytes of U+F04B, U+F04C, U+F04D, U+F051), spelled out so the file does not
// depend on the compiler's source charset.
constexpr const char* kPlayIcon = "\xEF\x81\x8B";
constexpr const char* kPauseIcon = "\xEF\x81\x8C";
constexpr const char* kStopIcon = "\xEF\x81\x8D";
constexpr const char* kStepIcon = "\xEF\x81\x91";

/// @return @p label with @p icon in front of it.
std::string withIcon(const char* icon, const std::string& label) { return std::string{icon} + "  " + label; }

/// @brief Writes the scene being edited to its file.
void saveScene(EditorState& state) {
    const auto edited = state.getEdited();
    if (!edited || state.assets.empty()) {
        return;
    }
    if (const auto error = scene::save(*state.world, *edited, state.assets)) {
        state.refuse(*error);
        return;
    }
    state.markEditedSaved();
    const auto* capsules = state.world->getResources().get<plugins::capsule::Capsules>();
    const auto* saved = capsules != nullptr ? capsules->find(*edited) : nullptr;
    state.status = saved != nullptr ? std::format("Saved {}", saved->getPath()) : std::string{"Saved"};
}

/// @brief Save: the material the Inspector shows if it changed, else the scene.
void saveShown(EditorState& state) {
    if (!state.inspectedMaterial.empty() && state.materialUnsaved) {
        saveMaterial(state);
        return;
    }
    saveScene(state);
}

/// @brief The choice between playing standalone (both sides in the editor's world) and online (a client of the server).
void drawModeSelector(const EditorState& state) {
    play::OnlinePlay& online = state.session->online;
    const bool isOnline = online.mode() == play::PlayMode::kOnline;
    ImGui::BeginDisabled(state.play.isPlaying() || online.stage() != play::OnlineStage::kIdle);
    ImGui::SetNextItemWidth(kModeWidth);
    if (ImGui::BeginCombo("##playMode", isOnline ? "Online" : "Standalone")) {
        if (ImGui::Selectable("Standalone", !isOnline)) {
            online.setMode(play::PlayMode::kStandalone);
        }
        if (ImGui::Selectable("Online", isOnline)) {
            online.setMode(play::PlayMode::kOnline);
        }
        ImGui::EndCombo();
    }
    ImGui::EndDisabled();
    if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled)) {
        gui::tooltip(isOnline ? "Play starts the server (Server panel) and joins it as a client"
                              : "Play runs both sides of the game in the editor's world");
    }
}

/// @brief Play in online mode: remembers the scene, starts the server if needed, and waits for it.
void playOnline(EditorState& state) {
    const auto* capsules = state.world->getResources().get<plugins::capsule::Capsules>();
    const auto* open = state.scene && capsules != nullptr ? capsules->find(*state.scene) : nullptr;
    state.session->reopenScene = open != nullptr ? std::string{open->getPath()} : std::string{};
    const auto started = state.session->online.begin(*state.supervisor, serverOptionsOf(state));
    if (started) {
        state.status = "Starting the server...";
    } else {
        state.refuse(started.error());
    }
}

/// @brief The buttons that play, pause, step and stop the game.
void drawPlayButtons(EditorState& state) {
    ecs::App& app = *state.app;
    play::OnlinePlay& online = state.session->online;
    if (online.stage() == play::OnlineStage::kStartingServer) {
        ImGui::AlignTextToFramePadding();
        gui::textTone("Starting server...", gui::Tone::kWarning);
        ImGui::SameLine();
        if (gui::toneButton("Cancel", gui::Tone::kDanger)) {
            online.end();
            state.status = "Cancelled";
        }
        return;
    }
    if (!state.play.isPlaying()) {
        if (gui::toneButton(withIcon(kPlayIcon, "Play"), gui::Tone::kSuccess)) {
            static_cast<void>(saveChangedGraphs(state));  // a server reads the files
            closePrefab(state);                           // the game plays its scene, not a capsule shown alone
            if (online.mode() == play::PlayMode::kOnline) {
                playOnline(state);
                return;
            }
            state.play.play(app);
            state.selected = {};
            state.status = "Playing";
            state.showGameInFront();
        }
        return;
    }
    const bool paused = app.getSchedules().isPaused();
    if (gui::toneButton(paused ? withIcon(kPlayIcon, "Resume") : withIcon(kPauseIcon, "Pause"),
                        paused ? gui::Tone::kSuccess : gui::Tone::kWarning)) {
        state.play.togglePause(app);
    }
    ImGui::SameLine();
    ImGui::BeginDisabled(!paused);
    if (gui::toneButton(withIcon(kStepIcon, "Step"), gui::Tone::kInfo)) {
        state.play.step(app);
    }
    ImGui::EndDisabled();
    ImGui::SameLine();
    if (gui::toneButton(withIcon(kStopIcon, "Stop"), gui::Tone::kDanger)) {
        if (online.isActive()) {
            online.end();  // rebuilds the editor standalone; the server keeps running
            state.status = "Stopping: back to the scene";
            return;
        }
        const auto error = state.play.stop(app, state.scene);
        state.selected = {};
        state.status = error ? *error : std::string{"Stopped: back to the scene"};
    }
}

/// @brief The items of the View menu: which panels are shown, and the layout.
void drawViewMenuItems(EditorState& state) {
    ImGui::MenuItem("Game", nullptr, &state.showGame);
    ImGui::MenuItem("Scene", nullptr, &state.showScene);
    ImGui::MenuItem("Hierarchy", nullptr, &state.showHierarchy);
    ImGui::MenuItem("Inspector", nullptr, &state.showInspector);
    ImGui::MenuItem("Assets", nullptr, &state.showAssets);
    ImGui::MenuItem("Behaviours", nullptr, &state.showBehaviours);
    ImGui::MenuItem("Stats", nullptr, &state.showStats);
    ImGui::MenuItem("Particles", nullptr, &state.showParticles);
    ImGui::MenuItem("Animation", nullptr, &state.showAnimation);
    ImGui::MenuItem("Animator", nullptr, &state.showAnimator);
    ImGui::MenuItem("Console", nullptr, &state.showConsole);
    ImGui::MenuItem("Plugins", nullptr, &state.showPlugins);
    ImGui::MenuItem("Server", nullptr, &state.showServer);
    ImGui::Separator();
    if (ImGui::MenuItem("Reset layout")) {
        state.resetLayout = true;
        state.showGame = state.showScene = state.showHierarchy = state.showInspector = state.showAssets =
            state.showStats = true;
        state.showParticles = state.showConsole = state.showPlugins = state.showServer = state.showBehaviours = true;
        state.showAnimation = state.showAnimator = true;
    }
}

/// @brief The items of the File menu.
void drawFileMenuItems(EditorState& state, contract::platform::IPlatform& platform) {
    const bool canOpen = !state.play.isPlaying() && !state.assets.empty();
    if (ImGui::MenuItem("New scene...", nullptr, false, canOpen)) {
        askNewScene(state);
    }
    if (ImGui::MenuItem("Open scene...", nullptr, false, canOpen)) {
        askOpenScene(state);
    }
    ImGui::Separator();
    if (ImGui::MenuItem("Save", gui::shortcutText("S").c_str(), false,
                        state.getEdited().has_value() || state.materialUnsaved)) {
        saveShown(state);
    }
    ImGui::Separator();
    if (ImGui::MenuItem("Project settings...", nullptr, false, !state.assets.empty())) {
        state.session->projectPanel.isOpen = true;
    }
    if (ImGui::MenuItem("Export...", nullptr, false, state.session && state.session->exporter)) {
        state.showExport = true;
    }
    ImGui::Separator();
    if (ImGui::MenuItem("Quit")) {
        platform.close();
    }
}

/// @brief The items of the Edit menu: undo and redo, named after the step they take back, duplicate and delete.
void drawEditMenuItems(EditorState& state) {
    const auto edited = state.getEdited();
    const bool editing = edited && !state.play.isPlaying();
    const std::optional<std::string> undo = nextEditText(state, false);
    if (ImGui::MenuItem(undo.value_or("Undo").c_str(), gui::shortcutText("Z").c_str(), false, undo.has_value())) {
        undoEdit(state);
    }
    const std::optional<std::string> redo = nextEditText(state, true);
    if (ImGui::MenuItem(redo.value_or("Redo").c_str(), gui::shortcutText("Shift+Z").c_str(), false, redo.has_value())) {
        redoEdit(state);
    }
    ImGui::Separator();
    const std::vector<std::uint32_t> selected = editing ? state.getSelectedNodes() : std::vector<std::uint32_t>{};
    const bool anyNode = std::ranges::any_of(selected, [](std::uint32_t node) { return node != 0; });
    if (ImGui::MenuItem("Cut", gui::shortcutText("X").c_str(), false, anyNode)) {
        cutSelection(state);
    }
    if (ImGui::MenuItem("Copy", gui::shortcutText("C").c_str(), false, anyNode)) {
        static_cast<void>(copySelection(state));
    }
    if (ImGui::MenuItem("Paste", gui::shortcutText("V").c_str(), false, editing && state.copied)) {
        pasteCopied(state);
    }
    if (ImGui::MenuItem("Rename", "F2", false, anyNode)) {
        startRename(state);
        state.showHierarchy = true;
    }
    if (ImGui::MenuItem("Duplicate", gui::shortcutText("D").c_str(), false, anyNode)) {
        duplicateSelection(state);
    }
    if (ImGui::MenuItem("Delete", "Delete", false, anyNode)) {
        deleteSelection(state);
    }
}

/// @brief The items of the Create menu: what the Hierarchy's right-click makes, under the node selected.
void drawCreateMenuItems(EditorState& state) {
    if (editedCapsule(state) == nullptr) {
        gui::textDisabled(state.play.isPlaying() ? "Stop the game to change the scene" : "Open a scene first");
        return;
    }
    const std::uint32_t parent = state.selectedNode.value_or(0);
    if (ImGui::MenuItem("Empty")) {
        createEmpty(state, parent);
    }
    if (const scene::ObjectTemplate* object = createObjectItems(state)) {
        createObject(state, *object, parent);
    }
}

/// @brief The popups of the toolbar's menus, for drawMenu() to know if another is open.
constexpr std::array<const char*, 4> kMenus{"##fileMenu", "##editMenu", "##createMenu", "##viewMenu"};

/// @brief A menu of the toolbar: a flat button that opens a popup of items under it. While another menu is open,
/// hovering this one opens it instead, as in a menu bar.
template <typename Items>
void drawMenu(const char* label, const char* popup, Items items) {
    const bool otherOpen = std::ranges::any_of(
        kMenus, [popup](const char* menu) { return std::string_view{menu} != popup && ImGui::IsPopupOpen(menu); });
    if (gui::flatButton(label) || (ImGui::IsItemHovered() && otherOpen)) {
        ImGui::OpenPopup(popup);
    }
    ImGui::SetNextWindowPos(ImVec2{ImGui::GetItemRectMin().x, ImGui::GetItemRectMax().y + kMenuGap});
    if (ImGui::BeginPopup(popup)) {
        items();
        ImGui::EndPopup();
    }
}

/// @return What the bar says about the run: playing, paused, online, or the scene's edit state.
std::string modeText(const EditorState& state) {
    if (!state.play.isPlaying()) {
        const char* mode = state.prefab ? "Editing alone" : "Editing";
        return state.isEditedUnsaved() ? std::format("{} (not saved)", mode) : std::string{mode};
    }
    const bool paused = state.app->getSchedules().isPaused();
    if (state.session->online.isActive()) {
        return paused ? "Online (paused)" : "Online";
    }
    return paused ? "Paused" : "Playing";
}

/// @return The color of the mode chip: what the editor is doing, at a glance.
gui::Tone modeTone(const EditorState& state) {
    if (!state.play.isPlaying()) {
        return state.isEditedUnsaved() ? gui::Tone::kWarning : gui::Tone::kInfo;
    }
    if (state.app->getSchedules().isPaused()) {
        return gui::Tone::kWarning;
    }
    return state.session->online.isActive() ? gui::Tone::kOnline : gui::Tone::kSuccess;
}

/// @brief The mode chip and the messages: what the editor is doing.
void drawStatus(const EditorState& state) {
    gui::chip(modeText(state), modeTone(state));
    if (const std::string& problem = state.session->online.message(); !problem.empty()) {
        ImGui::SameLine();
        ImGui::AlignTextToFramePadding();
        gui::textTone(problem, gui::Tone::kDanger);
    }
    if (!state.status.empty()) {
        ImGui::SameLine();
        ImGui::AlignTextToFramePadding();
        gui::textDisabled(state.status);
    }
}

/// @brief The toolbar's row: the menus on the left, the status in the center, the play controls on the right.
void drawToolbarItems(EditorState& state, contract::platform::IPlatform& platform) {
    gui::beginToolbarGroup("menus", 0.0F);
    drawMenu("File", "##fileMenu", [&] { drawFileMenuItems(state, platform); });
    ImGui::SameLine();
    drawMenu("Edit", "##editMenu", [&] { drawEditMenuItems(state); });
    ImGui::SameLine();
    drawMenu("Create", "##createMenu", [&] { drawCreateMenuItems(state); });
    ImGui::SameLine();
    drawMenu("View", "##viewMenu", [&] { drawViewMenuItems(state); });
    gui::endToolbarGroup();

    gui::beginToolbarGroup("status", 0.5F);
    drawStatus(state);
    gui::endToolbarGroup();

    gui::beginToolbarGroup("play", 1.0F);
    drawModeSelector(state);
    ImGui::SameLine();
    drawPlayButtons(state);
    gui::endToolbarGroup();
}

}  // namespace

void drawToolbar(EditorState& state, contract::platform::IPlatform& platform) {
    if (ImGui::Shortcut(ImGuiMod_Ctrl | ImGuiKey_S, ImGuiInputFlags_RouteGlobal)) {
        saveShown(state);
    }
    // A text field being typed in keeps Ctrl+Z (Cmd+Z on macOS) for its own text.
    const bool typing = ImGui::GetIO().WantTextInput;
    if (ImGui::Shortcut(ImGuiMod_Ctrl | ImGuiKey_Z, ImGuiInputFlags_RouteGlobal) && !typing) {
        undoEdit(state);
    }
    const bool redo = ImGui::Shortcut(ImGuiMod_Ctrl | ImGuiMod_Shift | ImGuiKey_Z, ImGuiInputFlags_RouteGlobal) ||
                      ImGui::Shortcut(ImGuiMod_Ctrl | ImGuiKey_Y, ImGuiInputFlags_RouteGlobal);
    if (redo && !typing) {
        redoEdit(state);
    }
    if (ImGui::Shortcut(ImGuiMod_Ctrl | ImGuiKey_D, ImGuiInputFlags_RouteGlobal) && !typing) {
        duplicateSelection(state);
    }
    if (gui::beginToolbar("##toolbar")) {
        drawToolbarItems(state, platform);
    }
    gui::endToolbar();
}

}  // namespace aylo::editor::panels
