/*
** EPITECH PROJECT, 2027
** aylo
** File description:
** BoneField
*/

#include "BoneField.hpp"

#include <imgui.h>

#include <cfloat>
#include <optional>
#include <span>
#include <string>

#include "editor/anim/Bones.hpp"
#include "editor/gui/Text.hpp"

namespace aylo::editor::panels {

std::optional<std::string> pickBone(const char* label, const std::string& shown, std::span<const std::string> bones,
                                    BoneSearch& search) {
    std::optional<std::string> picked;
    if (!ImGui::BeginCombo(label, shown.c_str(), ImGuiComboFlags_HeightLarge)) {
        return picked;
    }
    if (ImGui::IsWindowAppearing()) {
        search.fill('\0');
        ImGui::SetKeyboardFocusHere();
    }
    ImGui::SetNextItemWidth(-FLT_MIN);
    bool takeFirst = ImGui::InputTextWithHint("##search", "Search a bone", search.data(), search.size(),
                                              ImGuiInputTextFlags_EnterReturnsTrue);
    bool any = false;
    for (const std::string& bone : bones) {
        if (!anim::matchesSearch(bone, search.data())) {
            continue;
        }
        any = true;
        if (ImGui::Selectable(bone.c_str(), bone == shown) || takeFirst) {
            picked = bone;
            takeFirst = false;
            ImGui::CloseCurrentPopup();
        }
    }
    if (!any) {
        gui::textDisabled("No bone has this name");
    }
    ImGui::EndCombo();
    return picked;
}

}  // namespace aylo::editor::panels
