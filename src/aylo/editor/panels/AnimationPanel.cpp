/*
** EPITECH PROJECT, 2026
** aylo
** File description:
** AnimationPanel
*/

#include <imgui.h>

#include <algorithm>
#include <cmath>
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
#include "aylo/ecs/resource/Resources.hpp"
#include "aylo/ecs/world/World.hpp"
#include "core/asset/AssetId.hpp"
#include "editor/EditorState.hpp"
#include "editor/anim/AnimationPreview.hpp"
#include "editor/gui/GuiMesh.hpp"
#include "editor/gui/HeldMouse.hpp"
#include "editor/gui/Text.hpp"
#include "editor/gui/Theme.hpp"
#include "editor/scene/EditorLight.hpp"
#include "editor/scene/SceneCamera.hpp"
#include "plugins/animation/AnimGraph.hpp"
#include "plugins/animation/AnimGraphAssets.hpp"
#include "plugins/capsule/format/CapsuleText.hpp"
#include "plugins/mesh/MeshAssets.hpp"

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

/// @return Whether the file shown holds no mesh: an armature and its clips, with nothing to see.
bool isMeshless(const EditorState& state) {
    const auto* meshes = state.world->getResources().get<plugins::mesh::MeshAssets>();
    if (meshes == nullptr || !state.animationPreview) {
        return false;
    }
    const plugins::mesh::MeshAssets::Entry* mesh =
        meshes->get(core::asset::AssetId::fromPath(std::filesystem::path{state.animationPreview->source}));
    return mesh != nullptr && mesh->state == plugins::mesh::MeshState::kFailed;
}

/// @brief Offers the clips of the other files the model shown is animated from: its own graph's, or else the graph's
/// the Animator panel edits.
void offerGraphClips(EditorState& state, anim::AnimationPreview& preview) {
    if (const plugins::animation::AnimGraph* graph = anim::graphOf(*state.world, preview)) {
        anim::addGraphClips(*state.world, preview, *graph);
    } else if (const std::optional<GraphEditor> editor = graphEditorOf(state)) {
        anim::addGraphClips(*state.world, preview, *editor->current);
    }
}

/// @brief Plays the clip @p name of @p file (empty: the model's own) as the controls say.
void play(EditorState& state, anim::AnimationPreview& preview, const std::string& name, const std::string& file) {
    anim::playClip(*state.world, preview, name, state.animationLoop, state.animationSpeed, file);
}

/// @brief Shows the file @p path, a model or a capsule, in place of what was shown; says why not otherwise.
void openPreview(EditorState& state, const std::string& path) {
    std::string error;
    std::optional<anim::AnimationPreview> opened;
    // Animations dropped before their character: their clips stay, on it.
    const std::string clipsBefore =
        state.animationPreview && isMeshless(state) ? state.animationPreview->source : std::string{};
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
    anim::AnimationPreview& preview = *state.animationPreview;
    if (!clipsBefore.empty()) {
        static_cast<void>(anim::addClips(*state.world, preview, clipsBefore));
    }
    offerGraphClips(state, preview);
    if (!preview.clips.empty()) {
        play(state, preview, preview.clips.front(), {});
    } else if (!preview.added.empty()) {
        play(state, preview, preview.added.front().names.front(), preview.added.front().file);
    }
}

/// @brief Offers the clips of the file @p path on the model shown and plays the first; says why not otherwise.
void addClips(EditorState& state, anim::AnimationPreview& preview, const std::string& path) {
    state.animationMessage = kindOf(path, false) == AssetKind::kModel
                                 ? anim::addClips(*state.world, preview, path)
                                 : std::format("'{}' is not a file of animations", path);
    const auto added = std::ranges::find(preview.added, path, &anim::AddedClips::file);
    if (added != preview.added.end()) {
        play(state, preview, added->names.front(), path);
    }
}

/// @brief What a file dropped on the picture does: it is shown, unless its clips fit the model there: then the menu
/// asks which of the two (drawDropMenu()).
void dropOnPicture(EditorState& state, const std::string& path) {
    if (!state.animationPreview || isMeshless(state) || kindOf(path, false) != AssetKind::kModel ||
        path == state.animationPreview->source) {
        openPreview(state, path);
        return;
    }
    anim::AnimationPreview tried = *state.animationPreview;
    if (!anim::addClips(*state.world, tried, path).empty()) {
        openPreview(state, path);
        return;
    }
    state.animationDropped = path;
    ImGui::OpenPopup("##dropped");
}

/// @brief The menu of a file dropped on the picture whose clips fit the model shown.
void drawDropMenu(EditorState& state) {
    if (!ImGui::BeginPopup("##dropped")) {
        return;
    }
    const std::string path = state.animationDropped;
    if (state.animationPreview &&
        ImGui::MenuItem(std::format("Play its clips on {}", state.animationPreview->source).c_str())) {
        addClips(state, *state.animationPreview, path);
    }
    if (ImGui::MenuItem(std::format("Show {} instead", path).c_str())) {
        openPreview(state, path);
    }
    ImGui::EndPopup();
}

/// @brief The clips @p names of the file @p file (empty: the model's own): a click plays one from its start.
void drawClipsOf(EditorState& state, anim::AnimationPreview& preview, const std::vector<std::string>& names,
                 const std::string& file) {
    ImGui::PushID(file.c_str());
    for (const std::string& clip : names) {
        if (ImGui::Selectable(clip.c_str(), clip == preview.clip && file == preview.clipFile)) {
            play(state, preview, clip, file);
        }
    }
    ImGui::PopID();
}

/// @brief The clips of the model, then those of each file dropped on the list.
void drawClips(EditorState& state, anim::AnimationPreview& preview, float height) {
    ImGui::BeginChild("clips", ImVec2{kClipListWidth, height}, ImGuiChildFlags_Borders);
    if (preview.clips.empty()) {
        gui::textDisabled("No clip in this model");
    }
    drawClipsOf(state, preview, preview.clips, {});
    for (const anim::AddedClips& added : preview.added) {
        ImGui::SeparatorText(std::filesystem::path{added.file}.filename().string().c_str());
        if (ImGui::IsItemHovered()) {
            gui::tooltip(added.file);
        }
        drawClipsOf(state, preview, added.names, added.file);
    }
    ImGui::PushTextWrapPos(0.0F);
    gui::textDisabled("Drop a file of animations here to add its clips.");
    ImGui::PopTextWrapPos();
    ImGui::EndChild();
    if (const auto file = droppedAsset()) {
        addClips(state, preview, *file);
    }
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
    ImGui::SetNextItemWidth(std::max(80.0F, ImGui::GetContentRegionAvail().x - 330.0F));
    if (ImGui::SliderFloat("##time", &time, 0.0F, length, "%.2f s")) {
        anim::setPlaying(world, preview, false);  // scrubbing holds the pose where the slider is
        anim::scrub(world, preview, time);
    }
    ImGui::SameLine();
    ImGui::SetNextItemWidth(120.0F);
    bool paced = ImGui::SliderFloat("speed", &state.animationSpeed, 0.0F, kMaxSpeed, "x%.2f");
    ImGui::SameLine();
    paced = ImGui::Checkbox("loop", &state.animationLoop) || paced;
    ImGui::SameLine();
    ImGui::Checkbox("bones", &state.showBones);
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
    // Asked for each button, not only until one is held: each remembers its own press.
    const bool left = gui::isHeldFrom(ImGuiMouseButton_Left, hovered);
    const bool right = gui::isHeldFrom(ImGuiMouseButton_Right, hovered);
    const bool middle = gui::isHeldFrom(ImGuiMouseButton_Middle, hovered);
    if (right || (io.KeyAlt && left)) {
        camera.orbit(delta);
    } else if (middle) {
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
    const ImVec2 corner = ImGui::GetCursorScreenPos();
    ImGui::Image(ImTextureRef{gui::toImGuiTexture(texture)}, available);
    const bool hovered = ImGui::IsItemHovered();
    if (const auto file = droppedAsset()) {
        dropOnPicture(state, *file);
    }
    drawDropMenu(state);
    if (state.showBones && state.animationPreview) {
        Picture picture{.corner = corner, .size = available, .scale = scale.x};
        picture.view3D.emplace(state.animationCamera.view3D(), glm::vec2{0.0F}, size);
        drawBones(state, picture, std::span{&state.animationPreview->animated, 1});
    }
    moveCamera(state, hovered, available.y);
}
}  // namespace

void followInPreview(EditorState& state) {
    std::optional<AnimatedSelection> selected = state.getSelectedAnimated();
    if (selected == state.followedPreview) {
        return;  // what the user opened or closed since stays so
    }
    state.followedPreview = std::move(selected);
    if (!state.followedPreview || state.followedPreview->file.empty()) {
        return;
    }
    const AnimatedSelection& shown = *state.followedPreview;
    if (!state.animationPreview || state.animationPreview->source != shown.file) {
        openPreview(state, shown.file);
    }
    auto graphs = state.world->getResources().getMut<plugins::animation::AnimGraphAssets>();
    const bool hasGraph = graphs && graphs->read(shown.graph) != nullptr;
    if (hasGraph && state.animationPreview && !anim::runsGraph(*state.world, *state.animationPreview, shown.graph)) {
        anim::runGraph(*state.world, *state.animationPreview, shown.graph);
    }
}

void drawAnimationPanel(EditorState& state, contract::renderer::IRenderer& renderer) {
    // What the panel spawned is no game entity: Play ends it, and Stop may have despawned it.
    if (state.animationPreview && (state.play.isPlaying() || !anim::isAlive(*state.world, *state.animationPreview))) {
        closePreview(state);
        state.followedPreview.reset();  // shown again once it stops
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
    followInPreview(state);
    if (!state.animationPreview) {
        gui::textDisabled(
            "Drop a model (.glb, .gltf, .fbx) or a capsule from the Assets panel here, or select a character.");
        if (!state.animationMessage.empty()) {
            gui::textDisabled(state.animationMessage);
        }
        ImGui::Dummy(ImGui::GetContentRegionAvail());
        if (const auto file = droppedAsset()) {
            openPreview(state, *file);
        }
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
    if (isMeshless(state)) {
        gui::textTone("This file has animations and no mesh: drop the character they move here.", gui::Tone::kWarning);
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
