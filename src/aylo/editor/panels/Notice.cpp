/*
** EPITECH PROJECT, 2026
** aylo
** File description:
** Notice
*/

#include "Notice.hpp"

#include <imgui.h>

#include <algorithm>
#include <cstddef>
#include <iterator>
#include <optional>
#include <span>
#include <string>
#include <string_view>

namespace aylo::editor::panels {

namespace {
constexpr float kWidth = 340.0F;   ///< The widest a line gets, in pixels.
constexpr float kPadding = 16.0F;  ///< Around the text.
constexpr float kRounding = 8.0F;  ///< Of the frame's corners.
constexpr float kOpacity = 0.92F;  ///< Of its background.

/// @brief Draws @p text centred on @p x, wrapped, from the cursor's height.
void centredText(std::string_view text, float x, float width) {
    ImFont* font = ImGui::GetFont();
    const float size = ImGui::GetFontSize();
    std::span<const char> rest{text};
    while (!rest.empty()) {
        const char* const next =
            font->CalcWordWrapPosition(size, rest.data(), std::next(rest.data(), std::ssize(rest)), width);
        const auto length = static_cast<std::size_t>(std::max<std::ptrdiff_t>(std::distance(rest.data(), next), 1));
        const std::string line{rest.data(), length};
        ImGui::SetCursorScreenPos({x - (ImGui::CalcTextSize(line.c_str()).x * 0.5F), ImGui::GetCursorScreenPos().y});
        ImGui::TextUnformatted(line.c_str());
        rest = rest.subspan(length);
        while (!rest.empty() && rest.front() == ' ') {
            rest = rest.subspan(1);
        }
    }
}
}  // namespace

std::optional<int> drawNotice(std::string_view title, std::string_view detail,
                              std::span<const std::string_view> actions) {
    const ImVec2 min = ImGui::GetItemRectMin();
    const ImVec2 max = ImGui::GetItemRectMax();
    const ImGuiStyle& style = ImGui::GetStyle();
    const float width = std::min(kWidth, max.x - min.x - (2.0F * kPadding));
    if (width < 80.0F) {
        return std::nullopt;  // no room for a word
    }
    const std::string heading{title};
    const std::string sentence{detail};
    const float textHeight = ImGui::CalcTextSize(heading.c_str(), nullptr, false, width).y + style.ItemSpacing.y +
                             ImGui::CalcTextSize(sentence.c_str(), nullptr, false, width).y;
    const float height = textHeight + (actions.empty() ? 0.0F : ImGui::GetFrameHeight() + (2.0F * style.ItemSpacing.y));
    const ImVec2 middle{(min.x + max.x) * 0.5F, (min.y + max.y) * 0.5F};
    const ImVec2 top{middle.x - (width * 0.5F), middle.y - (height * 0.5F)};
    ImVec4 background = ImGui::GetStyleColorVec4(ImGuiCol_PopupBg);
    background.w = kOpacity;
    ImDrawList& list = *ImGui::GetWindowDrawList();
    const ImVec2 frameMin{top.x - kPadding, top.y - kPadding};
    const ImVec2 frameMax{top.x + width + kPadding, top.y + height + kPadding};
    list.AddRectFilled(frameMin, frameMax, ImGui::ColorConvertFloat4ToU32(background), kRounding);
    list.AddRect(frameMin, frameMax, ImGui::GetColorU32(ImGuiCol_Border), kRounding);

    const ImVec2 back = ImGui::GetCursorScreenPos();
    ImGui::SetCursorScreenPos(top);
    centredText(heading, middle.x, width);
    ImGui::PushStyleColor(ImGuiCol_Text, ImGui::GetStyleColorVec4(ImGuiCol_TextDisabled));
    centredText(sentence, middle.x, width);
    ImGui::PopStyleColor();
    std::optional<int> clicked;
    if (!actions.empty()) {
        float row = style.ItemSpacing.x * static_cast<float>(actions.size() - 1);
        for (const std::string_view action : actions) {
            row += ImGui::CalcTextSize(std::string{action}.c_str()).x + (2.0F * style.FramePadding.x);
        }
        ImGui::SetCursorScreenPos({middle.x - (row * 0.5F), ImGui::GetCursorScreenPos().y + style.ItemSpacing.y});
        int index = 0;
        for (const std::string_view action : actions) {
            if (index > 0) {
                ImGui::SameLine();
            }
            if (ImGui::Button(std::string{action}.c_str())) {
                clicked = index;
            }
            ++index;
        }
    }
    ImGui::SetCursorScreenPos(back);
    ImGui::Dummy({0.0F, 0.0F});
    return clicked;
}

void allowNotice() { ImGui::SetNextItemAllowOverlap(); }

}  // namespace aylo::editor::panels
