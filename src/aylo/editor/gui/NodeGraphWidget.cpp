/*
** EPITECH PROJECT, 2026
** aylo
** File description:
** NodeGraphWidget
*/

#include "NodeGraphWidget.hpp"

#include <imgui.h>

#include <algorithm>
#include <array>
#include <cfloat>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <glm/ext/vector_float2.hpp>
#include <iterator>
#include <optional>
#include <span>
#include <vector>

#include "HeldMouse.hpp"
#include "Theme.hpp"
#include "editor/graph/NodeGraph.hpp"

namespace aylo::editor::gui {

namespace {
constexpr float kGridStep = 32.0F;       ///< The background grid, in graph units.
constexpr float kRounding = 6.0F;        ///< The corners of a node, in pixels.
constexpr float kArrowHead = 10.0F;      ///< The size of an arrow's head, in pixels.
constexpr float kLinkWidth = 2.0F;       ///< An arrow's thickness, in pixels.
constexpr float kSmallestText = 0.75F;   ///< How small the text of a node gets when zooming out, of the font's size.
constexpr float kProgressHeight = 4.0F;  ///< The bar of a node's progress, in pixels.

ImVec2 toImGui(glm::vec2 point) { return ImVec2{point.x, point.y}; }

/// @brief The background grid of @p view over the box at @p corner, @p size big.
void drawGrid(ImDrawList& draw, const graph::GraphView& view, ImVec2 corner, ImVec2 size) {
    const float step = kGridStep * view.zoom;
    if (step < 6.0F) {
        return;
    }
    const ImU32 color = toneColor(Tone::kMuted, 0.08F);
    const float startX = corner.x - std::fmod(view.offset.x * view.zoom, step);
    const float startY = corner.y - std::fmod(view.offset.y * view.zoom, step);
    const auto columns = static_cast<int>(std::ceil(size.x / step)) + 1;
    const auto rows = static_cast<int>(std::ceil(size.y / step)) + 1;
    for (int column = 0; column < columns; ++column) {
        const float x = startX + (static_cast<float>(column) * step);
        draw.AddLine(ImVec2{x, corner.y}, ImVec2{x, corner.y + size.y}, color);
    }
    for (int row = 0; row < rows; ++row) {
        const float y = startY + (static_cast<float>(row) * step);
        draw.AddLine(ImVec2{corner.x, y}, ImVec2{corner.x + size.x, y}, color);
    }
}

/// @brief The arrows of the links.
void drawLinks(ImDrawList& draw, const graph::NodeGraph& graph, const std::vector<std::optional<graph::Arrow>>& arrows,
               std::span<const LinkLook> looks) {
    const graph::GraphView& view = graph.view();
    for (std::size_t index = 0; index < arrows.size(); ++index) {
        const std::optional<graph::Arrow>& arrow = arrows.at(index);
        if (!arrow) {
            continue;
        }
        const LinkLook look =
            index < looks.size() ? *std::next(looks.begin(), static_cast<std::ptrdiff_t>(index)) : LinkLook{};
        const bool selected = graph.focusedLink() == index;
        const Tone tone = selected ? Tone::kAccent : look.tone;
        const ImU32 color = toneColor(tone, look.highlighted || selected ? 1.0F : 0.8F);
        const graph::Arrow onScreen{.start = view.toScreen(arrow->start), .end = view.toScreen(arrow->end)};
        const float width = look.highlighted || selected ? kLinkWidth * 2.0F : kLinkWidth;
        draw.AddLine(toImGui(onScreen.start), toImGui(onScreen.end), color, width);
        const std::array<glm::vec2, 3> head = graph::arrowHead(onScreen, kArrowHead);
        draw.AddTriangleFilled(toImGui(head.at(0)), toImGui(head.at(1)), toImGui(head.at(2)), color);
    }
}

/// @brief The nodes, the selected ones outlined.
void drawNodes(ImDrawList& draw, const graph::NodeGraph& graph, const std::vector<graph::GraphNode>& nodes,
               std::span<const NodeLook> looks) {
    const graph::GraphView& view = graph.view();
    for (std::size_t index = 0; index < nodes.size(); ++index) {
        const graph::GraphNode& node = nodes.at(index);
        const NodeLook look =
            index < looks.size() ? *std::next(looks.begin(), static_cast<std::ptrdiff_t>(index)) : NodeLook{};
        const ImVec2 low = toImGui(view.toScreen(node.position));
        const ImVec2 high = toImGui(view.toScreen(node.position + node.size));
        draw.AddRectFilled(low, high, toneColor(look.tone, look.highlighted ? 0.55F : 0.25F), kRounding);
        const bool selected = graph.isSelected(node.id);
        const float border = selected || look.highlighted ? 2.5F : 1.0F;
        draw.AddRect(low, high, toneColor(selected ? Tone::kAccent : look.tone, selected ? 1.0F : 0.8F), kRounding, 0,
                     border);
        if (look.progress >= 0.0F) {
            const float right = low.x + ((high.x - low.x) * std::clamp(look.progress, 0.0F, 1.0F));
            draw.AddRectFilled(ImVec2{low.x, high.y - kProgressHeight}, ImVec2{right, high.y},
                               toneColor(Tone::kSuccess), kRounding, ImDrawFlags_RoundCornersBottom);
        }
        // Smaller with the node, so a name that fits close up fits from afar, until it could not be read.
        const float font = ImGui::GetFontSize() * std::clamp(view.zoom, kSmallestText, 1.0F);
        const ImVec2 text = ImGui::GetFont()->CalcTextSizeA(font, FLT_MAX, 0.0F, node.label.c_str());
        const ImVec2 at{low.x + std::max(4.0F, ((high.x - low.x) - text.x) * 0.5F),
                        low.y + (((high.y - low.y) - text.y) * 0.5F)};
        draw.PushClipRect(low, high, true);
        draw.AddText(ImGui::GetFont(), font, at, toneColor(Tone::kText), node.label.c_str());
        draw.PopClipRect();
    }
}
}  // namespace

graph::GraphEvents drawNodeGraph(const char* id, graph::NodeGraph& graph, std::vector<graph::GraphNode>& nodes,
                                 const std::vector<graph::GraphLink>& links, std::span<const NodeLook> looks,
                                 std::span<const LinkLook> linkLooks) {
    const ImVec2 corner = ImGui::GetCursorScreenPos();
    const ImVec2 size{std::max(ImGui::GetContentRegionAvail().x, 1.0F),
                      std::max(ImGui::GetContentRegionAvail().y, 1.0F)};
    ImGui::InvisibleButton(
        id, size,
        ImGuiButtonFlags_MouseButtonLeft | ImGuiButtonFlags_MouseButtonRight | ImGuiButtonFlags_MouseButtonMiddle);
    const ImGuiIO& io = ImGui::GetIO();
    graph.view().corner = glm::vec2{corner.x, corner.y};
    const bool hovered = ImGui::IsItemHovered();
    const bool focused = ImGui::IsWindowFocused(ImGuiFocusedFlags_RootAndChildWindows);
    const graph::GraphInput input{
        .mouse = glm::vec2{io.MousePos.x, io.MousePos.y},
        .hovered = hovered,
        .leftClicked = hovered && ImGui::IsMouseClicked(ImGuiMouseButton_Left),
        .doubleClicked = hovered && ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left),
        .leftDown = ImGui::IsMouseDown(ImGuiMouseButton_Left),
        .leftReleased = ImGui::IsMouseReleased(ImGuiMouseButton_Left),
        .rightClicked = hovered && ImGui::IsMouseClicked(ImGuiMouseButton_Right),
        .middleDown = isHeldFrom(ImGuiMouseButton_Middle, hovered),
        .drag = glm::vec2{io.MouseDelta.x, io.MouseDelta.y},
        .wheel = hovered ? io.MouseWheel : 0.0F,
        .additive = io.KeyShift || io.KeyCtrl,
        .deletePressed =
            focused && !io.WantTextInput &&
            (ImGui::IsKeyPressed(ImGuiKey_Delete, false) || ImGui::IsKeyPressed(ImGuiKey_Backspace, false)),
    };
    graph::GraphEvents events = graph.update(nodes, links, input);

    ImDrawList& draw = *ImGui::GetWindowDrawList();
    const ImVec2 far{corner.x + size.x, corner.y + size.y};
    draw.PushClipRect(corner, far, true);
    draw.AddRectFilled(corner, far, ImGui::GetColorU32(ImGuiCol_FrameBg));
    drawGrid(draw, graph.view(), corner, size);
    drawLinks(draw, graph, graph::arrowsOf(nodes, links), linkLooks);
    if (const std::optional<std::uint32_t> from = graph.connectingFrom()) {
        const auto start = std::ranges::find(nodes, *from, &graph::GraphNode::id);
        if (start != nodes.end()) {
            const glm::vec2 center = graph.view().toScreen(start->position + (start->size * 0.5F));
            draw.AddLine(toImGui(center), io.MousePos, toneColor(Tone::kAccent), kLinkWidth);
        }
    }
    drawNodes(draw, graph, nodes, looks);
    if (const auto box = graph.box()) {
        const ImVec2 first = toImGui(graph.view().toScreen(box->at(0)));
        const ImVec2 second = toImGui(graph.view().toScreen(box->at(1)));
        draw.AddRectFilled(first, second, toneColor(Tone::kAccent, 0.12F));
        draw.AddRect(first, second, toneColor(Tone::kAccent, 0.8F));
    }
    draw.PopClipRect();
    return events;
}

}  // namespace aylo::editor::gui
