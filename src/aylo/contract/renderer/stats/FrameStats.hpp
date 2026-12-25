/*
** EPITECH PROJECT, 2026
** aylo
** File description:
** FrameStats
*/

#pragma once

#include <cstdint>

namespace aylo::contract::renderer {

/// @brief What the last frame the renderer ended drew, for a tool that shows it (IRenderer::getFrameStats()).
struct FrameStats {
    std::uint32_t sprites{0};         ///< Sprites and glyphs drawn in the scene.
    std::uint32_t shapes{0};          ///< Shapes drawn in the scene.
    std::uint32_t overlayItems{0};    ///< Drawings of the overlay (IRenderer::drawOverlay()).
    std::uint32_t meshTriangles{0};   ///< Triangles of the meshes (IRenderer::drawMesh()).
    std::uint32_t textures{0};        ///< Textures alive.
    std::uint32_t modelParts{0};      ///< Parts of models (IRenderer::drawStaticMesh()) drawn in the scene's 3D view.
    std::uint32_t modelCalls{0};      ///< Draw calls they took: the parts that share a mesh and a material take one.
    std::uint64_t modelTriangles{0};  ///< Their triangles.
    std::uint32_t culledParts{0};     ///< Parts of models skipped there: their box is out of the view.
};

}  // namespace aylo::contract::renderer
