/*
** EPITECH PROJECT, 2026
** aylo
** File description:
** ScenePreviews
*/

#include "ScenePreviews.hpp"

#include <imgui.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <glm/ext/vector_float2.hpp>
#include <glm/ext/vector_uint2.hpp>
#include <glm/gtc/type_ptr.hpp>
#include <iterator>
#include <optional>
#include <span>
#include <string>
#include <utility>
#include <variant>
#include <vector>

#include "aylo/contract/platform/IPlatform.hpp"
#include "aylo/contract/renderer/IRenderer.hpp"
#include "aylo/contract/renderer/drawing/Lines3D.hpp"
#include "aylo/contract/renderer/drawing/Texture.hpp"
#include "aylo/contract/renderer/view/ScenePreview.hpp"
#include "aylo/contract/renderer/view/View.hpp"
#include "aylo/ecs/component/Components.hpp"
#include "aylo/ecs/entity/Entity.hpp"
#include "aylo/ecs/hierarchy/Children.hpp"
#include "aylo/ecs/resource/Resources.hpp"
#include "aylo/ecs/world/World.hpp"
#include "editor/EditorState.hpp"
#include "editor/anim/AnimationDebug.hpp"
#include "editor/gui/GuiMesh.hpp"
#include "editor/gui/Text.hpp"
#include "editor/panels/ScenePicture.hpp"
#include "editor/scene/CameraGizmo.hpp"
#include "editor/scene/ColliderOutline.hpp"
#include "editor/scene/EditorLight.hpp"
#include "editor/scene/Picking.hpp"
#include "plugins/capsule/Capsules.hpp"
#include "plugins/graphics/Camera.hpp"
#include "plugins/transform/Transform.hpp"

namespace aylo::editor::panels {

namespace {
namespace graphics = plugins::graphics;
namespace transform = plugins::transform;

constexpr float kInsetShare = 0.3F;  ///< The part of the panel's width and height the camera's picture takes at most.
constexpr float kInsetWidest = 420.0F;                           ///< Its width at most, in window units.
constexpr float kInsetSmallest = 60.0F;                          ///< Below this side, in window units, it is not shown.
constexpr float kInsetMargin = 12.0F;                            ///< Around it, in window units.
constexpr ImU32 kColliderColor = IM_COL32(120, 230, 120, 230);   ///< The outline of a solid collider.
constexpr ImU32 kSensorColor = IM_COL32(240, 200, 80, 230);      ///< The outline of a sensor.
constexpr ImU32 kBoneColor = IM_COL32(255, 191, 51, 230);        ///< A bone.
constexpr ImU32 kChosenBoneColor = IM_COL32(90, 200, 255, 255);  ///< The bone clicked in the Hierarchy.
constexpr float kBoneReach = 8.0F;                               ///< How near a joint the mouse names it, in pixels.
constexpr ImU32 kCameraColor = IM_COL32(217, 217, 217, 230);     ///< What a selected Camera2D shows.
constexpr const char* kViewIcon = "\xEF\x81\xAE";                // Nerd Font (Font Awesome eye U+F06E, UTF-8 bytes)

/// @return The entities of what is selected: while editing, those of the nodes; while playing, the one selected.
std::vector<ecs::Entity> selectedEntities(const EditorState& state) {
    if (state.play.isPlaying()) {
        return state.world->isAlive(state.selected) ? std::vector{state.selected} : std::vector<ecs::Entity>{};
    }
    if (const std::optional<ecs::Entity> inner = state.getSelectedInnerEntity()) {
        return {*inner};
    }
    std::vector<ecs::Entity> entities;
    const auto id = state.getEdited();
    const auto* capsules = std::as_const(*state.world).getResources().get<plugins::capsule::Capsules>();
    const auto* capsule = id && capsules != nullptr ? capsules->find(*id) : nullptr;
    if (capsule != nullptr) {
        for (const std::uint32_t node : state.getSelectedNodes()) {
            if (const auto entity = scene::entityOfNode(*state.world, *capsule, node)) {
                entities.push_back(*entity);
            }
        }
    }
    return entities;
}

/// @brief Adds to @p entities what is under each of them.
void addDescendants(const ecs::Components& components, std::vector<ecs::Entity>& entities) {
    for (std::size_t index = 0; index < entities.size(); ++index) {
        if (const auto* children = components.get<ecs::Children>(entities.at(index))) {
            const std::vector<ecs::Entity> under = children->entities;
            entities.insert(entities.end(), under.begin(), under.end());
        }
    }
}

/// @return What is selected with what is under it: an instance shows what is inside it. The root of the scene, selected
/// as it opens, is alone: it would show everything.
std::vector<ecs::Entity> selectedTrees(const EditorState& state) {
    std::vector<ecs::Entity> entities = selectedEntities(state);
    if (state.play.isPlaying() || state.prefab || state.selectedNode != 0U) {
        addDescendants(state.world->getComponents(), entities);
    }
    return entities;
}

/// @return The size the game's picture has, in pixels of its view: the resolution it is designed for, or its panel's.
glm::vec2 gameViewSize(const EditorState& state, const contract::renderer::IRenderer& renderer) {
    const glm::vec2 designed = renderer.getViewSize();
    if (designed.x > 0.0F && designed.y > 0.0F) {
        return designed;
    }
    const glm::uvec2 window = state.platform != nullptr ? state.platform->getFramebufferSize() : glm::uvec2{0};
    const glm::vec2 size{renderer.getSceneSize().value_or(window)};
    return size.x > 0.0F && size.y > 0.0F ? size : glm::vec2{16.0F, 9.0F};
}

/// @brief The editor's light: when it is used, and how it shines.
void lightItems(scene::EditorLight& light) {
    ImGui::TextUnformatted("Editor light");
    if (ImGui::RadioButton("Auto", light.mode == scene::EditorLightMode::kAuto)) {
        light.mode = scene::EditorLightMode::kAuto;
    }
    if (ImGui::IsItemHovered()) {
        gui::tooltip("Used while the scene, or the actor shown alone, has no light of its own");
    }
    ImGui::SameLine();
    if (ImGui::RadioButton("Always", light.mode == scene::EditorLightMode::kAlways)) {
        light.mode = scene::EditorLightMode::kAlways;
    }
    if (ImGui::IsItemHovered()) {
        gui::tooltip("Used instead of the lights of the scene");
    }
    ImGui::SameLine();
    if (ImGui::RadioButton("Never", light.mode == scene::EditorLightMode::kNever)) {
        light.mode = scene::EditorLightMode::kNever;
    }
    ImGui::BeginDisabled(light.mode == scene::EditorLightMode::kNever);
    ImGui::SetNextItemWidth(200.0F);
    ImGui::SliderFloat("Heading", &light.heading, -180.0F, 180.0F, "%.0f deg");
    ImGui::SetNextItemWidth(200.0F);
    ImGui::SliderFloat("Height", &light.height, 0.0F, 90.0F, "%.0f deg");
    ImGui::SetNextItemWidth(200.0F);
    ImGui::SliderFloat("Intensity", &light.intensity, 0.0F, 10.0F, "%.1f");
    ImGui::SetNextItemWidth(200.0F);
    ImGui::ColorEdit3("Colour", glm::value_ptr(light.color), ImGuiColorEditFlags_Float);
    ImGui::SetNextItemWidth(200.0F);
    ImGui::ColorEdit3("Ambient", glm::value_ptr(light.ambient), ImGuiColorEditFlags_Float);
    ImGui::Checkbox("Shadows", &light.shadows);
    ImGui::SameLine();
    if (ImGui::SmallButton("Reset")) {
        light = scene::EditorLight{.mode = light.mode};
    }
    ImGui::EndDisabled();
    gui::textDisabled("Only in the editor: the game keeps its own lights.");
}
}  // namespace

contract::renderer::TextureId showPreview(EditorState& state, contract::renderer::IRenderer& renderer, PreviewSlot slot,
                                          contract::renderer::ScenePreview preview) {
    const auto index = static_cast<std::size_t>(slot);
    state.previewsUsed.at(index) = true;
    renderer.setScenePreview(index, preview);
    return renderer.getPreviewTexture(index);
}

void endPreviews(EditorState& state, contract::renderer::IRenderer& renderer) {
    for (std::size_t index = 0; index < state.previewsUsed.size(); ++index) {
        if (!std::exchange(state.previewsUsed.at(index), false)) {
            renderer.setScenePreview(index, std::nullopt);
        }
    }
}

void drawViewButton(EditorState& state) {
    if (ImGui::Button((std::string{kViewIcon} + "  View").c_str())) {
        ImGui::OpenPopup("View");
    }
    if (ImGui::IsItemHovered()) {
        gui::tooltip("What is shown besides the scene, and the light it is seen by");
    }
    if (!ImGui::BeginPopup("View")) {
        return;
    }
    ImGui::Checkbox("Grid", &state.showGrid);
    ImGui::Checkbox("What the selected camera shows", &state.showCameraInset);
    ImGui::Checkbox("Bones of the selection", &state.showBones);
    ImGui::Checkbox("Colliders of the selection", &state.showColliders);
    ImGui::Checkbox("Every collider", &state.showAllColliders);
    ImGui::Separator();
    lightItems(state.editorLight);
    ImGui::EndPopup();
}

void drawColliders(const EditorState& state, const Picture& picture) {
    std::vector<scene::ColliderOutline> outlines;
    if (state.showAllColliders) {
        outlines = scene::allOutlines(*state.world);
    } else if (state.showColliders) {
        for (const ecs::Entity entity : selectedTrees(state)) {
            std::ranges::move(scene::outlinesOf(*state.world, entity), std::back_inserter(outlines));
        }
    }
    if (outlines.empty()) {
        return;
    }
    ImDrawList& list = *ImGui::GetWindowDrawList();
    list.PushClipRect(picture.corner, ImVec2{picture.corner.x + picture.size.x, picture.corner.y + picture.size.y},
                      true);
    for (const scene::ColliderOutline& outline : outlines) {
        const ImU32 color = outline.sensor ? kSensorColor : kColliderColor;
        for (std::size_t index = 0; picture.view3D && index + 1 < outline.in3D.size(); index += 2) {
            const auto from = picture.view3D->worldToScreen(outline.in3D.at(index));
            const auto to = picture.view3D->worldToScreen(outline.in3D.at(index + 1));
            if (from && to) {  // a segment that goes behind the camera is left out
                list.AddLine(picture.toWindow(*from), picture.toWindow(*to), color, 1.5F);
            }
        }
        for (std::size_t index = 0; picture.view2D && index + 1 < outline.in2D.size(); index += 2) {
            list.AddLine(picture.toWindow(picture.view2D->worldToScreen(outline.in2D.at(index))),
                         picture.toWindow(picture.view2D->worldToScreen(outline.in2D.at(index + 1))), color, 1.5F);
        }
    }
    list.PopClipRect();
}

namespace {
/// @brief Writes the name @p name of a bone next to its joint, at @p at.
void writeBone(ImDrawList& list, const std::string& name, ImVec2 at) {
    const ImVec2 place{at.x + 8.0F, at.y - 8.0F};
    list.AddText(ImVec2{place.x + 1.0F, place.y + 1.0F}, IM_COL32(0, 0, 0, 220), name.c_str());
    list.AddText(place, IM_COL32(255, 255, 255, 240), name.c_str());
}

/// @brief Draws @p bone over @p picture, with its name when it is the one chosen.
/// @return Where its joint is, in window units; none: it is behind the camera.
std::optional<ImVec2> drawBone(ImDrawList& list, const Picture& picture, const anim::BoneSegment& bone, bool chosen) {
    const auto from = picture.view3D ? picture.view3D->worldToScreen(bone.from) : std::nullopt;
    const auto to = picture.view3D ? picture.view3D->worldToScreen(bone.to) : std::nullopt;
    if (!from || !to) {
        return std::nullopt;
    }
    const ImU32 color = chosen ? kChosenBoneColor : kBoneColor;
    const ImVec2 joint = picture.toWindow(*to);
    list.AddLine(picture.toWindow(*from), joint, color, chosen ? 3.0F : 1.5F);
    list.AddCircleFilled(joint, chosen ? 4.5F : 2.5F, color);
    if (chosen) {
        writeBone(list, bone.name, joint);
    }
    return joint;
}
}  // namespace

void drawBones(const EditorState& state, const Picture& picture) {
    if (state.showBones) {
        drawBones(state, picture, selectedTrees(state));
    }
}

void drawBones(const EditorState& state, const Picture& picture, std::span<const ecs::Entity> entities) {
    if (!picture.view3D) {
        return;
    }
    ImDrawList& list = *ImGui::GetWindowDrawList();
    const ImVec2 end{picture.corner.x + picture.size.x, picture.corner.y + picture.size.y};
    list.PushClipRect(picture.corner, end, true);
    const ImVec2 mouse = ImGui::GetIO().MousePos;
    const bool hovered = ImGui::IsWindowHovered() && ImGui::IsMouseHoveringRect(picture.corner, end);
    float nearest = hovered ? kBoneReach : 0.0F;
    std::optional<std::pair<std::string, ImVec2>> named;  // the joint under the mouse
    for (const ecs::Entity entity : entities) {
        for (const anim::BoneSegment& bone : anim::bonesOf(*state.world, entity)) {
            const bool chosen = !state.selectedBone.empty() && bone.name == state.selectedBone;
            const std::optional<ImVec2> joint = drawBone(list, picture, bone, chosen);
            const float distance = joint && !chosen ? std::hypot(joint->x - mouse.x, joint->y - mouse.y) : kBoneReach;
            if (joint && distance < nearest) {
                nearest = distance;
                named = std::pair{bone.name, *joint};
            }
        }
    }
    if (named) {
        writeBone(list, named->first, named->second);
    }
    list.PopClipRect();
}

std::vector<contract::renderer::Lines3D> cameraLines(const EditorState& state,
                                                     const contract::renderer::IRenderer& renderer) {
    const glm::vec2 game = gameViewSize(state, renderer);
    std::vector<contract::renderer::Lines3D> lines;
    for (const ecs::Entity entity : selectedEntities(state)) {
        if (std::optional<contract::renderer::Lines3D> frustum =
                scene::cameraFrustum(*state.world, entity, game.x / game.y)) {
            lines.push_back(*std::move(frustum));
        }
    }
    return lines;
}

void drawCameraFrames(const EditorState& state, const contract::renderer::IRenderer& renderer, const Picture& picture) {
    if (!picture.view2D) {
        return;
    }
    const glm::vec2 game = gameViewSize(state, renderer);
    ImDrawList& list = *ImGui::GetWindowDrawList();
    list.PushClipRect(picture.corner, ImVec2{picture.corner.x + picture.size.x, picture.corner.y + picture.size.y},
                      true);
    for (const ecs::Entity entity : selectedEntities(state)) {
        const std::optional<std::array<glm::vec2, 4>> frame = scene::cameraFrame(*state.world, entity, game);
        if (!frame) {
            continue;
        }
        std::array<ImVec2, 4> corners;
        std::ranges::transform(*frame, corners.begin(), [&](const glm::vec2 corner) {
            return picture.toWindow(picture.view2D->worldToScreen(corner));
        });
        list.AddPolyline(corners.data(), static_cast<int>(corners.size()), kCameraColor, ImDrawFlags_Closed, 1.5F);
    }
    list.PopClipRect();
}

std::optional<CameraInset> findCameraInset(const EditorState& state, const contract::renderer::IRenderer& renderer,
                                           const Picture& picture) {
    if (!state.showCameraInset || state.previewsUsed.at(static_cast<std::size_t>(PreviewSlot::kCamera))) {
        return std::nullopt;
    }
    const ecs::Components& components = state.world->getComponents();
    const std::vector<ecs::Entity> selected = selectedEntities(state);
    const auto camera = std::ranges::find_if(selected, [&](const ecs::Entity entity) {
        return (renderer.supports3D() && components.get<graphics::Camera3D>(entity) != nullptr &&
                components.get<transform::GlobalTransform3D>(entity) != nullptr) ||
               (components.get<graphics::Camera2D>(entity) != nullptr &&
                components.get<transform::GlobalTransform2D>(entity) != nullptr);
    });
    if (camera == selected.end()) {
        return std::nullopt;
    }
    const glm::vec2 game = gameViewSize(state, renderer);
    const float width =
        std::min({kInsetWidest, kInsetShare * picture.size.x, kInsetShare * picture.size.y * game.x / game.y});
    const ImVec2 size{std::round(width), std::round(width * game.y / game.x)};
    if (std::min(size.x, size.y) < kInsetSmallest) {
        return std::nullopt;
    }
    return CameraInset{.camera = *camera,
                       .corner = {picture.corner.x + picture.size.x - size.x - kInsetMargin,
                                  picture.corner.y + picture.size.y - size.y - kInsetMargin},
                       .size = size,
                       .scale = picture.scale};
}

void drawCameraInset(EditorState& state, contract::renderer::IRenderer& renderer, const CameraInset& inset) {
    const ecs::Components& components = state.world->getComponents();
    const glm::uvec2 pixels{static_cast<std::uint32_t>(std::max(1.0F, std::round(inset.size.x * inset.scale))),
                            static_cast<std::uint32_t>(std::max(1.0F, std::round(inset.size.y * inset.scale)))};
    contract::renderer::ScenePreview preview{.size = pixels};
    const auto* camera2D = components.get<graphics::Camera2D>(inset.camera);
    const auto* pose2D = components.get<transform::GlobalTransform2D>(inset.camera);
    preview.world2D = camera2D != nullptr && pose2D != nullptr;
    if (preview.world2D) {
        preview.view = graphics::toView(*pose2D, *camera2D);
        // As much of the world as in the game, in fewer pixels.
        const float smaller = static_cast<float>(pixels.x) / gameViewSize(state, renderer).x;
        std::visit([smaller](auto& projection) { projection.zoom *= smaller; }, preview.view.projection);
    }
    const auto* camera3D = components.get<graphics::Camera3D>(inset.camera);
    const auto* pose3D = components.get<transform::GlobalTransform3D>(inset.camera);
    const bool in3D = renderer.supports3D() && camera3D != nullptr && pose3D != nullptr;
    if (in3D) {
        preview.view3D = graphics::toView(*pose3D, *camera3D);
    }
    const contract::renderer::TextureId texture =
        showPreview(state, renderer, PreviewSlot::kCamera, std::move(preview));
    if (texture == contract::renderer::TextureId{}) {
        return;
    }
    ImDrawList& list = *ImGui::GetWindowDrawList();
    const ImVec2 end{inset.corner.x + inset.size.x, inset.corner.y + inset.size.y};
    list.AddImage(ImTextureRef{gui::toImGuiTexture(texture)}, inset.corner, end);
    list.AddRect(inset.corner, end, ImGui::GetColorU32(ImGuiCol_Border), 0.0F, 0, 2.0F);
    const std::optional<ecs::Entity> anchor =
        state.prefab ? std::optional{state.prefab->anchor} : std::optional<ecs::Entity>{};
    const bool dark = in3D && !scene::isLit(*state.world, std::nullopt, anchor);
    const char* const label = dark ? "Camera (the scene has no light)" : "Camera";
    const ImVec2 text{inset.corner.x + 6.0F, inset.corner.y + 4.0F};
    list.AddText(ImVec2{text.x + 1.0F, text.y + 1.0F}, IM_COL32(0, 0, 0, 200), label);
    list.AddText(text, IM_COL32(255, 255, 255, 230), label);
}

}  // namespace aylo::editor::panels
