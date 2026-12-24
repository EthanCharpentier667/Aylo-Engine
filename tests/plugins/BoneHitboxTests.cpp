/*
** EPITECH PROJECT, 2026
** aylo
** File description:
** BoneHitboxTests
*/

#include <gtest/gtest.h>

#include <glm/ext/matrix_float4x4.hpp>
#include <glm/ext/quaternion_float.hpp>
#include <glm/ext/quaternion_trigonometric.hpp>
#include <glm/ext/scalar_constants.hpp>
#include <glm/ext/vector_float3.hpp>
#include <glm/ext/vector_float4.hpp>
#include <glm/geometric.hpp>

#include "SkinnedModels.hpp"
#include "TestModels.hpp"
#include "aylo/ecs/app/App.hpp"
#include "aylo/ecs/entity/Entity.hpp"
#include "aylo/ecs/schedule/RunMode.hpp"
#include "core/asset/AssetId.hpp"
#include "plugins/AssetDirectory.hpp"
#include "plugins/animation/AnimationAssets.hpp"
#include "plugins/animation/AnimationPlugin.hpp"
#include "plugins/animation/Animator.hpp"
#include "plugins/animation/Bone.hpp"
#include "plugins/animation/BoneHitbox.hpp"
#include "plugins/transform/Transform.hpp"
#include "plugins/transform/TransformPlugin.hpp"

namespace {
using aylo::ecs::Entity;
using aylo::plugins::animation::AnimatorPose;
using aylo::plugins::animation::BoneHitbox;
using aylo::plugins::animation::boneId;
using aylo::plugins::transform::Transform3D;

/// @brief A server App with the leg model on an entity at (5, 0, 2), turned a quarter to the left and scaled by 2.
struct LegApp {
    aylo::test::plugins::AssetsFolder folder;
    aylo::ecs::App app{aylo::ecs::RunMode::kServer};
    Entity leg;
    glm::quat turn = glm::angleAxis(glm::pi<float>() / 2.0F, glm::vec3{0.0F, 1.0F, 0.0F});

    LegApp() {
        folder.write("models/leg.glb", aylo::test::plugins::bytesOf(aylo::test::plugins::kLegGlb));
        app.insertResource(aylo::plugins::AssetDirectory{.path = folder.root()});
        app.addPlugin(aylo::plugins::transform::TransformPlugin{});
        app.addPlugin(aylo::plugins::animation::AnimationPlugin{});
        const aylo::core::asset::AssetId model =
            app.getWorld().getResources().getMut<aylo::plugins::animation::AnimationAssets>()->load("models/leg.glb");
        leg = app.getWorld().spawn();
        app.getWorld().getComponents().add(leg, Transform3D{.position = {5.0F, 0.0F, 2.0F},
                                                            .rotation = {turn.x, turn.y, turn.z, turn.w},
                                                            .scale = glm::vec3{2.0F}});
        app.getWorld().getComponents().add(leg, aylo::plugins::animation::Animator{.skeleton = model});
    }

    /// @return A new entity following the bone @p name of the leg.
    Entity hitbox(std::string_view name) {
        const Entity box = app.getWorld().spawn();
        app.getWorld().getComponents().add(box, Transform3D{.position = {-1.0F, -1.0F, -1.0F}});
        app.getWorld().getComponents().add(box, BoneHitbox{.animator = leg, .bone = boneId(name)});
        return box;
    }
};
}  // namespace

TEST(BoneHitbox, AHitboxFollowsItsBoneInTheWorldUnscaled) {
    LegApp leg;
    const Entity knee = leg.hitbox("Knee");
    leg.app.runFrame();
    leg.app.runFrame();

    auto& components = leg.app.getWorld().getComponents();
    const auto pose = components.get<AnimatorPose>(leg.leg);
    ASSERT_TRUE(pose);
    const auto index = pose->skeleton->skeleton.find("Knee");
    ASSERT_TRUE(index);
    // The knee, 0.5 up and 0.1 forward (+z) in the model; the model scaled by 2 and turned so +z is the world's +x.
    const glm::vec3 inModel{pose->model.at(*index)[3]};
    const glm::vec3 expected = glm::vec3{5.0F, 0.0F, 2.0F} + (leg.turn * (inModel * 2.0F));
    const Transform3D placed = *components.get<Transform3D>(knee);
    EXPECT_NEAR(glm::distance(placed.position, expected), 0.0F, 1e-4F);
    EXPECT_NEAR(glm::distance(placed.position, glm::vec3{5.2F, 1.0F, 2.0F}), 0.0F, 1e-3F);
    EXPECT_NEAR(glm::distance(placed.scale, glm::vec3{1.0F}), 0.0F, 1e-5F);
}

TEST(BoneHitbox, AHitboxOfABoneTheSkeletonLacksStaysWhereItIs) {
    LegApp leg;
    const Entity tail = leg.hitbox("Tail");
    leg.app.runFrame();
    leg.app.runFrame();

    EXPECT_NEAR(glm::distance(leg.app.getWorld().getComponents().get<Transform3D>(tail)->position,
                              glm::vec3{-1.0F, -1.0F, -1.0F}),
                0.0F, 1e-6F);
}
