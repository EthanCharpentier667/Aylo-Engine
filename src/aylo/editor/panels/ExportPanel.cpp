/*
** EPITECH PROJECT, 2026
** aylo
** File description:
** ExportPanel
*/

#include <imgui.h>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <format>
#include <optional>
#include <string>

#include "Panels.hpp"
#include "editor/EditorState.hpp"
#include "editor/shipping/GameExport.hpp"

namespace aylo::editor::panels {
namespace {
/// @brief Copies @p text into the buffer @p buffer, cut to fit with its terminator.
template <std::size_t Size>
void fill(std::array<char, Size>& buffer, const std::string& text) {
    const std::size_t count = std::min(text.size(), Size - 1);
    std::copy_n(text.begin(), count, buffer.begin());
    buffer.at(count) = '\0';
}

/// @return @p bytes in megabytes, with one decimal.
std::string megabytes(const std::uintmax_t bytes) {
    constexpr double kMegabyte = 1024.0 * 1024.0;
    return std::format("{:.1f} MB", static_cast<double>(bytes) / kMegabyte);
}

/// @brief Shows @p text wrapped at the panel's edge, in @p color if given.
void wrapped(const std::string& text, const std::optional<ImVec4>& color = std::nullopt) {
    if (color) {
        ImGui::PushStyleColor(ImGuiCol_Text, *color);
    }
    ImGui::PushTextWrapPos(0.0F);
    ImGui::TextUnformatted(text.c_str());
    ImGui::PopTextWrapPos();
    if (color) {
        ImGui::PopStyleColor();
    }
}

/// @brief Shows what the last export did.
void drawResult(const shipping::ExportResult& result) {
    ImGui::Separator();
    if (!result.ok) {
        wrapped("Export failed", ImVec4{1.0F, 0.45F, 0.4F, 1.0F});
        wrapped(result.error);
        return;
    }
    ImGui::TextUnformatted(std::format("Exported to {} ({})", result.folder, megabytes(result.bytes)).c_str());
    for (const std::string& warning : result.warnings) {
        wrapped(std::format("warning: {}", warning), ImVec4{1.0F, 0.8F, 0.3F, 1.0F});
    }
    if (ImGui::CollapsingHeader(std::format("{} libraries kept", result.libraries.size()).c_str(),
                                ImGuiTreeNodeFlags_DefaultOpen)) {
        for (const std::string& library : result.libraries) {
            ImGui::Bullet();
            ImGui::SameLine();
            wrapped(library);
        }
    }
}
}  // namespace

void drawExportPanel(EditorState& state) {
    if (!state.showExport || !state.session) {
        return;
    }
    shipping::ExportPanelState& panel = state.session->exportPanel;
    // By default next to the game folder: `<folder of the game>/exports`.
    if (panel.output.front() == '\0' && !state.assets.empty()) {
        fill(panel.output, (state.assets.parent_path().parent_path() / "exports").generic_string());
    }
    ImGui::SetNextWindowSize(ImVec2{560.0F, 0.0F}, ImGuiCond_FirstUseEver);
    if (ImGui::Begin("Export", &state.showExport)) {
        wrapped(
            "Makes the folder a player runs: the program, only the plugins and backends your project.luau needs, and "
            "your game in one pack, as tools/aylo-export does.");
        ImGui::InputText("Output folder", panel.output.data(), panel.output.size());
        ImGui::InputTextWithHint("Name", "the game folder's", panel.name.data(), panel.name.size());
        ImGui::Checkbox("One pack (game.pak)", &panel.pack);
        ImGui::Checkbox("Single-player (starts without a server)", &panel.standalone);
        if (ImGui::Button("Export")) {
            panel.last = shipping::runExport(state.session->exporter, {.output = panel.output.data(),
                                                                       .name = panel.name.data(),
                                                                       .pack = panel.pack,
                                                                       .standalone = panel.standalone});
            state.status = panel.last->ok ? std::format("Exported to {}", panel.last->folder) : "Export failed";
        }
        if (panel.last) {
            drawResult(*panel.last);
        }
    }
    ImGui::End();
}
}  // namespace aylo::editor::panels
