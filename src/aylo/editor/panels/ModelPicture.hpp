/*
** EPITECH PROJECT, 2027
** aylo
** File description:
** ModelPicture
*/

#pragma once

#include <imgui.h>

#include <glm/ext/vector_float3.hpp>

#include "ScenePreviews.hpp"

namespace aylo::editor::anim {
struct AnimationPreview;
}  // namespace aylo::editor::anim

namespace aylo::editor::scene {
struct SceneCamera;
}  // namespace aylo::editor::scene

/// @brief The picture of a model shown alone, which the Animation and the Animator panels share. Private to the panels.
namespace aylo::editor::panels {

/// @brief A model shown alone, and how it is seen.
struct ModelView {
    PreviewSlot slot;                     ///< The renderer's preview it is drawn in.
    scene::SceneCamera* camera;           ///< Its camera, which the mouse moves.
    glm::vec3 origin;                     ///< Where the model stands, on a grid.
    const anim::AnimationPreview* shown;  ///< The model; null: the grid alone.
};

/// @brief Draws @p view, @p size window units big, with the bones if the user wants them. The mouse moves its camera as
/// in the Scene panel: right or Alt + left to turn around the model, middle to pan, the wheel to come closer, F to
/// frame the model again.
/// @return Whether the picture is ImGui's last item, which a file may be dropped on.
bool drawModelPicture(EditorState& state, contract::renderer::IRenderer& renderer, const ModelView& view, ImVec2 size);

}  // namespace aylo::editor::panels
