/*
** EPITECH PROJECT, 2026
** aylo
** File description:
** ShapeDrawing
*/

#pragma once

#include "aylo/contract/renderer/drawing/Shape.hpp"
#include "plugins/shape/Export.hpp"
#include "plugins/shape/ShapeRenderer.hpp"
#include "plugins/transform/Transform.hpp"

namespace aylo::plugins::shape {

/// @return What the renderer draws for @p shape at @p global: its sizes times the entity's scale.
[[nodiscard]] AYLO_PLUGIN_SHAPE_API contract::renderer::Shape toShape(const transform::GlobalTransform2D& global,
                                                                      const ShapeRenderer& shape);

}  // namespace aylo::plugins::shape
