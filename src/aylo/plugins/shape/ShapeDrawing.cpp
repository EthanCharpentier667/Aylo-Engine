/*
** EPITECH PROJECT, 2026
** aylo
** File description:
** ShapeDrawing
*/

#include "plugins/shape/ShapeDrawing.hpp"

#include <cmath>
#include <glm/ext/vector_float2.hpp>

#include "aylo/contract/renderer/drawing/Shape.hpp"
#include "plugins/shape/ShapeRenderer.hpp"
#include "plugins/transform/Transform.hpp"

namespace aylo::plugins::shape {

contract::renderer::Shape toShape(const transform::GlobalTransform2D& global, const ShapeRenderer& shape) {
    const float cosine = std::cos(global.rotation);
    const float sine = std::sin(global.rotation);
    const glm::vec2 end = shape.end * global.scale;
    return contract::renderer::Shape{
        .kind = shape.kind,
        .position = global.position,
        .end = global.position + glm::vec2{(end.x * cosine) - (end.y * sine), (end.x * sine) + (end.y * cosine)},
        .size = shape.size * global.scale,
        .radius = shape.radius * global.scale.x,
        .halfHeight = shape.halfHeight * global.scale.x,
        .cornerRadius = shape.cornerRadius * global.scale.x,
        .rotation = global.rotation,
        .fillColor = shape.fillColor,
        .outlineColor = shape.outlineColor,
        .outlineThickness = shape.outlineThickness * global.scale.x,
        .blend = shape.blend};
}

}  // namespace aylo::plugins::shape
