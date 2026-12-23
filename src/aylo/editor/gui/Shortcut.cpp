/*
** EPITECH PROJECT, 2026
** aylo
** File description:
** Shortcut
*/

#include "Shortcut.hpp"

#include <imgui.h>

#include <format>
#include <string>
#include <string_view>

namespace aylo::editor::gui {

std::string shortcutText(const std::string_view keys, const bool macOS) {
    return std::format("{}+{}", macOS ? "Cmd" : "Ctrl", keys);
}

std::string shortcutText(const std::string_view keys) {
    return shortcutText(keys, ImGui::GetIO().ConfigMacOSXBehaviors);
}

}  // namespace aylo::editor::gui
