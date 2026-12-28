/*
** EPITECH PROJECT, 2026
** aylo
** File description:
** EditorIsolationTests
*/

#include <gtest/gtest.h>

#include <cstdint>
#include <optional>
#include <string>
#include <utility>

#include "aylo/ecs/app/App.hpp"
#include "aylo/ecs/command/Commands.hpp"
#include "aylo/ecs/component/ComponentTraits.hpp"
#include "aylo/ecs/component/Components.hpp"
#include "aylo/ecs/hierarchy/Parent.hpp"
#include "aylo/ecs/resource/Resources.hpp"
#include "aylo/ecs/world/World.hpp"
#include "editor/scene/Extent.hpp"
#include "editor/scene/Isolation.hpp"
#include "editor/scene/Picking.hpp"
#include "editor/scene/SceneCamera.hpp"
#include "editor/scene/SceneEdit.hpp"
#include "plugins/capsule/Capsule.hpp"
#include "plugins/capsule/CapsulePlugin.hpp"
#include "plugins/capsule/CapsuleSpawn.hpp"
#include "plugins/capsule/Capsules.hpp"
#include "plugins/graphics/Camera.hpp"
#include "plugins/mesh/MeshAssets.hpp"
#include "plugins/mesh/MeshRenderer.hpp"
#include "plugins/transform/Transform.hpp"
#include "plugins/transform/TransformPlugin.hpp"

namespace {
namespace capsule = aylo::plugins::capsule;
namespace scene = aylo::editor::scene;
using aylo::plugins::transform::GlobalTransform2D;
using aylo::plugins::transform::Transform2D;
using aylo::plugins::transform::Transform3D;

/// @brief An App with the transform and capsule plugins, and a turret at (50, 20) with a muzzle.
class IsolationTest : public ::testing::Test {
  protected:
    void SetUp() override {
        app.addPlugin(aylo::plugins::transform::TransformPlugin{});
        app.addPlugin(capsule::CapsulePlugin{});
        scene::addHoldActorSystem(app);
        app.finishPlugins();
        static_cast<void>(app.getWorld().getComponents().registerType<aylo::plugins::graphics::Camera2D>());
        capsule::Capsule turret{"actors/turret.actor"};
        turret.editNode(0).values.set(app.getWorld().getComponents(), Transform2D{.position = {50.0F, 20.0F}});
        static_cast<void>(turret.addNode("Muzzle", 0));
        app.getWorld().getResources().getMut<capsule::Capsules>()->define(std::move(turret));
    }

    aylo::ecs::World& world() { return app.getWorld(); }

    const capsule::CapsuleId turretId = capsule::CapsuleId::fromPath("actors/turret.actor");
    aylo::ecs::App app;
};
}  // namespace

TEST_F(IsolationTest, SpawnsTheCapsuleUnderAnAnchorFarFromTheGame) {
    std::string error;
    const std::optional<scene::Isolation> isolation = scene::isolate(world(), turretId, error);
    ASSERT_TRUE(isolation.has_value()) << error;
    EXPECT_EQ(isolation->capsule, turretId);
    EXPECT_EQ(world().getComponents().get<Transform2D>(isolation->anchor)->position, scene::kIsolatedOrigin);
    EXPECT_EQ(world().getComponents().get<aylo::ecs::Parent>(isolation->root)->entity, isolation->anchor);
    EXPECT_EQ(world().getComponents().get<Transform2D>(isolation->root)->position, glm::vec2(50.0F, 20.0F));
}

TEST_F(IsolationTest, LooksAtTheCapsulesRoot) {
    std::string error;
    const std::optional<scene::Isolation> isolation = scene::isolate(world(), turretId, error);
    ASSERT_TRUE(isolation.has_value()) << error;
    app.runFrame();  // the global transforms
    EXPECT_EQ(scene::centerOf(world(), *isolation), scene::kIsolatedOrigin)
        << "where an instance goes by default does not move the actor in its tab";
}

TEST_F(IsolationTest, AnActorWhoseRootHasNoTransformIsNotInTheScene) {
    aylo::ecs::Components& components = world().getComponents();
    capsule::Capsule bare{"actors/bare.actor"};
    bare.editNode(bare.addNode("Ball", 0)).values.set(components, Transform3D{.position = {0.0F, 1.0F, 0.0F}});
    world().getResources().getMut<capsule::Capsules>()->define(std::move(bare));
    const auto id = capsule::CapsuleId::fromPath("actors/bare.actor");
    std::string error;
    const std::optional<scene::Isolation> isolation = scene::isolate(world(), id, error);
    ASSERT_TRUE(isolation.has_value()) << error;
    EXPECT_EQ(isolation->world, scene::SceneMode::k3D);
    const auto ball = [&] {
        const auto& actor = *world().getResources().get<capsule::Capsules>()->find(id);
        return components.get<aylo::plugins::transform::GlobalTransform3D>(*scene::entityOfNode(world(), actor, 1))
            ->position;
    };
    app.runFrame();
    EXPECT_EQ(ball(), scene::kIsolatedOrigin3D + glm::vec3(0.0F, 1.0F, 0.0F));
    scene::respawn(world(), id);  // an edit gives the root its capsule's values again
    app.runFrame();
    app.runFrame();
    EXPECT_EQ(ball(), scene::kIsolatedOrigin3D + glm::vec3(0.0F, 1.0F, 0.0F));
}

TEST_F(IsolationTest, TheRootKeepsItsRotationAndScale) {
    aylo::ecs::Components& components = world().getComponents();
    capsule::Capsule tall{"actors/tall.actor"};
    tall.editNode(0).values.set(components, Transform3D{.position = {9.0F, 9.0F, 9.0F}, .scale = {1.0F, 4.0F, 1.0F}});
    world().getResources().getMut<capsule::Capsules>()->define(std::move(tall));
    std::string error;
    const auto isolation = scene::isolate(world(), capsule::CapsuleId::fromPath("actors/tall.actor"), error);
    ASSERT_TRUE(isolation.has_value()) << error;
    app.runFrame();
    const auto* pose = components.get<aylo::plugins::transform::GlobalTransform3D>(isolation->root);
    EXPECT_EQ(pose->position, scene::kIsolatedOrigin3D);
    EXPECT_EQ(pose->scale, glm::vec3(1.0F, 4.0F, 1.0F));
}

TEST_F(IsolationTest, DespawnsWhatItSpawnedWhenItEnds) {
    std::string error;
    const std::optional<scene::Isolation> isolation = scene::isolate(world(), turretId, error);
    ASSERT_TRUE(isolation.has_value()) << error;
    const std::size_t before = world().getEntityCount();
    EXPECT_EQ(before, 3U);  // the anchor, the turret and its muzzle
    scene::endIsolation(world(), *isolation);
    EXPECT_EQ(world().getEntityCount(), 0U);
}

TEST_F(IsolationTest, TellsWhyACapsuleCannotBeIsolated) {
    std::string error;
    EXPECT_FALSE(scene::isolate(world(), capsule::CapsuleId::fromPath("actors/missing.actor"), error).has_value());
    EXPECT_FALSE(error.empty());
}

TEST_F(IsolationTest, AnActorIn2DIsFramedAtItsRoot) {
    std::string error;
    const std::optional<scene::Isolation> isolation = scene::isolate(world(), turretId, error);
    ASSERT_TRUE(isolation.has_value()) << error;
    scene::ActorView view;
    scene::frameActor(world(), *isolation, view);
    EXPECT_FALSE(view.framed) << "not placed before a frame";
    app.runFrame();
    scene::frameActor(world(), *isolation, view);
    EXPECT_TRUE(view.framed);
    EXPECT_EQ(view.camera.mode, scene::SceneMode::k2D);
    EXPECT_EQ(view.camera.center, scene::kIsolatedOrigin);
}

TEST_F(IsolationTest, AnEmptyActorOpensInTheWorldItsTabShows) {
    world().getResources().getMut<capsule::Capsules>()->define(capsule::Capsule{"actors/empty.actor"});
    std::string error;
    const auto isolation = scene::isolate(world(), capsule::CapsuleId::fromPath("actors/empty.actor"), error);
    ASSERT_TRUE(isolation.has_value()) << error;
    EXPECT_EQ(isolation->world, std::nullopt);
    app.runFrame();
    scene::ActorView view{.camera = {.mode = scene::SceneMode::k3D}};
    scene::frameActor(world(), *isolation, view);
    EXPECT_EQ(view.camera.mode, scene::SceneMode::k3D);
    EXPECT_TRUE(view.framed);
}

TEST_F(IsolationTest, AnActorIn3DIsFramedWholeOnceItsModelsAreLoaded) {
    namespace mesh = aylo::plugins::mesh;
    aylo::ecs::Components& components = world().getComponents();
    static_cast<void>(components.registerType<mesh::MeshRenderer>());
    mesh::MeshAssets meshes;
    const auto tower = meshes.load("models/tower.glb");
    app.insertResource(std::move(meshes));
    capsule::Capsule lamp{"actors/lamp.actor"};
    lamp.editNode(0).values.set(components, Transform3D{.position = {3.0F, 0.0F, 0.0F}});
    lamp.editNode(lamp.addNode("Tower", 0)).values.set(components, Transform3D{.scale = glm::vec3{2.0F}});
    lamp.editNode(1).values.set(components, mesh::MeshRenderer{.mesh = tower});
    world().getResources().getMut<capsule::Capsules>()->define(std::move(lamp));

    std::string error;
    const std::optional<scene::Isolation> isolation =
        scene::isolate(world(), capsule::CapsuleId::fromPath("actors/lamp.actor"), error);
    ASSERT_TRUE(isolation.has_value()) << error;
    EXPECT_TRUE(scene::isIn3D(world(), isolation->root));
    app.runFrame();
    scene::ActorView view;
    scene::frameActor(world(), *isolation, view);
    EXPECT_EQ(view.camera.mode, scene::SceneMode::k3D);
    EXPECT_FALSE(view.framed) << "how big its model is, is not known yet";

    mesh::MeshAssets::Entry& entry = *world().getResources().getMut<mesh::MeshAssets>()->getMut(tower);
    entry.state = mesh::MeshState::kLoaded;
    entry.bounds = {.min = {-1.0F, 0.0F, -1.0F}, .max = {1.0F, 8.0F, 1.0F}};
    scene::frameActor(world(), *isolation, view);
    EXPECT_TRUE(view.framed);
    EXPECT_EQ(view.camera.pivot, scene::kIsolatedOrigin3D + glm::vec3(0.0F, 8.0F, 0.0F));
    EXPECT_GT(view.camera.distance, 16.0F) << "far enough for its 16 units of height";

    const float distance = view.camera.distance = 5.0F;
    scene::frameActor(world(), *isolation, view);
    EXPECT_EQ(view.camera.distance, distance) << "framed once: the camera is then the user's";
}

TEST_F(IsolationTest, TheActorShownAloneIsTheOneEditedWhateverTheGameSpawned) {
    const auto* capsules = world().getResources().get<capsule::Capsules>();
    aylo::ecs::Commands commands{world()};
    static_cast<void>(capsule::spawnCapsule(commands, *capsules, turretId));
    commands.flush();
    std::string error;
    const std::optional<scene::Isolation> isolation = scene::isolate(world(), turretId, error);
    ASSERT_TRUE(isolation.has_value()) << error;
    EXPECT_EQ(scene::rootOf(world(), *capsules->find(turretId)), isolation->root);
}
