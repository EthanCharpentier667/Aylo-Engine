/*
** EPITECH PROJECT, 2026
** aylo
** File description:
** ScenePreviews
*/

#pragma once

#include <imgui.h>

#include <cstdint>
#include <optional>
#include <span>
#include <vector>

#include "ScenePicture.hpp"
#include "aylo/contract/renderer/drawing/Lines3D.hpp"
#include "aylo/contract/renderer/drawing/Texture.hpp"
#include "aylo/contract/renderer/view/ScenePreview.hpp"
#include "aylo/ecs/entity/Entity.hpp"

namespace aylo::contract::renderer {
class IRenderer;
}  // namespace aylo::contract::renderer

namespace aylo::editor {
struct EditorState;
}  // namespace aylo::editor

namespace aylo::editor::panels {

/// @brief Which of the renderer's previews (IRenderer::setScenePreview()) a panel shows the world through: one each, so
/// that two panels in view show each their own.
enum class PreviewSlot : std::uint8_t {
    kScene,      ///< The Scene panel.
    kActor,      ///< The Actor tab in front.
    kAnimation,  ///< The Animation panel.
    kCamera,     ///< What the selected camera shows, over the first two.
    kPart,       ///< What the Animator panel plays alone.
};

/// @brief Asks the renderer for @p preview in @p slot this frame.
/// @return Its texture; none until the renderer made it.
contract::renderer::TextureId showPreview(EditorState& state, contract::renderer::IRenderer& renderer, PreviewSlot slot,
                                          contract::renderer::ScenePreview preview);

/// @brief Stops the previews no panel asked for this frame, and forgets which ones were: call it once the panels are
/// drawn.
void endPreviews(EditorState& state, contract::renderer::IRenderer& renderer);

/// @brief The button of the tool row that opens what the panel shows besides the world: the grid, the colliders, the
/// picture of the selected camera and the editor's light.
void drawViewButton(EditorState& state);

/// @brief Draws over @p picture the outlines of the colliders of what is selected, or of everything, as the user asked.
void drawColliders(const EditorState& state, const Picture& picture);

/// @brief Draws over @p picture, when it is 3D, the bones of the models selected, as the user asked (View, Bones): over
/// the models, which would hide them. The joint under the mouse is named, and the bone clicked in the Hierarchy.
void drawBones(const EditorState& state, const Picture& picture);
/// @brief Draws those of @p entities, whatever is selected.
void drawBones(const EditorState& state, const Picture& picture, std::span<const ecs::Entity> entities);

/// @return The lines, in the 3D world, of what each selected Camera3D sees.
[[nodiscard]] std::vector<contract::renderer::Lines3D> cameraLines(const EditorState& state,
                                                                   const contract::renderer::IRenderer& renderer);

/// @brief Draws over @p picture, when it is 2D, the rectangle each selected Camera2D shows.
void drawCameraFrames(const EditorState& state, const contract::renderer::IRenderer& renderer, const Picture& picture);

/// @brief The picture of a camera of the scene in the corner of a panel's.
struct CameraInset {
    ecs::Entity camera;  ///< The entity that has the camera.
    ImVec2 corner;       ///< Its top-left corner, in window units.
    ImVec2 size;         ///< Its size, in window units: the proportions of the game's picture.
    float scale{1.0F};   ///< Framebuffer pixels per window unit.

    /// @return Whether @p point (window units) is on it.
    [[nodiscard]] bool isUnder(ImVec2 point) const {
        return point.x >= corner.x && point.y >= corner.y && point.x < corner.x + size.x && point.y < corner.y + size.y;
    }
};

/// @return Where what the selected camera shows goes over @p picture; nothing when no camera is selected, or the user
/// hid it, or another panel shows it.
std::optional<CameraInset> findCameraInset(const EditorState& state, const contract::renderer::IRenderer& renderer,
                                           const Picture& picture);

/// @brief Draws what the camera of @p inset shows, with the light of the game.
void drawCameraInset(EditorState& state, contract::renderer::IRenderer& renderer, const CameraInset& inset);

}  // namespace aylo::editor::panels
