/*
** EPITECH PROJECT, 2026
** aylo
** File description:
** Picture
*/

#pragma once

#include <glm/ext/vector_uint2.hpp>
#include <vector>

#include "aylo/contract/renderer/drawing/Color.hpp"
#include "aylo/contract/renderer/drawing/Light3D.hpp"
#include "aylo/contract/renderer/drawing/Shape.hpp"
#include "aylo/contract/renderer/drawing/Sprite.hpp"
#include "aylo/contract/renderer/drawing/StaticMesh.hpp"
#include "aylo/contract/renderer/shaders/CompiledShader.hpp"
#include "aylo/contract/renderer/view/View.hpp"
#include "aylo/contract/renderer/view/View3D.hpp"

namespace aylo::contract::renderer {

/// @brief A model of a Picture.
struct PictureModel {
    StaticMeshDraw draw;                    ///< What and where; its partMaterials and joints are not read.
    std::vector<MaterialId> partMaterials;  ///< What StaticMeshDraw::partMaterials is, kept with the picture.
};

/// @brief A picture of a few things that are not in the frame's world, drawn into a texture that is kept
/// (IRenderer::drawPicture()): the thumbnail of an asset, the preview of a material.
/// @details It has its own lights, and shows nothing of the scene. The models are drawn first, through view3D and with
/// the depth test, then the sprites, then the shapes, through view, at one world unit per pixel times its zoom. No
/// shadow is cast in it, and no sky is drawn.
struct Picture {
    glm::uvec2 size{0};                        ///< Its texture's size, in pixels; neither side 0.
    Color background{0.0F, 0.0F, 0.0F, 1.0F};  ///< What is behind everything, linear.
    View3D view3D;                             ///< Where the models are seen from.
    std::vector<PictureModel> models;          ///< The models, in the order they are drawn.
    std::vector<Light3D> lights;               ///< What lights them; none: they are drawn unlit.
    Environment3D environment;                 ///< Their ambient light; its sky and shadows are not read.
    View view;                                 ///< Where the sprites and the shapes are seen from.
    std::vector<Sprite> sprites;               ///< The sprites, the last one on top.
    std::vector<Shape> shapes;                 ///< The shapes, over the sprites, the last one on top.
};

}  // namespace aylo::contract::renderer
