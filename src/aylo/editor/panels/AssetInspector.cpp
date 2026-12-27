/*
** EPITECH PROJECT, 2026
** aylo
** File description:
** AssetInspector
*/

#include <imgui.h>

#include <algorithm>
#include <array>
#include <filesystem>
#include <format>
#include <glm/ext/vector_float2.hpp>
#include <glm/ext/vector_float3.hpp>
#include <glm/ext/vector_uint2.hpp>
#include <optional>
#include <string>
#include <system_error>
#include <utility>

#include "AssetKind.hpp"
#include "Panels.hpp"
#include "aylo/contract/renderer/drawing/Texture.hpp"
#include "editor/EditorState.hpp"
#include "editor/gui/GuiMesh.hpp"
#include "editor/gui/Text.hpp"
#include "editor/preview/AssetPreview.hpp"
#include "editor/preview/Subject.hpp"

namespace aylo::editor::panels {

namespace {
constexpr float kSplitter = 6.0F;       ///< The height of the bar that resizes the picture.
constexpr float kLeastPicture = 80.0F;  ///< The lowest the picture gets.
constexpr float kLeastAbove = 80.0F;    ///< What is left above it, at least.

/// @return What is written where @p shown has no picture.
std::string statusOf(const preview::AssetPreview& shown) {
    if (!shown.getError().empty()) {
        return shown.getError();
    }
    return shown.isLoading() ? "Loading..." : "No preview";
}

/// @brief What the file is, in words, once it is read.
void drawFacts(const EditorState& state) {
    const std::optional<preview::AssetPreview::Facts>& facts = state.assetPreview.getFacts();
    if (!facts) {
        return;
    }
    if (state.inspectedKind == AssetKind::kImage) {
        ImGui::TextUnformatted(
            std::format("{} x {} pixels{}", facts->imageSize.x, facts->imageSize.y, facts->isHdr ? ", HDR" : "")
                .c_str());
        return;
    }
    const glm::vec3 size = facts->bounds.max - facts->bounds.min;
    ImGui::TextUnformatted(std::format("{} triangles, {} vertices", facts->triangles, facts->vertices).c_str());
    ImGui::TextUnformatted(std::format("{} {}", facts->parts, facts->parts == 1 ? "part" : "parts").c_str());
    if (facts->bones != 0) {
        ImGui::TextUnformatted(std::format("{} bones", facts->bones).c_str());
    }
    ImGui::TextUnformatted(std::format("{:.2f} x {:.2f} x {:.2f} units", size.x, size.y, size.z).c_str());
}

/// @brief What the Inspector says of a file that is not a material.
void drawFile(EditorState& state) {
    const AssetKind kind = state.inspectedKind;
    gui::textDisabled(std::format("{}  {}: {}", toUtf8(iconOf(kind)), labelOf(kind), state.inspectedAsset));
    drawFacts(state);
    // By value: opening it changes the state.
    const std::string path = state.inspectedAsset;
    if (kind == AssetKind::kScene) {
        if (ImGui::Button("Open")) {
            openScene(state, path);
        }
    } else if (kind == AssetKind::kActor || kind == AssetKind::kCapsule) {
        if (ImGui::Button("Open alone")) {
            openPrefab(state, path);
        }
    }
}

/// @brief The bar over the picture: dragged, it makes it higher or lower, @p available pixels at most.
void drawSplitter(EditorState& state, float available) {
    ImGui::InvisibleButton("##previewSplitter", {std::max(ImGui::GetContentRegionAvail().x, 1.0F), kSplitter});
    if (ImGui::IsItemHovered() || ImGui::IsItemActive()) {
        ImGui::SetMouseCursor(ImGuiMouseCursor_ResizeNS);
    }
    if (ImGui::IsItemActive()) {
        state.previewHeight -= ImGui::GetIO().MouseDelta.y;
    }
    state.previewHeight = std::clamp(state.previewHeight, kLeastPicture, std::max(available, kLeastPicture));
    const ImVec2 min = ImGui::GetItemRectMin();
    const ImVec2 max = ImGui::GetItemRectMax();
    const float middle = (min.y + max.y) * 0.5F;
    ImGui::GetWindowDrawList()->AddLine({min.x, middle}, {max.x, middle}, ImGui::GetColorU32(ImGuiCol_Separator));
}

/// @brief What the picture is of, over it: the shapes a 3D material is shown on.
void drawShapes(preview::AssetPreview& shown) {
    constexpr std::array<std::pair<const char*, preview::MaterialShape>, 3> kShapes{
        {{"Sphere", preview::MaterialShape::kSphere},
         {"Cube", preview::MaterialShape::kCube},
         {"Plane", preview::MaterialShape::kPlane}}};
    for (const auto& [name, shape] : kShapes) {
        if (ImGui::RadioButton(name, shown.getShape() == shape)) {
            shown.setShape(shape);
        }
        ImGui::SameLine();
    }
    ImGui::NewLine();
}

/// @brief The picture, in what is left of the panel: dragged, it turns; the wheel comes closer; a double-click goes
/// back to the first view.
void drawPicture(EditorState& state) {
    preview::AssetPreview& shown = state.assetPreview;
    if ((state.inspectedKind == AssetKind::kMaterial || state.inspectedKind == AssetKind::kShader) && shown.isIn3D()) {
        drawShapes(shown);
    }
    const ImVec2 available = ImGui::GetContentRegionAvail();
    if (available.x < 1.0F || available.y < 1.0F) {
        return;
    }
    const float scale = ImGui::GetIO().DisplayFramebufferScale.x;
    std::error_code error;
    const auto written = std::filesystem::last_write_time(state.assets / state.inspectedAsset, error);
    if (error) {
        state.inspectNoAsset();  // renamed or deleted
        return;
    }
    shown.show(state.inspectedAsset, state.inspectedKind, written,
               glm::uvec2{glm::vec2{available.x, available.y} * std::max(scale, 1.0F)});
    const ImVec2 min = ImGui::GetCursorScreenPos();
    ImGui::InvisibleButton("##preview", available);
    ImGui::SetItemKeyOwner(ImGuiKey_MouseWheelY);  // the wheel is the picture's, not the panel's
    if (ImGui::IsItemActive() && shown.isIn3D()) {
        shown.turn({ImGui::GetIO().MouseDelta.x, ImGui::GetIO().MouseDelta.y});
    }
    if (ImGui::IsItemHovered()) {
        if (ImGui::GetIO().MouseWheel != 0.0F) {
            shown.zoom(ImGui::GetIO().MouseWheel);
        }
        if (ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left)) {
            shown.resetView();
        }
    }
    const contract::renderer::TextureId texture = shown.getTexture();
    if (texture == contract::renderer::TextureId{}) {
        const std::string text = statusOf(shown);
        ImGui::GetWindowDrawList()->AddText(
            ImGui::GetFont(), ImGui::GetFontSize(), min,
            shown.getError().empty() ? ImGui::GetColorU32(ImGuiCol_TextDisabled) : IM_COL32(240, 110, 110, 255),
            text.c_str(), nullptr, available.x);
        return;
    }
    // An image keeps its proportions, and its zoom shows its middle bigger; the others were drawn at this very size.
    const glm::vec2 size{shown.getSize()};
    const float fit = std::min(available.x / size.x, available.y / size.y);
    const float zoom = state.inspectedKind == AssetKind::kImage ? shown.getOrbit().zoom : 1.0F;
    const ImVec2 half{size.x * fit * zoom * 0.5F, size.y * fit * zoom * 0.5F};
    const ImVec2 middle{min.x + (available.x * 0.5F), min.y + (available.y * 0.5F)};
    ImDrawList* draw = ImGui::GetWindowDrawList();
    draw->PushClipRect(min, {min.x + available.x, min.y + available.y}, true);
    draw->AddImage(ImTextureRef{gui::toImGuiTexture(texture)}, {middle.x - half.x, middle.y - half.y},
                   {middle.x + half.x, middle.y + half.y});
    draw->PopClipRect();
}
}  // namespace

void drawAssetInspector(EditorState& state) {
    const float available = ImGui::GetContentRegionAvail().y - kSplitter - kLeastAbove;
    const float picture = std::clamp(state.previewHeight, kLeastPicture, std::max(available, kLeastPicture));
    const float spacing = ImGui::GetStyle().ItemSpacing.y;
    if (ImGui::BeginChild("##asset", {0.0F, -(picture + kSplitter + (spacing * 2.0F))})) {
        if (state.inspectedKind == AssetKind::kMaterial) {
            drawMaterialInspector(state);
        } else {
            drawFile(state);
        }
    }
    ImGui::EndChild();
    if (state.inspectedAsset.empty()) {
        return;  // opened
    }
    drawSplitter(state, available);
    if (ImGui::BeginChild("##picture", {0.0F, 0.0F}, ImGuiChildFlags_None, ImGuiWindowFlags_NoScrollbar)) {
        drawPicture(state);
    }
    ImGui::EndChild();
}

}  // namespace aylo::editor::panels
