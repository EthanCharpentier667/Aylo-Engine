/*
** EPITECH PROJECT, 2026
** aylo
** File description:
** HeldMouse
*/

#pragma once

#include "editor/Export.hpp"

namespace aylo::editor::gui {

/// @brief Tells a drag that began on a picture from one that began elsewhere: ImGui::IsMouseDragging() alone is true
/// in every panel at once. Called each frame the picture is drawn; the current window remembers the press.
/// @param button Its number, as ImGui counts them (ImGuiMouseButton).
/// @param hovered Whether the mouse is over the picture this frame.
/// @return Whether @p button is down since a press on the picture, wherever the mouse is now.
AYLO_EDITOR_API bool isHeldFrom(int button, bool hovered);

}  // namespace aylo::editor::gui
