/*
** EPITECH PROJECT, 2026
** aylo
** File description:
** EditorViewsTests
*/

#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <glm/ext/vector_float2.hpp>
#include <glm/ext/vector_float3.hpp>
#include <glm/geometric.hpp>
#include <optional>
#include <variant>
#include <vector>

#include "aylo/contract/renderer/view/ScenePreview.hpp"
#include "aylo/contract/renderer/view/View3D.hpp"
#include "aylo/ecs/entity/Entity.hpp"
#include "aylo/ecs/world/World.hpp"
#include "editor/scene/ColliderOutline.hpp"
#include "editor/scene/EditorLight.hpp"
#include "plugins/graphics/Camera.hpp"
#include "plugins/graphics/Light.hpp"
#include "plugins/physics/Collider.hpp"
#include "plugins/physics/Collider3D.hpp"
#include "plugins/transform/Transform.hpp"

namespace scene = aylo::editor::scene;
namespace physics = aylo::plugins::physics;
using aylo::plugins::graphics::Environment3D;
using aylo::plugins::graphics::Light3D;
using aylo::plugins::graphics::LightKind;
using aylo::plugins::transform::GlobalTransform2D;
using aylo::plugins::transform::GlobalTransform3D;

namespace {
/// @return A world that knows the components these tests use.
aylo::ecs::World makeWorld() {
    aylo::ecs::World world;
    static_cast<void>(world.getComponents().registerType<Light3D>());
    static_cast<void>(world.getComponents().registerType<Environment3D>());
    static_cast<void>(world.getComponents().registerType<GlobalTransform2D>());
    static_cast<void>(world.getComponents().registerType<GlobalTransform3D>());
    static_cast<void>(world.getComponents().registerType<physics::Collider>());
    static_cast<void>(world.getComponents().registerType<physics::Collider3D>());
    return world;
}

/// @return The farthest of @p points from @p center.
float reachOf(const std::vector<glm::vec3>& points, glm::vec3 center) {
    float reach = 0.0F;
    for (const glm::vec3 point : points) {
        reach = std::max(reach, glm::length(point - center));
    }
    return reach;
}
}  // namespace

TEST(EditorLight, IsUsedOnlyWhileTheSceneHasNoLight) {
    aylo::ecs::World world = makeWorld();
    const scene::EditorLight light;
    const auto lighting = scene::lightingOf(light, world, std::nullopt);
    ASSERT_TRUE(lighting);
    ASSERT_EQ(lighting->lights.size(), 1U);
    EXPECT_LT(lighting->lights.front().direction.y, 0.0F);  // from above
    EXPECT_NEAR(glm::length(lighting->lights.front().direction), 1.0F, 1e-5F);

    world.spawn(Light3D{.kind = LightKind::kPoint, .enabled = false});
    world.spawn(Environment3D{});  // no ambient, no sky: as dark as nothing
    EXPECT_TRUE(scene::lightingOf(light, world, std::nullopt));
    world.spawn(Light3D{.kind = LightKind::kPoint});
    EXPECT_FALSE(scene::lightingOf(light, world, std::nullopt));
}

TEST(EditorLight, ASkyLightsTheScene) {
    aylo::ecs::World world = makeWorld();
    world.spawn(Environment3D{.skyGradient = true});
    EXPECT_TRUE(scene::isLit(world, std::nullopt));
}

TEST(EditorLight, AlwaysAndNeverDoNotLookAtTheScene) {
    aylo::ecs::World world = makeWorld();
    EXPECT_FALSE(scene::lightingOf({.mode = scene::EditorLightMode::kNever}, world, std::nullopt));
    world.spawn(Light3D{.kind = LightKind::kDirectional});
    EXPECT_TRUE(scene::lightingOf({.mode = scene::EditorLightMode::kAlways}, world, std::nullopt));
}

TEST(EditorLight, AnActorAloneIsLitByItsOwnLampsAndTheSunOfTheScene) {
    aylo::ecs::World world = makeWorld();
    const aylo::ecs::Entity anchor = world.spawn(GlobalTransform3D{});
    world.spawn(Light3D{.kind = LightKind::kPoint});  // a lamp of the scene, far from the actor
    EXPECT_FALSE(scene::isLit(world, anchor, anchor));
    const aylo::ecs::Entity lamp = world.spawn(Light3D{.kind = LightKind::kSpot});
    world.setParent(lamp, anchor);
    EXPECT_TRUE(scene::isLit(world, anchor, anchor));
    world.despawn(lamp);
    world.spawn(Light3D{.kind = LightKind::kDirectional});
    EXPECT_TRUE(scene::isLit(world, anchor, anchor));
}

TEST(EditorLight, TheLampOfAnActorAloneDoesNotLightTheScene) {
    aylo::ecs::World world = makeWorld();
    const aylo::ecs::Entity anchor = world.spawn(GlobalTransform3D{});
    world.setParent(world.spawn(Light3D{.kind = LightKind::kPoint}), anchor);
    EXPECT_FALSE(scene::isLit(world, std::nullopt, anchor));
}

TEST(ColliderOutline, FollowsThePoseAndNotTheScale) {
    aylo::ecs::World world = makeWorld();
    const aylo::ecs::Entity box =
        world.spawn(GlobalTransform3D{.position = {5.0F, 0.0F, 0.0F}, .scale = {3.0F, 3.0F, 3.0F}},
                    physics::Collider3D{
                        .shape = physics::Shape3DType::kBox, .size = {2.0F, 4.0F, 6.0F}, .offset = {0.0F, 1.0F, 0.0F}});
    const std::vector<scene::ColliderOutline> outlines = scene::outlinesOf(world, box);
    ASSERT_EQ(outlines.size(), 1U);
    EXPECT_EQ(outlines.front().in3D.size(), 24U);  // twelve edges
    EXPECT_TRUE(outlines.front().in2D.empty());
    for (const glm::vec3 point : outlines.front().in3D) {
        EXPECT_FLOAT_EQ(std::abs(point.x - 5.0F), 1.0F);
        EXPECT_FLOAT_EQ(std::abs(point.y - 1.0F), 2.0F);
        EXPECT_FLOAT_EQ(std::abs(point.z), 3.0F);
    }
}

TEST(ColliderOutline, RoundShapesReachAsFarAsTheirSizes) {
    aylo::ecs::World world = makeWorld();
    const aylo::ecs::Entity sphere =
        world.spawn(GlobalTransform3D{},
                    physics::Collider3D{.shape = physics::Shape3DType::kSphere, .radius = 2.0F, .sensor = true});
    const aylo::ecs::Entity capsule =
        world.spawn(GlobalTransform3D{},
                    physics::Collider3D{.shape = physics::Shape3DType::kCapsule, .radius = 0.5F, .halfHeight = 1.0F});
    const std::vector<scene::ColliderOutline> round = scene::outlinesOf(world, sphere);
    ASSERT_EQ(round.size(), 1U);
    EXPECT_TRUE(round.front().sensor);
    EXPECT_NEAR(reachOf(round.front().in3D, glm::vec3{0.0F}), 2.0F, 1e-4F);
    EXPECT_NEAR(reachOf(scene::outlinesOf(world, capsule).front().in3D, glm::vec3{0.0F}), 1.5F, 1e-4F);
    EXPECT_EQ(scene::allOutlines(world).size(), 2U);
}

TEST(ColliderOutline, TurnsInThe2DWorld) {
    aylo::ecs::World world = makeWorld();
    const aylo::ecs::Entity plank =
        world.spawn(GlobalTransform2D{.position = {10.0F, 20.0F}, .rotation = 1.5707964F},
                    physics::Collider{.shape = physics::ShapeType::kBox, .size = {8.0F, 2.0F}});
    const std::vector<scene::ColliderOutline> outlines = scene::outlinesOf(world, plank);
    ASSERT_EQ(outlines.size(), 1U);
    ASSERT_EQ(outlines.front().in2D.size(), 8U);
    for (const glm::vec2 point : outlines.front().in2D) {
        EXPECT_NEAR(std::abs(point.x - 10.0F), 1.0F, 1e-4F);
        EXPECT_NEAR(std::abs(point.y - 20.0F), 4.0F, 1e-4F);
    }
}

TEST(ColliderOutline, IsEmptyWithoutThePhysicsPlugin) {
    aylo::ecs::World world;
    const aylo::ecs::Entity entity = world.spawn();
    EXPECT_TRUE(scene::outlinesOf(world, entity).empty());
    EXPECT_TRUE(scene::allOutlines(world).empty());
    EXPECT_TRUE(scene::isCollider("aylo.Collider3D"));
    EXPECT_FALSE(scene::isCollider("aylo.RigidBody"));
}

TEST(CameraView, TheAngleAndThePlanesStayInWhatAProjectionTakes) {
    const auto view = aylo::plugins::graphics::toView(
        GlobalTransform3D{.position = {1.0F, 2.0F, 3.0F}},
        aylo::plugins::graphics::Camera3D{.fieldOfView = 300.0F, .nearPlane = 0.0F, .farPlane = -1.0F});
    const auto& perspective = std::get<aylo::contract::renderer::Perspective>(view.projection);
    EXPECT_EQ(view.position, (glm::vec3{1.0F, 2.0F, 3.0F}));
    EXPECT_LT(perspective.fieldOfView, 3.1416F);
    EXPECT_GT(perspective.nearPlane, 0.0F);
    EXPECT_GT(perspective.farPlane, perspective.nearPlane);
}
