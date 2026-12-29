/*
** EPITECH PROJECT, 2026
** aylo
** File description:
** EditorCameraGizmoTests
*/

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <glm/ext/vector_float2.hpp>
#include <glm/ext/vector_float3.hpp>
#include <glm/ext/vector_float4.hpp>
#include <glm/ext/vector_uint2.hpp>
#include <glm/geometric.hpp>
#include <numbers>
#include <optional>

#include "aylo/contract/renderer/drawing/Lines3D.hpp"
#include "aylo/contract/renderer/view/CameraView.hpp"
#include "aylo/contract/renderer/view/CameraView3D.hpp"
#include "aylo/ecs/entity/Entity.hpp"
#include "aylo/ecs/world/World.hpp"
#include "editor/scene/CameraGizmo.hpp"
#include "plugins/graphics/Camera.hpp"
#include "plugins/transform/Transform.hpp"

using aylo::contract::renderer::Lines3D;
using aylo::editor::scene::cameraFrame;
using aylo::editor::scene::cameraFrustum;
using aylo::plugins::graphics::Camera2D;
using aylo::plugins::graphics::Camera3D;
using aylo::plugins::graphics::CameraProjection;
using aylo::plugins::transform::GlobalTransform2D;
using aylo::plugins::transform::GlobalTransform3D;

namespace {
/// @brief A world that knows the cameras and where they are.
aylo::ecs::World makeWorld() {
    aylo::ecs::World world;
    static_cast<void>(world.getComponents().registerType<Camera2D>());
    static_cast<void>(world.getComponents().registerType<Camera3D>());
    static_cast<void>(world.getComponents().registerType<GlobalTransform2D>());
    static_cast<void>(world.getComponents().registerType<GlobalTransform3D>());
    return world;
}

/// @brief Expects each point of @p frustum on the border of what @p camera shows from @p pose in a 1600x900 picture.
void expectOnTheBorder(const Lines3D& frustum, const GlobalTransform3D& pose, const Camera3D& camera) {
    const aylo::contract::renderer::CameraView3D shown{aylo::plugins::graphics::toView(pose, camera), glm::vec2{0.0F},
                                                       glm::uvec2{1600, 900}};
    ASSERT_EQ(frustum.points.size(), 24U);  // twelve segments: two rectangles and the four edges between them
    for (const glm::vec3& point : frustum.points) {
        const glm::vec3 placed{frustum.world * glm::vec4{point, 1.0F}};
        const float depth = glm::distance(glm::vec3{point.x, point.y, 0.0F}, point);
        EXPECT_TRUE(std::abs(depth - camera.nearPlane) < 1e-3F || std::abs(depth - camera.farPlane) < 1e-3F) << depth;
        // A little inside, or a rounding puts it out of the picture.
        const glm::vec3 inside =
            placed + (1e-3F * (glm::vec3{frustum.world * glm::vec4{0.0F, 0.0F, point.z, 1.0F}} - placed));
        const std::optional<glm::vec2> screen = shown.worldToScreen(inside);
        ASSERT_TRUE(screen.has_value());
        EXPECT_NEAR(std::min(screen->x, 1600.0F - screen->x), 0.0F, 2.0F);
        EXPECT_NEAR(std::min(screen->y, 900.0F - screen->y), 0.0F, 2.0F);
    }
}
}  // namespace

TEST(EditorCameraGizmo, SurroundsWhatACamera3DSees) {
    aylo::ecs::World world = makeWorld();
    // Turned a quarter around Y, and scaled: a camera has no scale in the game.
    const float half = std::numbers::sqrt2_v<float> / 2.0F;
    const GlobalTransform3D pose{
        .position = {1.0F, 2.0F, 3.0F}, .rotation = {0.0F, half, 0.0F, half}, .scale = {4.0F, 4.0F, 4.0F}};
    const Camera3D deep{.fieldOfView = 50.0F, .nearPlane = 0.5F, .farPlane = 20.0F};
    const Camera3D flat{
        .projection = CameraProjection::kOrthographic, .orthographicHeight = 6.0F, .nearPlane = 1.0F, .farPlane = 9.0F};
    for (const Camera3D& camera : {deep, flat}) {
        const aylo::ecs::Entity entity = world.spawn(pose, camera);
        const std::optional<Lines3D> frustum = cameraFrustum(world, entity, 1600.0F / 900.0F);
        ASSERT_TRUE(frustum.has_value());
        expectOnTheBorder(*frustum, pose, camera);
    }
}

TEST(EditorCameraGizmo, SurroundsWhatACamera2DShows) {
    aylo::ecs::World world = makeWorld();
    const GlobalTransform2D pose{.position = {100.0F, 50.0F}, .rotation = 0.5F};
    const Camera2D camera{.projection = {.zoom = 2.0F}};
    const aylo::ecs::Entity entity = world.spawn(pose, camera);
    const auto frame = cameraFrame(world, entity, {800.0F, 600.0F});
    ASSERT_TRUE(frame.has_value());
    const aylo::contract::renderer::CameraView shown{aylo::plugins::graphics::toView(pose, camera), glm::vec2{0.0F},
                                                     glm::uvec2{800, 600}};
    const std::array<glm::vec2, 4> corners{glm::vec2{0.0F}, glm::vec2{800.0F, 0.0F}, glm::vec2{800.0F, 600.0F},
                                           glm::vec2{0.0F, 600.0F}};
    for (std::size_t corner = 0; corner < corners.size(); ++corner) {
        EXPECT_LT(glm::distance(frame->at(corner), shown.screenToWorld(corners.at(corner))), 1e-2F);
    }
}

TEST(EditorCameraGizmo, ShowsNothingWithoutACameraInTheWorld) {
    aylo::ecs::World world = makeWorld();
    const aylo::ecs::Entity placed = world.spawn(GlobalTransform2D{}, GlobalTransform3D{});
    const aylo::ecs::Entity nowhere = world.spawn(Camera2D{}, Camera3D{});
    for (const aylo::ecs::Entity entity : {placed, nowhere}) {
        EXPECT_FALSE(cameraFrustum(world, entity, 1.0F).has_value());
        EXPECT_FALSE(cameraFrame(world, entity, {800.0F, 600.0F}).has_value());
    }
}
