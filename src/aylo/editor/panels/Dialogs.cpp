/*
** EPITECH PROJECT, 2026
** aylo
** File description:
** Dialogs
*/

#include <imgui.h>

#include <algorithm>
#include <array>
#include <cstdint>
#include <filesystem>
#include <iterator>
#include <optional>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>
#include <vector>

#include "Notice.hpp"
#include "Panels.hpp"
#include "SceneActions.hpp"
#include "editor/EditorState.hpp"
#include "editor/gui/Text.hpp"
#include "editor/scene/SceneEdit.hpp"
#include "plugins/capsule/Capsule.hpp"
#include "plugins/capsule/format/CapsuleText.hpp"

namespace aylo::editor::panels {

namespace {
constexpr const char* kPopup = "###dialog";
constexpr float kFieldWidth = 320.0F;  ///< In pixels.

/// @return The title of @p dialog, its ImGui id after it.
const char* titleOf(Dialog dialog) {
    switch (dialog) {
        case Dialog::kSaveCapsule:
            return "Save as capsule###dialog";
        case Dialog::kNewScene:
            return "New scene###dialog";
        default:
            return "Open a scene###dialog";
    }
}

/// @brief Puts @p text in the dialog's field.
void setText(EditorState& state, const std::string& text) {
    state.dialogText.fill('\0');
    std::ranges::copy(text.substr(0, state.dialogText.size() - 1), state.dialogText.begin());
}

/// @brief Asks @p dialog, its field starting with @p text.
void ask(EditorState& state, Dialog dialog, const std::string& text) {
    state.dialog = dialog;
    setText(state, text);
    state.openDialog = true;
}

/// @return The `.scene` files of the folder @p assets, by path in it.
std::vector<std::string> listScenes(const std::filesystem::path& assets) {
    std::vector<std::string> scenes;
    std::error_code error;
    for (std::filesystem::recursive_directory_iterator entry{assets, error}, end; !error && entry != end;
         entry.increment(error)) {
        if (entry->path().extension() == ".scene") {
            scenes.push_back(entry->path().lexically_relative(assets).generic_string());
        }
    }
    std::ranges::sort(scenes);
    return scenes;
}

/// @return @p path with @p extension, unless it has a capsule file's.
std::string withExtension(const std::string& path, const char* extension) {
    return plugins::capsule::format::isCapsuleFile(path) ? path : path + extension;
}

/// @brief The text field of the dialog, and its button named @p action.
/// @return Whether the user confirmed.
bool confirmField(EditorState& state, const char* label, const char* action) {
    ImGui::TextUnformatted(label);
    if (ImGui::IsWindowAppearing()) {
        ImGui::SetKeyboardFocusHere();
    }
    ImGui::SetNextItemWidth(kFieldWidth);
    const bool entered = ImGui::InputText("##path", state.dialogText.data(), state.dialogText.size(),
                                          ImGuiInputTextFlags_EnterReturnsTrue);
    const std::string typed{state.dialogText.data()};
    const std::string path = withExtension(typed, state.dialog == Dialog::kNewScene ? ".scene" : ".capsule");
    std::error_code error;
    const bool exists = !typed.empty() && std::filesystem::exists(state.assets / path, error);
    const bool replaces = exists && state.dialog == Dialog::kSaveCapsule;
    if (replaces) {
        gui::textDisabled("This file exists: it will be replaced, and so will its instances.");
    } else {
        gui::textDisabled(exists ? "This file exists already: pick another name." : "In the assets folder: " + path);
    }
    const bool usable = !typed.empty() && (!exists || replaces);
    ImGui::BeginDisabled(!usable);
    const bool pressed = ImGui::Button(replaces ? "Replace" : action);
    ImGui::EndDisabled();
    ImGui::SameLine();
    if (!usable || (!entered && !pressed)) {
        return false;
    }
    setText(state, path);
    return true;
}

/// @brief The scenes of the assets, to click.
/// @return Whether one was picked.
bool pickScene(EditorState& state) {
    const std::vector<std::string> scenes = listScenes(state.assets);
    if (scenes.empty()) {
        gui::textDisabled("The assets have no .scene file yet.");
    }
    for (const std::string& path : scenes) {
        if (ImGui::Selectable(path.c_str(), false, ImGuiSelectableFlags_NoAutoClosePopups, {kFieldWidth, 0.0F})) {
            openScene(state, path);
            return true;
        }
    }
    return false;
}
}  // namespace

void askSaveCapsule(EditorState& state, std::uint32_t node, const std::string& folder) {
    const plugins::capsule::Capsule* edited = editedCapsule(state);
    if (edited == nullptr || node == 0 || node >= edited->getNodes().size()) {
        return;
    }
    state.dialogNode = node;
    ask(state, Dialog::kSaveCapsule, freeCapsulePath(state, folder, std::next(edited->getNodes().begin(), node)->name));
}

void askNewScene(EditorState& state) {
    std::error_code error;
    const bool hasMain = std::filesystem::exists(state.assets / "scenes" / "main.scene", error);
    ask(state, Dialog::kNewScene, hasMain ? "scenes/level" : "scenes/main");
}

void askOpenScene(EditorState& state) { ask(state, Dialog::kOpenScene, {}); }

void offerScene(EditorState& state) {
    if (state.assets.empty()) {
        static_cast<void>(drawNotice("No scene is open", "The game has no assets folder to keep one in."));
        return;
    }
    static constexpr std::array<std::string_view, 2> kActions{"New scene", "Open a scene"};
    const std::optional<int> clicked =
        drawNotice("No scene is open", "Make one or open one to place things in it.", kActions);
    if (clicked == 0) {
        askNewScene(state);
    } else if (clicked == 1) {
        askOpenScene(state);
    }
}

void drawDialogs(EditorState& state) {
    if (std::exchange(state.openDialog, false)) {
        ImGui::OpenPopup(kPopup);
    }
    ImGui::SetNextWindowPos(ImGui::GetMainViewport()->GetCenter(), ImGuiCond_Appearing, {0.5F, 0.5F});
    if (!ImGui::BeginPopupModal(titleOf(state.dialog), nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
        return;
    }
    bool done = false;
    if (state.dialog == Dialog::kSaveCapsule) {
        if (confirmField(state, "The file the node is saved in, which it then is an instance of:", "Save")) {
            static_cast<void>(saveAsCapsule(state, state.dialogNode, state.dialogText.data()));
            done = true;
        }
    } else if (state.dialog == Dialog::kNewScene) {
        if (confirmField(state, "The name of the scene:", "Create")) {
            if (const std::optional<std::string> failure = scene::createCapsuleFile(
                    *state.world, state.assets, state.dialogText.data(), state.sceneCamera.mode)) {
                state.status = *failure;
            } else {
                openScene(state, state.dialogText.data());
            }
            done = true;
        }
    } else {
        done = pickScene(state);
    }
    if (ImGui::Button("Cancel") || ImGui::IsKeyPressed(ImGuiKey_Escape, false)) {
        done = true;
    }
    if (done) {
        state.dialog = Dialog::kNone;
        ImGui::CloseCurrentPopup();
    }
    ImGui::EndPopup();
}

}  // namespace aylo::editor::panels
