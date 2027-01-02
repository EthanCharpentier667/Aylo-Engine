/*
** EPITECH PROJECT, 2027
** aylo
** File description:
** ModelPicture
*/

#include "ModelPicture.hpp"

#include <imgui.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <glm/ext/vector_float2.hpp>
#include <glm/ext/vector_float3.hpp>
#include <glm/ext/vector_uint2.hpp>
#include <span>
#include <utility>
#include <vector>

#include "ScenePicture.hpp"
#include "ScenePreviews.hpp"
#include "aylo/contract/renderer/IRenderer.hpp"
#include "aylo/contract/renderer/drawing/Lines3D.hpp"
#include "aylo/contract/renderer/drawing/Texture.hpp"
#include "aylo/contract/renderer/view/ScenePreview.hpp"
#include "aylo/ecs/entity/Entity.hpp"
#include "editor/EditorState.hpp"
#include "editor/anim/AnimationPreview.hpp"
#include "editor/gui/GuiMesh.hpp"
#include "editor/gui/HeldMouse.hpp"
#include "editor/gui/Text.hpp"
#include "editor/scene/EditorLight.hpp"
#include "editor/scene/SceneCamera.hpp"

namespace aylo::editor::panels {
namespace {
constexpr int kGridHalf = 5;          ///< Grid lines on each side of the model.
constexpr float kFrameRadius = 1.2F;  ///< F frames a thing this big, around the model's middle.

/// @return @p length window units as pixels, at least 1.
std::uint32_t toPixels(float length, float scale) {
    return static_cast<std::uint32_t>(std::max(1.0F, std::round(length * scale)));
}

/// @return The ground under the model: a grid of one metre around @p origin, at its height.
std::vector<contract::renderer::Lines3D> groundGrid(glm::vec3 origin) {
    contract::renderer::Lines3D grid{.color = {0.45F, 0.45F, 0.5F, 1.0F}};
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

/// @brief Moves the camera of @p view, its picture @p height window units high.
void moveCamera(const ModelView& view, bool hovered, float height) {
    const ImGuiIO& io = ImGui::GetIO();
    scene::SceneCamera& camera = *view.camera;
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
        camera.pan(delta, height);
    }
    if (hovered && ImGui::IsKeyPressed(ImGuiKey_F, false)) {
        camera.frame(view.origin + glm::vec3{0.0F, 1.0F, 0.0F}, kFrameRadius);
    }
}
}  // namespace

bool drawModelPicture(EditorState& state, contract::renderer::IRenderer& renderer, const ModelView& view, ImVec2 size) {
    if (size.x < 1.0F || size.y < 1.0F) {
        return false;
    }
    if (!renderer.supports3D()) {
        gui::textDisabled("This renderer draws no 3D world.");
        return false;
    }
    const ImVec2 scale = ImGui::GetIO().DisplayFramebufferScale;
    const glm::uvec2 pixels{toPixels(size.x, scale.x), toPixels(size.y, scale.y)};
    // Alone: what lights the scene does not reach it.
    const contract::renderer::TextureId texture =
        showPreview(state, renderer, view.slot,
                    contract::renderer::ScenePreview{
                        .view = view.camera->view2D(scale.x),
                        .size = pixels,
                        .view3D = view.camera->view3D(),
                        .lines = groundGrid(view.origin),
                        .world2D = false,
                        .lighting = scene::lightingOf(state.editorLight, *state.world,
                                                      view.shown != nullptr ? view.shown->anchor : ecs::Entity{}),
                    });
    if (texture == contract::renderer::TextureId{}) {
        ImGui::Dummy(size);
        return false;
    }
    const ImVec2 corner = ImGui::GetCursorScreenPos();
    ImGui::Image(ImTextureRef{gui::toImGuiTexture(texture)}, size);
    if (state.showBones && view.shown != nullptr) {
        Picture picture{.corner = corner, .size = size, .scale = scale.x};
        picture.view3D.emplace(view.camera->view3D(), glm::vec2{0.0F}, pixels);
        drawBones(state, picture, std::span{&view.shown->animated, 1});
    }
    moveCamera(view, ImGui::IsItemHovered(), size.y);
    return true;
}

}  // namespace aylo::editor::panels
