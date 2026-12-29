/*
** EPITECH PROJECT, 2026
** aylo
** File description:
** HeldMouse
*/

#include "HeldMouse.hpp"

#include <imgui.h>

#include <iterator>
#include <span>

namespace aylo::editor::gui {

bool isHeldFrom(int button, bool hovered) {
    // The press is known by its time: one made while the picture was not drawn cannot be taken for the one remembered.
    const std::span<const double> times{ImGui::GetIO().MouseClickedTime};
    const auto pressed = static_cast<float>(*std::next(times.begin(), button));
    ImGui::PushID("heldMouse");
    float* const held = ImGui::GetStateStorage()->GetFloatRef(ImGui::GetID(button), -1.0F);
    ImGui::PopID();
    if (hovered && ImGui::IsMouseClicked(button)) {
        *held = pressed;
    }
    return ImGui::IsMouseDown(button) && *held == pressed;
}

}  // namespace aylo::editor::gui
