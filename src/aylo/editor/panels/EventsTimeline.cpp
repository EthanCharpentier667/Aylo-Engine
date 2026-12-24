/*
** EPITECH PROJECT, 2026
** aylo
** File description:
** EventsTimeline
*/

#include <imgui.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <format>
#include <optional>
#include <string>
#include <vector>

#include "GraphEditor.hpp"
#include "editor/EditorState.hpp"
#include "editor/anim/AnimGraphEdit.hpp"
#include "editor/anim/AnimationPreview.hpp"
#include "editor/gui/Text.hpp"
#include "editor/gui/Theme.hpp"
#include "plugins/animation/AnimGraph.hpp"

namespace aylo::editor::panels {
namespace {
namespace animation = plugins::animation;
using animation::AnimGraph;
using animation::GraphMarker;
using animation::MarkerSide;

constexpr float kTimelineHeight = 44.0F;  ///< The height of the timeline, in window units.
constexpr float kMarkerReach = 5.0F;      ///< How far from an instant marker a click still takes it, in pixels.
constexpr float kIntervalTop = 0.45F;     ///< Where an interval's band starts, as a part of the height.
constexpr int kTicks = 10;                ///< The ticks along the clip: every tenth of it.
constexpr float kDragSpeed = 0.005F;      ///< How much a part changes per pixel of a drag.
constexpr std::array<const char*, 3> kSideNames{"both", "server", "client"};
constexpr std::array<MarkerSide, 3> kSides{MarkerSide::kBoth, MarkerSide::kServer, MarkerSide::kClient};

/// @return The color of a marker heard by @p side.
gui::Tone toneOf(MarkerSide side) {
    switch (side) {
        case MarkerSide::kServer:
            return gui::Tone::kDanger;
        case MarkerSide::kClient:
            return gui::Tone::kOnline;
        case MarkerSide::kBoth:
            break;
    }
    return gui::Tone::kSuccess;
}

/// @brief Where the timeline is on the screen.
struct Strip {
    ImVec2 corner;
    float width{1.0F};
    float height{1.0F};

    [[nodiscard]] float xOf(float part) const { return corner.x + (part * width); }
    [[nodiscard]] float partOf(float x) const { return std::clamp((x - corner.x) / width, 0.0F, 1.0F); }
};

/// @return The marker of @p markers under the mouse at @p x (an interval's band, or near an instant), the last
/// drawn first; none.
std::optional<std::size_t> markerAt(const std::vector<GraphMarker>& markers, const Strip& strip, float x) {
    for (std::size_t index = markers.size(); index-- > 0;) {
        const GraphMarker& marker = markers.at(index);
        const float from = strip.xOf(marker.from);
        const bool hit = marker.to ? x >= from && x <= strip.xOf(*marker.to) : std::abs(x - from) <= kMarkerReach;
        if (hit) {
            return index;
        }
    }
    return std::nullopt;
}

/// @brief Draws the clip's ticks, its markers and where it is now (@p now, a part of it).
void drawStrip(const Strip& strip, const std::vector<GraphMarker>& markers, std::optional<std::size_t> selected,
               float now) {
    ImDrawList& draw = *ImGui::GetWindowDrawList();
    const ImVec2 end{strip.corner.x + strip.width, strip.corner.y + strip.height};
    draw.AddRectFilled(strip.corner, end, gui::toneColor(gui::Tone::kMuted, 0.15F), 3.0F);
    for (int tick = 0; tick <= kTicks; ++tick) {
        const float x = strip.xOf(static_cast<float>(tick) / static_cast<float>(kTicks));
        draw.AddLine(ImVec2{x, end.y - (strip.height * 0.2F)}, ImVec2{x, end.y}, gui::toneColor(gui::Tone::kMuted));
    }
    for (std::size_t index = 0; index < markers.size(); ++index) {
        const GraphMarker& marker = markers.at(index);
        const bool chosen = selected == std::optional{index};
        const gui::Tone tone = chosen ? gui::Tone::kAccent : toneOf(marker.side);
        const float from = strip.xOf(marker.from);
        if (marker.to) {
            const ImVec2 top{from, strip.corner.y + (strip.height * kIntervalTop)};
            draw.AddRectFilled(top, ImVec2{strip.xOf(*marker.to), end.y}, gui::toneColor(tone, 0.45F), 2.0F);
        } else {
            draw.AddLine(ImVec2{from, strip.corner.y}, ImVec2{from, end.y}, gui::toneColor(tone), chosen ? 3.0F : 2.0F);
        }
        draw.AddText(ImVec2{from + 3.0F, strip.corner.y + 1.0F}, gui::toneColor(tone), marker.name.c_str());
    }
    const float x = strip.xOf(now);
    draw.AddLine(ImVec2{x, strip.corner.y}, ImVec2{x, end.y}, gui::toneColor(gui::Tone::kWarning), 2.0F);
}

/// @brief The settings of the marker @p index of the section @p section: its name, side and place.
void drawMarker(const GraphEditor& editor, std::size_t section, std::size_t index) {
    EditorState& state = *editor.state;
    const GraphMarker& marker = editor.current->clips.at(section).markers.at(index);
    ImGui::SetNextItemWidth(160.0F);
    if (const auto name = graphTextField(state, "##markerName", marker.name)) {
        editGraph(editor, "Rename a marker", [&](AnimGraph& graph) {
            graph.clips.at(section).markers.at(index).name = *name;
            return true;
        });
    }
    ImGui::SameLine();
    int side = static_cast<int>(std::ranges::find(kSides, marker.side) - kSides.begin());
    ImGui::SetNextItemWidth(90.0F);
    const bool sided = ImGui::Combo("##side", &side, kSideNames.data(), static_cast<int>(kSideNames.size()));
    ImGui::SameLine();
    ImGui::SetNextItemWidth(200.0F);
    GraphMarker placed = marker;
    float to = marker.to.value_or(1.0F);
    const bool moved = marker.to ? ImGui::DragFloatRange2("##place", &placed.from, &to, kDragSpeed, 0.0F, 1.0F)
                                 : ImGui::DragFloat("##place", &placed.from, kDragSpeed, 0.0F, 1.0F);
    if (sided || moved) {
        placed.side = kSides.at(static_cast<std::size_t>(side));
        if (marker.to) {
            placed.to = std::max(to, placed.from + 0.001F);
        }
        editGraph(editor, "Change a marker", [&](AnimGraph& graph) {
            graph.clips.at(section).markers.at(index) = placed;
            return true;
        });
    }
    ImGui::SameLine();
    if (ImGui::SmallButton("Delete")) {
        if (editGraph(editor, "Delete a marker", [&](AnimGraph& graph) {
                anim::removeMarker(graph, section, index);
                return true;
            })) {
            state.selectedMarker.reset();
        }
    }
}

/// @brief What a press, a drag or a double-click on the strip asks: select or move a marker, scrub, add a marker.
void handleStrip(const GraphEditor& editor, anim::AnimationPreview& preview, const Strip& strip,
                 const std::vector<GraphMarker>& markers, float length) {
    EditorState& state = *editor.state;
    const ImGuiIO& io = ImGui::GetIO();
    const std::optional<std::size_t> section = anim::clipSectionOf(*editor.current, preview.clip);
    if (ImGui::IsItemActivated()) {
        state.selectedMarker = markerAt(markers, strip, io.MousePos.x);
        state.markerDrag = state.selectedMarker.has_value();
    }
    if (ImGui::IsItemHovered() && ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left) && !state.selectedMarker) {
        const float part = strip.partOf(io.MousePos.x);
        editGraph(editor, "Add a marker", [&](AnimGraph& graph) {
            state.selectedMarker = anim::addMarker(graph, preview.clip, part).second;
            return true;
        });
        return;
    }
    if (!ImGui::IsItemActive()) {
        state.markerDrag = false;
        return;
    }
    if (state.markerDrag && section && state.selectedMarker && io.MouseDelta.x != 0.0F) {
        const std::size_t index = *state.selectedMarker;
        const float by = io.MouseDelta.x / strip.width;
        editGraph(editor, "Move a marker", [&](AnimGraph& graph) {
            anim::moveMarker(graph.clips.at(*section).markers.at(index), by);
            return true;
        });
    } else if (!state.markerDrag) {
        anim::setPlaying(*state.world, preview, false);  // scrubbing holds the pose where the mouse is
        anim::scrub(*state.world, preview, strip.partOf(io.MousePos.x) * length);
    }
}
}  // namespace

void drawEventsTimeline(EditorState& state, anim::AnimationPreview& preview) {
    if (preview.clip.empty()) {
        return;
    }
    const std::optional<GraphEditor> editor = graphEditorOf(state);
    if (!editor) {
        gui::textDisabled(
            "Open a graph in the Animator panel to place events on this clip: they are kept in its file.");
        return;
    }
    const AnimGraph& graph = *editor->current;
    const std::optional<std::size_t> section = anim::clipSectionOf(graph, preview.clip);
    const std::vector<GraphMarker> none;
    const std::vector<GraphMarker>& markers = section ? graph.clips.at(*section).markers : none;
    if (state.selectedMarker && *state.selectedMarker >= markers.size()) {
        state.selectedMarker.reset();
    }
    const float length = std::max(anim::lengthOf(*state.world, preview), 1e-3F);
    const float now = std::fmod(std::max(anim::timeOf(*state.world, preview), 0.0F), length) / length;
    const Strip strip{.corner = ImGui::GetCursorScreenPos(),
                      .width = std::max(ImGui::GetContentRegionAvail().x, 1.0F),
                      .height = kTimelineHeight};
    ImGui::InvisibleButton("##events", ImVec2{strip.width, strip.height});
    handleStrip(*editor, preview, strip, markers, length);
    drawStrip(strip, markers, state.selectedMarker, now);
    const bool instant = ImGui::Button("+ Marker");
    ImGui::SameLine();
    const bool interval = ImGui::Button("+ Interval");
    if (instant || interval) {
        editGraph(*editor, "Add a marker", [&](AnimGraph& edited) {
            const float to = std::min(now + 0.2F, 1.0F);
            state.selectedMarker =
                anim::addMarker(edited, preview.clip, now, interval ? std::optional{to} : std::nullopt).second;
            return true;
        });
    }
    ImGui::SameLine();
    if (ImGui::Button("Save graph")) {
        saveGraph(*editor, graph.path);
    }
    if (section && state.selectedMarker) {
        ImGui::SameLine();
        drawMarker(*editor, *section, *state.selectedMarker);
    } else {
        ImGui::SameLine();
        gui::textDisabled(std::format("{} events in {}: double-click to add one", markers.size(), graph.path));
    }
    if (!state.animatorMessage.empty()) {
        gui::textTone(state.animatorMessage, gui::Tone::kDanger);
    }
}

}  // namespace aylo::editor::panels
