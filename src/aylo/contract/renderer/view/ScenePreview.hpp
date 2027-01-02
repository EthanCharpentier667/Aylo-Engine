/*
** EPITECH PROJECT, 2026
** aylo
** File description:
** ScenePreview
*/

#pragma once

#include <cstddef>
#include <glm/ext/vector_float3.hpp>
#include <glm/ext/vector_uint2.hpp>
#include <optional>
#include <vector>

#include "aylo/contract/renderer/drawing/Light3D.hpp"
#include "aylo/contract/renderer/drawing/Lines3D.hpp"
#include "aylo/contract/renderer/view/View.hpp"
#include "aylo/contract/renderer/view/View3D.hpp"

namespace aylo::contract::renderer {

/// @brief How many pictures of the frame's world a tool may ask for (IRenderer::setScenePreview()).
inline constexpr std::size_t kMaxScenePreviews = 5;

/// @brief What lights the 3D world of a preview instead of the world's own lights: a tool's light, for a world that has
/// none yet.
struct PreviewLighting {
    std::vector<Light3D> lights;  ///< In the world's space, as IRenderer::setLights3D() takes them.
    glm::vec3 ambient{0.0F};      ///< Linear RGB that reaches every surface.
};

/// @brief Another picture of the frame's world, seen from another point of view, drawn into a texture of its own
/// (IRenderer::setScenePreview()): what a tool shows in a window of its own while the scene goes on showing the game.
/// @details It holds what is drawn in the world (sprites, texts, shapes, particles), not the overlay nor the meshes,
/// placed in its pixels at one world unit per pixel times the view's zoom. With a view3D, the 3D world (lines, static
/// meshes, and the preview's own lines) is drawn first from it, with the depth test, under the 2D world, as in the
/// scene, with shadows planned for the preview's own view. A renderer that draws no 3D ignores view3D, lines and
/// lighting.
struct ScenePreview {
    View view;                                ///< Where it looks at the 2D world from.
    glm::uvec2 size{0};                       ///< Its texture's size, in pixels; neither side 0.
    std::optional<View3D> view3D;             ///< Where it looks at the 3D world from; none: no 3D world.
    std::vector<Lines3D> lines;               ///< Lines in the 3D world drawn in the preview only (a tool's grid).
    bool world2D{true};                       ///< Whether the 2D world is drawn over the 3D one.
    std::optional<PreviewLighting> lighting;  ///< What lights its 3D world; none: the world's lights. A sky stays
                                              ///< drawn behind the world, without lighting it.
};

}  // namespace aylo::contract::renderer
