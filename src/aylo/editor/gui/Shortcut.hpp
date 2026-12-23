/*
** EPITECH PROJECT, 2026
** aylo
** File description:
** Shortcut
*/

#pragma once

#include <string>
#include <string_view>

#include "editor/Export.hpp"

namespace aylo::editor::gui {

/// @return The text of the shortcut made of the command key and @p keys ("Z", "Shift+Z"), as the user presses it:
/// "Cmd+Z" when @p macOS, "Ctrl+Z" otherwise. Dear ImGui's ImGuiMod_Ctrl is Cmd on macOS, Ctrl elsewhere.
[[nodiscard]] AYLO_EDITOR_API std::string shortcutText(std::string_view keys, bool macOS);

/// @return shortcutText() for the platform the current ImGui context behaves as (ImGuiIO::ConfigMacOSXBehaviors, which
/// is what turns ImGuiMod_Ctrl into Cmd).
[[nodiscard]] AYLO_EDITOR_API std::string shortcutText(std::string_view keys);

}  // namespace aylo::editor::gui
