/*
** EPITECH PROJECT, 2026
** aylo
** File description:
** ScenePicture
*/

#pragma once

#include <imgui.h>

#include <glm/ext/vector_float2.hpp>
#include <optional>

#include "aylo/contract/renderer/view/CameraView.hpp"
#include "aylo/contract/renderer/view/CameraView3D.hpp"

namespace aylo::editor::panels {

/// @brief The picture the Scene panel or an Actor tab shows, and how to go between its points and the world.
struct Picture {
    ImVec2 corner;                                           ///< Its top-left corner, in window units.
    ImVec2 size;                                             ///< Its size, in window units.
    float scale{1.0F};                                       ///< Framebuffer pixels per window unit.
    std::optional<contract::renderer::CameraView3D> view3D;  ///< 3D: its view.
    std::optional<contract::renderer::CameraView> view2D;    ///< 2D: its view.

    /// @return Where @p point (window units) is in the picture's framebuffer pixels.
    [[nodiscard]] glm::vec2 toPixels(ImVec2 point) const {
        return {(point.x - corner.x) * scale, (point.y - corner.y) * scale};
    }
    /// @return Where @p pixels of the picture are in window units.
    [[nodiscard]] ImVec2 toWindow(glm::vec2 pixels) const {
        return {corner.x + (pixels.x / scale), corner.y + (pixels.y / scale)};
    }
};

}  // namespace aylo::editor::panels
