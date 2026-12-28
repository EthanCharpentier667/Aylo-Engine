/*
** EPITECH PROJECT, 2026
** aylo
** File description:
** AnimationPanel
*/

#include <imgui.h>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <format>
#include <glm/ext/vector_float2.hpp>
#include <glm/ext/vector_float3.hpp>
#include <glm/ext/vector_uint2.hpp>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "AssetKind.hpp"
#include "FieldEditor.hpp"
#include "GraphEditor.hpp"
#include "Panels.hpp"
#include "ScenePreviews.hpp"
#include "aylo/contract/renderer/IRenderer.hpp"
#include "aylo/contract/renderer/drawing/Lines3D.hpp"
#include "aylo/contract/renderer/drawing/Texture.hpp"
#include "aylo/contract/renderer/view/ScenePreview.hpp"
#include "core/asset/AssetFiles.hpp"
#include "editor/EditorState.hpp"
#include "editor/anim/AnimationPreview.hpp"
#include "editor/gui/GuiMesh.hpp"
#include "editor/gui/Text.hpp"
#include "editor/scene/EditorLight.hpp"
#include "editor/scene/SceneCamera.hpp"
#include "plugins/capsule/format/CapsuleText.hpp"

namespace aylo::editor::panels {

namespace {
constexpr float kClipListWidth = 200.0F;  ///< The width of the list of clips, in window units.
constexpr float kMaxSpeed = 4.0F;         ///< The fastest the panel plays a clip.
constexpr int kGridHalf = 5;              ///< Grid lines on each side of the model.
constexpr float kFrameRadius = 1.2F;      ///< F frames a thing this big, around the model's middle.

/// @return @p length window units as pixels, at least 1.
std::uint32_t toPixels(float length, float scale) {
    return static_cast<std::uint32_t>(std::max(1.0F, std::round(length * scale)));
}

/// @return The ground under the model: a grid of one metre around kPreviewOrigin, at its height.
std::vector<contract::renderer::Lines3D> groundGrid() {
    contract::renderer::Lines3D grid{.color = {0.45F, 0.45F, 0.5F, 1.0F}};
    const glm::vec3 origin = anim::kPreviewOrigin;
    const auto extent = static_cast<float>(kGridHalf);
    for (int line = -kGridHalf; line <= kGridHalf; ++line) {
        const auto along = static_cast<float>(line);
        grid.points.emplace_back(origin.x + along, origin.y, origin.z - extent);
        grid.points.emplace_back(origin.x + along, origin.y, origin.z + extent);
        grid.points.emplace_back(origin.x - extent, origin.y, origin.z + along);
        grid.points.emplace_back(origin.x + extent, origin.y, origin.z + along);
    }
    return {std::move(grid)};
}

/// @brief Ends the preview shown, if any.
void closePreview(EditorState& state) {
    if (state.animationPreview) {
        anim::endPreview(*state.world, *state.animationPreview);
        state.animationPreview.reset();
    }
}

/// @brief Shows the file @p path, a model or a capsule, in place of what was shown; says why not otherwise.
void openPreview(EditorState& state, const std::string& path) {
    std::string error;
    std::optional<anim::AnimationPreview> opened;
    if (plugins::capsule::format::isCapsuleFile(path)) {
        closePreview(state);
        opened = anim::previewCapsule(*state.world, path, error);
    } else if (kindOf(path, false) == AssetKind::kModel) {
        closePreview(state);
        opened = anim::previewModel(*state.world, path, error);
    } else {
        state.animationMessage = std::format("'{}' is neither a model nor a capsule", path);
        return;
    }
    if (!opened) {
        state.animationMessage = error;
        return;
    }
    state.animationMessage.clear();
    state.animationPreview = std::move(opened);
    if (!state.animationPreview->clips.empty()) {
        anim::playClip(*state.world, *state.animationPreview, state.animationPreview->clips.front(),
                       state.animationLoop, state.animationSpeed);
    }
}

/// @brief A model or a capsule dropped from the Assets panel on the last item.
void acceptDrop(EditorState& state) {
    if (!ImGui::BeginDragDropTarget()) {
        return;
    }
    if (const ImGuiPayload* payload = ImGui::AcceptDragDropPayload(kAssetPayload)) {
        const std::string path = core::asset::normalizePath(std::filesystem::path{
            std::string{static_cast<const char*>(payload->Data), static_cast<std::size_t>(payload->DataSize)}});
        openPreview(state, path);
    }
    ImGui::EndDragDropTarget();
}

/// @brief The clips of the model: a click plays one from its start.
void drawClips(EditorState& state, anim::AnimationPreview& preview, float height) {
    ImGui::BeginChild("clips", ImVec2{kClipListWidth, height}, ImGuiChildFlags_Borders);
    if (preview.clips.empty()) {
        gui::textDisabled("No clip in this model");
    }
    for (const std::string& clip : preview.clips) {
        if (ImGui::Selectable(clip.c_str(), clip == preview.clip)) {
            anim::playClip(*state.world, preview, clip, state.animationLoop, state.animationSpeed);
        }
    }
    ImGui::EndChild();
}

/// @brief Play or pause, the time slider, the speed and the loop of the clip played.
void drawControls(EditorState& state, const anim::AnimationPreview& preview) {
    ecs::World& world = *state.world;
    const bool playing = anim::isPlaying(world, preview);
    if (ImGui::Button(playing ? "Pause" : "Play")) {
        anim::setPlaying(world, preview, !playing);
    }
    ImGui::SameLine();
    const float length = anim::lengthOf(world, preview);
    float time = std::fmod(std::max(anim::timeOf(world, preview), 0.0F), std::max(length, 1e-3F));
    ImGui::SetNextItemWidth(std::max(80.0F, ImGui::GetContentRegionAvail().x - 260.0F));
    if (ImGui::SliderFloat("##time", &time, 0.0F, length, "%.2f s")) {
        anim::setPlaying(world, preview, false);  // scrubbing holds the pose where the slider is
        anim::scrub(world, preview, time);
    }
    ImGui::SameLine();
    ImGui::SetNextItemWidth(120.0F);
    bool paced = ImGui::SliderFloat("speed", &state.animationSpeed, 0.0F, kMaxSpeed, "x%.2f");
    ImGui::SameLine();
    paced = ImGui::Checkbox("loop", &state.animationLoop) || paced;
    if (paced) {
        anim::setPace(world, preview, state.animationSpeed, state.animationLoop);
    }
}

/// @brief The orbit camera, as the Scene panel's: right or Alt + left to turn around the model, middle to pan, the
/// wheel to come closer, F to frame the model again.
void moveCamera(EditorState& state, bool hovered, float viewHeight) {
    const ImGuiIO& io = ImGui::GetIO();
    scene::SceneCamera& camera = state.animationCamera;
    const glm::vec2 delta{io.MouseDelta.x, io.MouseDelta.y};
    if (hovered && io.MouseWheel != 0.0F) {
        camera.dolly(io.MouseWheel);
    }
    const bool dragging = ImGui::IsMouseDragging(ImGuiMouseButton_Right) ||
                          ImGui::IsMouseDragging(ImGuiMouseButton_Middle) ||
                          (io.KeyAlt && ImGui::IsMouseDragging(ImGuiMouseButton_Left));
    if (!hovered && !dragging) {
        return;
    }
    if (ImGui::IsMouseDown(ImGuiMouseButton_Right) || (io.KeyAlt && ImGui::IsMouseDown(ImGuiMouseButton_Left))) {
        camera.orbit(delta);
    } else if (ImGui::IsMouseDown(ImGuiMouseButton_Middle)) {
        camera.pan(delta, viewHeight);
    }
    if (hovered && ImGui::IsKeyPressed(ImGuiKey_F, false)) {
        camera.frame(anim::kPreviewOrigin + glm::vec3{0.0F, 1.0F, 0.0F}, kFrameRadius);
    }
}

/// @brief The picture of the model, from the panel's camera.
void drawPicture(EditorState& state, contract::renderer::IRenderer& renderer) {
    const ImVec2 available = ImGui::GetContentRegionAvail();
    if (available.x < 1.0F || available.y < 1.0F) {
        return;
    }
    if (!renderer.supports3D()) {
        gui::textDisabled("This renderer draws no 3D world.");
        return;
    }
    const ImVec2 scale = ImGui::GetIO().DisplayFramebufferScale;
    const glm::uvec2 size{toPixels(available.x, scale.x), toPixels(available.y, scale.y)};
    // Alone: what lights the scene does not reach it.
    const contract::renderer::TextureId texture = showPreview(
        state, renderer, PreviewSlot::kAnimation,
        contract::renderer::ScenePreview{
            .view = state.animationCamera.view2D(scale.x),
            .size = size,
            .view3D = state.animationCamera.view3D(),
            .lines = groundGrid(),
            .world2D = false,
            .lighting = scene::lightingOf(state.editorLight, *state.world,
                                          state.animationPreview ? state.animationPreview->anchor : ecs::Entity{}),
        });
    if (texture == contract::renderer::TextureId{}) {
        ImGui::Dummy(available);
        return;
    }
    ImGui::Image(ImTextureRef{gui::toImGuiTexture(texture)}, available);
    acceptDrop(state);
    moveCamera(state, ImGui::IsItemHovered(), available.y);
}
}  // namespace

void drawAnimationPanel(EditorState& state, contract::renderer::IRenderer& renderer) {
    // What the panel spawned is no game entity: Play ends it, and Stop may have despawned it.
    if (state.animationPreview && (state.play.isPlaying() || !anim::isAlive(*state.world, *state.animationPreview))) {
        closePreview(state);
    }
    if (!state.showAnimation) {
        return;
    }
    const bool visible = ImGui::Begin("Animation", &state.showAnimation, ImGuiWindowFlags_NoScrollbar);
    if (!visible) {
        ImGui::End();
        return;
    }
    if (state.play.isPlaying()) {
        gui::textDisabled("Stop the game to preview animations.");
        ImGui::End();
        return;
    }
    if (!state.animationPreview) {
        gui::textDisabled("Drop a model (.glb, .gltf, .fbx) or a capsule from the Assets panel here.");
        if (!state.animationMessage.empty()) {
            gui::textDisabled(state.animationMessage);
        }
        ImGui::Dummy(ImGui::GetContentRegionAvail());
        acceptDrop(state);
        ImGui::End();
        return;
    }
    anim::AnimationPreview& preview = *state.animationPreview;
    gui::textDisabled(preview.source);
    ImGui::SameLine();
    if (ImGui::SmallButton("Close")) {
        closePreview(state);
        ImGui::End();
        return;
    }
    if (!state.animationMessage.empty()) {
        ImGui::SameLine();
        gui::textDisabled(state.animationMessage);
    }
    drawControls(state, preview);
    drawEventsTimeline(state, preview);
    const float height = ImGui::GetContentRegionAvail().y;
    drawClips(state, preview, height);
    ImGui::SameLine();
    ImGui::BeginChild("picture", ImVec2{0.0F, height}, ImGuiChildFlags_None,
                      ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
    drawPicture(state, renderer);
    ImGui::EndChild();
    ImGui::End();
}

}  // namespace aylo::editor::panels
