/*
** EPITECH PROJECT, 2026
** aylo
** File description:
** Text
*/

#include "Text.hpp"

#include <imgui.h>

#include <algorithm>
#include <cctype>
#include <string>
#include <string_view>

namespace aylo::editor::gui {

void textDisabled(const std::string& text) {
    ImGui::PushStyleColor(ImGuiCol_Text, ImGui::GetStyleColorVec4(ImGuiCol_TextDisabled));
    ImGui::TextUnformatted(text.c_str());
    ImGui::PopStyleColor();
}

void tooltip(const std::string& text) {
    if (ImGui::BeginTooltip()) {
        ImGui::TextUnformatted(text.c_str());
        ImGui::EndTooltip();
    }
}

bool containsIgnoringCase(const std::string_view text, const std::string_view part) {
    const auto found = std::ranges::search(text, part, [](char a, char b) {
        return std::tolower(static_cast<unsigned char>(a)) == std::tolower(static_cast<unsigned char>(b));
    });
    return !found.empty() || part.empty();
}

}  // namespace aylo::editor::gui
