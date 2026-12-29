/*
** EPITECH PROJECT, 2026
** aylo
** File description:
** CameraGizmo
*/

#include "editor/scene/CameraGizmo.hpp"

#include <array>
#include <cmath>
#include <cstddef>
#include <glm/ext/vector_float2.hpp>
#include <glm/ext/vector_float3.hpp>
#include <glm/ext/vector_float4.hpp>
#include <optional>
#include <utility>
#include <variant>
#include <vector>

#include "aylo/contract/renderer/drawing/Lines3D.hpp"
#include "aylo/contract/renderer/view/View.hpp"
#include "aylo/contract/renderer/view/View3D.hpp"
#include "aylo/ecs/component/Components.hpp"
#include "aylo/ecs/entity/Entity.hpp"
#include "aylo/ecs/world/World.hpp"
#include "plugins/graphics/Camera.hpp"
#include "plugins/transform/Transform.hpp"
#include "plugins/transform/TransformMath.hpp"

namespace aylo::editor::scene {

namespace {

constexpr glm::vec4 kColor{0.85F, 0.85F, 0.85F, 1.0F};  ///< The lines of a camera.

/// @brief The rectangle a projection shows at one of its planes.
struct Plane {
    float distance;    ///< From the camera, along its -Z.
    float halfHeight;  ///< Half its height, in world units.
};

/// @return The near plane, then the far plane of @p projection.
std::array<Plane, 2> planesOf(const contract::renderer::Projection3D& projection) {
    if (const auto* flat = std::get_if<contract::renderer::Orthographic3D>(&projection)) {
        const float half = flat->height * 0.5F;
        return {Plane{.distance = flat->nearPlane, .halfHeight = half},
                Plane{.distance = flat->farPlane, .halfHeight = half}};
    }
    const auto& deep = std::get<contract::renderer::Perspective>(projection);
    const float slope = std::tan(deep.fieldOfView * 0.5F);
    return {Plane{.distance = deep.nearPlane, .halfHeight = deep.nearPlane * slope},
            Plane{.distance = deep.farPlane, .halfHeight = deep.farPlane * slope}};
}

/// @return The corners of @p plane in the camera's space, in order around it.
std::array<glm::vec3, 4> cornersOf(const Plane& plane, float aspect) {
    const float x = plane.halfHeight * aspect;
    const float y = plane.halfHeight;
    const float z = -plane.distance;
    return {glm::vec3{-x, -y, z}, glm::vec3{x, -y, z}, glm::vec3{x, y, z}, glm::vec3{-x, y, z}};
}

}  // namespace

std::optional<contract::renderer::Lines3D> cameraFrustum(const ecs::World& world, ecs::Entity camera, float aspect) {
    const ecs::Components& components = world.getComponents();
    const auto* seen = components.get<plugins::graphics::Camera3D>(camera);
    const auto* global = components.get<plugins::transform::GlobalTransform3D>(camera);
    if (seen == nullptr || global == nullptr) {
        return std::nullopt;
    }
    const std::array<Plane, 2> planes = planesOf(plugins::graphics::toView(*global, *seen).projection);
    const std::array<glm::vec3, 4> near = cornersOf(planes.front(), aspect);
    const std::array<glm::vec3, 4> far = cornersOf(planes.back(), aspect);
    std::vector<glm::vec3> points;
    for (std::size_t corner = 0; corner < near.size(); ++corner) {
        const std::size_t next = (corner + 1) % near.size();
        points.insert(points.end(),
                      {near.at(corner), near.at(next), far.at(corner), far.at(next), near.at(corner), far.at(corner)});
    }
    plugins::transform::GlobalTransform3D placed = *global;
    placed.scale = glm::vec3{1.0F};
    return contract::renderer::Lines3D{
        .points = std::move(points), .color = kColor, .world = plugins::transform::toMatrix(placed)};
}

std::optional<std::array<glm::vec2, 4>> cameraFrame(const ecs::World& world, ecs::Entity camera, glm::vec2 viewSize) {
    const ecs::Components& components = world.getComponents();
    const auto* seen = components.get<plugins::graphics::Camera2D>(camera);
    const auto* global = components.get<plugins::transform::GlobalTransform2D>(camera);
    if (seen == nullptr || global == nullptr || seen->projection.zoom <= 0.0F) {
        return std::nullopt;
    }
    const contract::renderer::View view = plugins::graphics::toView(*global, *seen);
    const glm::vec2 half = viewSize / (2.0F * seen->projection.zoom);
    const glm::vec2 right{std::cos(view.rotation), std::sin(view.rotation)};
    const glm::vec2 down{-right.y, right.x};
    const glm::vec2 x = half.x * right;
    const glm::vec2 y = half.y * down;
    return std::array{view.position - x - y, view.position + x - y, view.position + x + y, view.position - x + y};
}

}  // namespace aylo::editor::scene
