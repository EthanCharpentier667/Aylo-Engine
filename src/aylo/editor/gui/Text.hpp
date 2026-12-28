/*
** EPITECH PROJECT, 2026
** aylo
** File description:
** Text
*/

#pragma once

#include <string>
#include <string_view>

#include "editor/Export.hpp"

namespace aylo::editor::gui {

/// @brief Shows @p text greyed out, like ImGui::TextDisabled() but without a format string (the C-style variadic
/// functions of Dear ImGui are not used: a format and its arguments are not checked against each other).
AYLO_EDITOR_API void textDisabled(const std::string& text);

/// @brief Shows @p text in a tooltip, like ImGui::SetTooltip() but without a format string.
AYLO_EDITOR_API void tooltip(const std::string& text);

/// @return Whether @p text contains @p part, ignoring the case of ASCII letters; an empty @p part is in everything.
/// What every search field of the editor uses.
[[nodiscard]] AYLO_EDITOR_API bool containsIgnoringCase(std::string_view text, std::string_view part);

}  // namespace aylo::editor::gui
