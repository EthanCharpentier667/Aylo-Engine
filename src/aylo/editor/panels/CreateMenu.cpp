/*
** EPITECH PROJECT, 2026
** aylo
** File description:
** CreateMenu
*/

#include <imgui.h>

#include <format>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "Panels.hpp"
#include "SceneActions.hpp"
#include "aylo/ecs/world/World.hpp"
#include "editor/EditorState.hpp"
#include "editor/gui/Text.hpp"
#include "editor/scene/ObjectTemplates.hpp"

namespace aylo::editor::panels {

const scene::ObjectTemplate* createObjectItems(EditorState& state) {
    if (ImGui::IsWindowAppearing()) {
        state.objectAssets = scene::findObjectAssets(state.assets);  // once per menu: it reads the folder
    }
    const scene::ObjectTemplate* chosen = nullptr;
    std::string_view group;
    bool open = false;
    for (const scene::ObjectTemplate& object : scene::getObjectTemplates()) {
        if (object.group != group) {
            if (open) {
                ImGui::EndMenu();
            }
            group = object.group;
            open = ImGui::BeginMenu(std::string{group}.c_str());
        }
        if (!open) {
            continue;
        }
        // A plugin the game does not have is no obstacle: the editor adds it.
        const std::vector<std::string> plugins = scene::findMissingPlugins(object, state.world->getComponents());
        const std::optional<std::string> missing =
            plugins.empty() ? scene::whyUnavailable(object, state.world->getComponents(), state.objectAssets)
                            : scene::whyNoAsset(object, state.objectAssets);
        if (ImGui::MenuItem(std::string{object.name}.c_str(), nullptr, false, !missing)) {
            chosen = &object;
        }
        if (missing && ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled)) {
            gui::tooltip(*missing);
        } else if (!plugins.empty() && ImGui::IsItemHovered()) {
            gui::tooltip(std::format("Adds {} to your game", plugins.front()));
        }
    }
    if (open) {
        ImGui::EndMenu();
    }
    return chosen;
}

void useEditKeys(EditorState& state) {
    if (!ImGui::IsWindowFocused(ImGuiFocusedFlags_RootAndChildWindows) || ImGui::GetIO().WantTextInput ||
        state.renaming) {
        return;
    }
    if (ImGui::IsKeyChordPressed(ImGuiMod_Ctrl | ImGuiKey_C)) {
        static_cast<void>(copySelection(state));
    } else if (ImGui::IsKeyChordPressed(ImGuiMod_Ctrl | ImGuiKey_X)) {
        cutSelection(state);
    } else if (ImGui::IsKeyChordPressed(ImGuiMod_Ctrl | ImGuiKey_V)) {
        pasteCopied(state);
    } else if (ImGui::IsKeyChordPressed(ImGuiMod_Ctrl | ImGuiMod_Shift | ImGuiKey_V)) {
        pasteCopied(state, state.selectedNode.value_or(0));
    } else if (ImGui::IsKeyPressed(ImGuiKey_F2, false)) {
        startRename(state);
    } else if (ImGui::IsKeyPressed(ImGuiKey_Delete, false) || ImGui::IsKeyPressed(ImGuiKey_Backspace, false)) {
        deleteSelection(state);
    }
}

}  // namespace aylo::editor::panels
