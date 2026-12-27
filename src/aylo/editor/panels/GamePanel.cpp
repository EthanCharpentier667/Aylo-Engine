/*
** EPITECH PROJECT, 2026
** aylo
** File description:
** GamePanel
*/

#include <imgui.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <glm/ext/vector_float2.hpp>
#include <glm/ext/vector_uint2.hpp>
#include <optional>
#include <string_view>

#include "Notice.hpp"
#include "Panels.hpp"
#include "SceneActions.hpp"
#include "aylo/contract/renderer/IRenderer.hpp"
#include "aylo/contract/renderer/drawing/Texture.hpp"
#include "editor/EditorState.hpp"
#include "editor/gui/GameViewport.hpp"
#include "editor/gui/GuiMesh.hpp"
#include "editor/scene/CameraCheck.hpp"
#include "editor/scene/ObjectTemplates.hpp"

namespace aylo::editor::panels {

namespace {
/// @return @p length window units as framebuffer pixels, at least 1.
std::uint32_t toPixels(float length, float scale) {
    return static_cast<std::uint32_t>(std::max(1.0F, std::round(length * scale)));
}
/// @brief Says over the picture that no camera shows the game, with a button that adds one while a scene is edited.
void warnWithoutCamera(EditorState& state) {
    if (state.prefab) {
        return;  // an actor shown alone is in the world too, and is not part of the game's picture
    }
    const scene::ViewProblem problem = scene::checkCamera(*state.world);
    if (problem == scene::ViewProblem::kNone) {
        return;
    }
    const std::string_view detail = problem == scene::ViewProblem::kNoCamera3D
                                        ? "The scene has 3D things, and nothing looks at them."
                                        : "Nothing is drawn yet, and there is no camera to see the 3D world.";
    if (editedCapsule(state) == nullptr) {  // playing, or no scene to add one to
        static_cast<void>(drawNotice("No camera", detail));
        return;
    }
    static constexpr std::array<std::string_view, 1> kActions{"Add a camera"};
    if (drawNotice("No camera", detail, kActions)) {
        const auto camera = std::ranges::find(scene::getObjectTemplates(), "Camera 3D", &scene::ObjectTemplate::name);
        createObject(state, *camera, 0);
    }
}
}  // namespace

void drawGamePanel(EditorState& state, contract::renderer::IRenderer& renderer) {
    gui::GameViewport viewport;
    if (!state.showGame) {
        renderer.setSceneSize(std::nullopt);
        state.input->setViewport(viewport);
        return;
    }
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2{0.0F, 0.0F});
    const bool visible =
        ImGui::Begin("Game", &state.showGame, ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
    ImGui::PopStyleVar();
    const ImVec2 available = ImGui::GetContentRegionAvail();
    if (visible && available.x >= 1.0F && available.y >= 1.0F) {
        // The scene is drawn as big as the panel, so a pixel of the game is a pixel of the screen.
        const ImVec2 scale = ImGui::GetIO().DisplayFramebufferScale;
        viewport.sceneSize = {toPixels(available.x, scale.x), toPixels(available.y, scale.y)};
        renderer.setSceneSize(viewport.sceneSize);
        const contract::renderer::TextureId scene = renderer.getSceneTexture();
        if (scene != contract::renderer::TextureId{}) {
            allowNotice();
            ImGui::Image(ImTextureRef{gui::toImGuiTexture(scene)}, available);
            const ImVec2 corner = ImGui::GetItemRectMin();
            viewport.position = {corner.x, corner.y};
            viewport.size = {available.x, available.y};
            viewport.hovered = ImGui::IsItemHovered();
            viewport.focused = ImGui::IsWindowFocused();
            warnWithoutCamera(state);
        }
    } else {
        renderer.setSceneSize(std::nullopt);
    }
    ImGui::End();
    state.input->setViewport(viewport);
}

}  // namespace aylo::editor::panels
