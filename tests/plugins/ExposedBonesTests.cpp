/*
** EPITECH PROJECT, 2026
** aylo
** File description:
** ExposedBonesTests
*/

#include <gtest/gtest.h>

#include <cmath>
#include <glm/ext/matrix_float4x4.hpp>
#include <glm/ext/quaternion_float.hpp>
#include <glm/ext/quaternion_trigonometric.hpp>
#include <glm/ext/vector_float3.hpp>
#include <glm/ext/vector_float4.hpp>
#include <glm/geometric.hpp>
#include <numbers>

#include "SkinnedModels.hpp"
#include "TestModels.hpp"
#include "aylo/ecs/app/App.hpp"
#include "aylo/ecs/entity/Entity.hpp"
#include "aylo/ecs/entity/Name.hpp"
#include "aylo/ecs/hierarchy/Parent.hpp"
#include "aylo/ecs/schedule/RunMode.hpp"
#include "aylo/model/Skeleton.hpp"
#include "core/asset/AssetId.hpp"
#include "plugins/AssetDirectory.hpp"
#include "plugins/animation/AnimationAssets.hpp"
#include "plugins/animation/AnimationPlugin.hpp"
#include "plugins/animation/Animator.hpp"
#include "plugins/animation/Bone.hpp"
#include "plugins/transform/Transform.hpp"
#include "plugins/transform/TransformPlugin.hpp"

namespace {
using aylo::core::asset::AssetId;
using aylo::ecs::Entity;
using aylo::plugins::animation::Animator;
using aylo::plugins::animation::AnimatorPose;
using aylo::plugins::animation::Bone;
using aylo::plugins::animation::boneId;
using aylo::plugins::animation::transformOf;
using aylo::plugins::transform::GlobalTransform3D;
using aylo::plugins::transform::Transform3D;

/// @brief Expects @p actual and @p expected to be the same quaternion, x, y, z, w, either sign.
void expectSameRotation(const glm::vec4& actual, const glm::vec4& expected) {
    EXPECT_NEAR(std::abs(glm::dot(actual, expected)), 1.0F, 1e-4F)
        << actual.x << ' ' << actual.y << ' ' << actual.z << ' ' << actual.w;
}

/// @brief A server App with the transforms and the animation plugin, and the skinned bar (bones Root and Tip) on an
/// entity placed at (5, 0, 0), its Tip exposed.
struct BarApp {
    aylo::test::plugins::AssetsFolder folder;
    aylo::ecs::App app{aylo::ecs::RunMode::kServer};
    Entity bar;

    BarApp() {
        folder.write("models/bar.glb", aylo::test::plugins::bytesOf(aylo::test::plugins::kSkinnedBarGlb));
        app.insertResource(aylo::plugins::AssetDirectory{.path = folder.root()});
        app.addPlugin(aylo::plugins::transform::TransformPlugin{});
        app.addPlugin(aylo::plugins::animation::AnimationPlugin{});
        const AssetId model =
            app.getWorld().getResources().getMut<aylo::plugins::animation::AnimationAssets>()->load("models/bar.glb");
        bar = app.getWorld().spawn();
        app.getWorld().getComponents().add(bar, Transform3D{.position = {5.0F, 0.0F, 0.0F}});
        app.getWorld().getComponents().add(bar, Animator{.skeleton = model, .exposedBones = {boneId("Tip")}});
    }

    /// @return The entity of the exposed bone named @p name, or a null entity.
    [[nodiscard]] Entity boneEntity(std::string_view name) {
        const auto pose = app.getWorld().getComponents().get<AnimatorPose>(bar);
        if (!pose) {
            return {};
        }
        for (const auto& exposed : pose->exposed) {
            if (exposed.name == boneId(name) && app.getWorld().isAlive(exposed.entity)) {
                return exposed.entity;
            }
        }
        return {};
    }

    /// @return The model-space matrix of the bone named @p name in the bar's pose.
    [[nodiscard]] glm::mat4 modelOf(std::string_view name) {
        const auto pose = app.getWorld().getComponents().get<AnimatorPose>(bar);
        const auto index = pose->skeleton->skeleton.find(name);
        return pose->model.at(*index);
    }
};
}  // namespace

TEST(ExposedBones, TransformOfTakesAMatrixApart) {
    const glm::quat turn = glm::angleAxis(0.7F, glm::normalize(glm::vec3{1.0F, 2.0F, 0.5F}));
    const glm::mat4 matrix = aylo::model::composeTransform({1.0F, -2.0F, 3.0F}, turn, {2.0F, 0.5F, 1.5F});

    const Transform3D parts = transformOf(matrix);

    EXPECT_NEAR(glm::distance(parts.position, glm::vec3{1.0F, -2.0F, 3.0F}), 0.0F, 1e-5F);
    EXPECT_NEAR(glm::distance(parts.scale, glm::vec3{2.0F, 0.5F, 1.5F}), 0.0F, 1e-5F);
    expectSameRotation(parts.rotation, {turn.x, turn.y, turn.z, turn.w});
}

TEST(ExposedBones, AnExposedBoneGetsAnEntityThatFollowsIt) {
    BarApp bar;
    for (int frame = 0; frame < 3; ++frame) {
        bar.app.runFrame();
    }

    const Entity tip = bar.boneEntity("Tip");
    ASSERT_NE(tip, Entity{});
    auto& components = bar.app.getWorld().getComponents();
    EXPECT_EQ(components.get<aylo::ecs::Parent>(tip)->entity, bar.bar);
    EXPECT_EQ(components.get<aylo::ecs::Name>(tip)->value.view(), "Tip");
    EXPECT_EQ(components.get<Bone>(tip)->animator, bar.bar);
    const Transform3D expected = transformOf(bar.modelOf("Tip"));
    EXPECT_NEAR(glm::distance(components.get<Transform3D>(tip)->position, expected.position), 0.0F, 1e-5F);
    // In the world: in the bar's axes, so moved with it.
    EXPECT_NEAR(glm::distance(components.get<GlobalTransform3D>(tip)->position,
                              expected.position + glm::vec3{5.0F, 0.0F, 0.0F}),
                0.0F, 1e-5F);
    EXPECT_EQ(bar.boneEntity("Root"), Entity{});

    // An entity attached to the bone follows it.
    const Entity sword = bar.app.getWorld().spawn();
    components.add(sword, Transform3D{});
    bar.app.getWorld().setParent(sword, tip);
    bar.app.runFrame();
    EXPECT_NEAR(glm::distance(components.get<GlobalTransform3D>(sword)->position,
                              components.get<GlobalTransform3D>(tip)->position),
                0.0F, 1e-5F);
}

TEST(ExposedBones, ABoneLeftOutOfTheListLosesItsEntityAndAMissingOneHasNone) {
    BarApp bar;
    for (int frame = 0; frame < 3; ++frame) {
        bar.app.runFrame();
    }
    const Entity tip = bar.boneEntity("Tip");
    ASSERT_NE(tip, Entity{});

    bar.app.getWorld().getComponents().getMut<Animator>(bar.bar)->exposedBones = {boneId("Hand")};
    bar.app.runFrame();
    bar.app.runFrame();

    EXPECT_FALSE(bar.app.getWorld().isAlive(tip));
    const auto pose = bar.app.getWorld().getComponents().get<AnimatorPose>(bar.bar);
    EXPECT_TRUE(pose->exposed.empty());
    ASSERT_EQ(pose->missing.size(), 1U);
    EXPECT_EQ(pose->missing.front(), boneId("Hand"));
}

TEST(ExposedBones, AScriptTurnsABoneInTheModelsSpace) {
    BarApp bar;
    for (int frame = 0; frame < 3; ++frame) {
        bar.app.runFrame();
    }
    const Entity tip = bar.boneEntity("Tip");
    ASSERT_NE(tip, Entity{});
    const glm::quat turn = glm::angleAxis(std::numbers::pi_v<float> / 3.0F, glm::vec3{0.0F, 0.0F, 1.0F});
    const glm::vec4 wanted{turn.x, turn.y, turn.z, turn.w};

    bar.app.getWorld().getComponents().getMut<Bone>(tip)->rotation = wanted;
    bar.app.getWorld().getComponents().getMut<Bone>(tip)->weight = 1.0F;
    bar.app.runFrame();

    expectSameRotation(transformOf(bar.modelOf("Tip")).rotation, wanted);
    expectSameRotation(bar.app.getWorld().getComponents().get<Transform3D>(tip)->rotation, wanted);

    // Half the weight: halfway between the animation (at rest here) and the rotation given.
    const auto pose = bar.app.getWorld().getComponents().get<AnimatorPose>(bar.bar);
    const auto& skeleton = pose->skeleton->skeleton;
    const glm::vec4 restParts = transformOf(skeleton.restPose().at(*skeleton.find("Tip"))).rotation;
    const glm::quat rest{restParts.w, restParts.x, restParts.y, restParts.z};
    bar.app.getWorld().getComponents().getMut<Bone>(tip)->weight = 0.5F;
    bar.app.runFrame();
    const glm::vec4 half = transformOf(bar.modelOf("Tip")).rotation;
    const glm::quat between = glm::slerp(rest, turn, 0.5F);
    expectSameRotation(half, {between.x, between.y, between.z, between.w});
}
