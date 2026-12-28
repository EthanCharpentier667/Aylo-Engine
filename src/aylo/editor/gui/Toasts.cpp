/*
** EPITECH PROJECT, 2026
** aylo
** File description:
** Toasts
*/

#include "Toasts.hpp"

#include <imgui.h>

#include <algorithm>
#include <chrono>
#include <cstddef>
#include <iterator>
#include <optional>
#include <string>
#include <vector>

#include "editor/gui/Theme.hpp"

namespace aylo::editor::gui {
namespace {
constexpr float kWidth = 520.0F;   ///< The widest a message gets, in pixels.
constexpr float kTop = 60.0F;      ///< Under the toolbar.
constexpr float kPadding = 12.0F;  ///< Around the text.
constexpr float kStripe = 4.0F;    ///< The colour on its left.
constexpr float kRounding = 8.0F;

/// @return How long @p text is shown: the time to see it, and to read it.
std::chrono::milliseconds durationOf(const std::string& text) {
    using std::chrono::milliseconds;
    return std::min(milliseconds{4000} + (milliseconds{60} * static_cast<int>(text.size())), milliseconds{14000});
}
}  // namespace

void Toasts::add(const std::string& text, Tone tone, Clock::time_point now) {
    std::erase_if(_toasts, [&](const Toast& toast) { return toast.text == text; });
    _toasts.push_back({.text = text, .tone = tone, .until = now + durationOf(text)});
    if (_toasts.size() > kMost) {
        _toasts.erase(_toasts.begin());
    }
}

void Toasts::update(Clock::time_point now) {
    std::erase_if(_toasts, [now](const Toast& toast) { return toast.until <= now; });
}

const std::vector<Toasts::Toast>& Toasts::getAll() const noexcept { return _toasts; }

void Toasts::draw() {
    if (_toasts.empty()) {
        return;
    }
    const ImGuiViewport& screen = *ImGui::GetMainViewport();
    ImGui::SetNextWindowPos({screen.GetCenter().x, screen.WorkPos.y + kTop}, ImGuiCond_Always, {0.5F, 0.0F});
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2{0.0F, 0.0F});
    ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.0F);
    constexpr ImGuiWindowFlags kFlags = ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_AlwaysAutoResize |
                                        ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoFocusOnAppearing |
                                        ImGuiWindowFlags_NoNav | ImGuiWindowFlags_NoDocking | ImGuiWindowFlags_NoMove |
                                        ImGuiWindowFlags_NoBackground;
    std::optional<std::size_t> closed;
    if (ImGui::Begin("##toasts", nullptr, kFlags)) {
        for (std::size_t index = 0; index < _toasts.size(); ++index) {
            Toast& toast = _toasts.at(index);
            const float wrap = kWidth - (2.0F * kPadding);
            const ImVec2 text = ImGui::CalcTextSize(toast.text.c_str(), nullptr, false, wrap);
            const ImVec2 from = ImGui::GetCursorScreenPos();
            const ImVec2 to{from.x + kWidth, from.y + text.y + (2.0F * kPadding)};
            ImGui::PushID(static_cast<int>(index));
            if (ImGui::InvisibleButton("##toast", {to.x - from.x, to.y - from.y})) {
                closed = index;
            }
            if (ImGui::IsItemHovered()) {
                toast.until = std::max(toast.until, Clock::now() + std::chrono::seconds{2});
            }
            ImGui::PopID();
            ImDrawList& list = *ImGui::GetWindowDrawList();
            list.AddRectFilled(from, to, ImGui::GetColorU32(ImGuiCol_PopupBg), kRounding);
            list.AddRectFilled(from, {from.x + kStripe, to.y}, toneColor(toast.tone), kRounding,
                               ImDrawFlags_RoundCornersLeft);
            list.AddRect(from, to, toneColor(toast.tone, 0.6F), kRounding);
            list.AddText(nullptr, 0.0F, {from.x + kPadding, from.y + kPadding}, ImGui::GetColorU32(ImGuiCol_Text),
                         toast.text.c_str(), nullptr, wrap);
        }
    }
    ImGui::End();
    ImGui::PopStyleVar(2);
    if (closed) {
        _toasts.erase(std::next(_toasts.begin(), static_cast<std::ptrdiff_t>(*closed)));
    }
}

}  // namespace aylo::editor::gui
