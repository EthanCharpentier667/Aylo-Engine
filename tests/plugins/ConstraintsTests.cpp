/*
** EPITECH PROJECT, 2026
** aylo
** File description:
** ConstraintsTests
*/

#include <gtest/gtest.h>

#include <cmath>
#include <glm/ext/matrix_float4x4.hpp>
#include <glm/ext/quaternion_float.hpp>
#include <glm/ext/quaternion_trigonometric.hpp>
#include <glm/ext/scalar_constants.hpp>
#include <glm/ext/vector_float3.hpp>
#include <glm/ext/vector_float4.hpp>
#include <glm/geometric.hpp>
#include <string_view>
#include <vector>

#include "SkinnedModels.hpp"
#include "TestModels.hpp"
#include "aylo/ecs/app/App.hpp"
#include "aylo/ecs/entity/Entity.hpp"
#include "aylo/ecs/schedule/RunMode.hpp"
#include "aylo/model/Skeleton.hpp"
#include "core/asset/AssetId.hpp"
#include "plugins/AssetDirectory.hpp"
#include "plugins/animation/AnimationAssets.hpp"
#include "plugins/animation/AnimationPlugin.hpp"
#include "plugins/animation/Animator.hpp"
#include "plugins/animation/Bone.hpp"
#include "plugins/animation/Constraints.hpp"
#include "plugins/animation/Pose.hpp"
#include "plugins/transform/Transform.hpp"
#include "plugins/transform/TransformPlugin.hpp"

namespace {
using aylo::ecs::Entity;
using aylo::model::Bone;
using aylo::model::Skeleton;
using aylo::plugins::animation::LookAt;
using aylo::plugins::animation::LookAtGoal;
using aylo::plugins::animation::Pose;
using aylo::plugins::animation::solveLookAt;
using aylo::plugins::animation::solveTwoBone;
using aylo::plugins::animation::TwoBoneGoal;
using aylo::plugins::animation::TwoBoneIK;
using aylo::plugins::transform::GlobalTransform3D;
using aylo::plugins::transform::Transform3D;

constexpr float kTolerance = 1e-4F;

/// @brief A leg in a pose: hip at (0, 1, 0), knee 0.5 below and 0.1 forward (+z), ankle on the ground, and a head
/// above the hip, apart from the leg.
struct Leg {
    Skeleton skeleton{.bones = {
                          Bone{.name = "Hip", .translation = {0.0F, 1.0F, 0.0F}},
                          Bone{.name = "Knee", .parent = 0, .translation = {0.0F, -0.5F, 0.1F}},
                          Bone{.name = "Foot", .parent = 1, .translation = {0.0F, -0.5F, -0.1F}},
                          Bone{.name = "Head", .translation = {0.0F, 1.7F, 0.0F}},
                      }};
    Pose local = aylo::plugins::animation::restPoseOf(skeleton);
    std::vector<glm::mat4> model;

    Leg() { aylo::plugins::animation::toModelSpace(skeleton, local, model); }

    [[nodiscard]] glm::vec3 at(std::size_t bone) const { return glm::vec3{model.at(bone)[3]}; }

    /// @return Where the bone's own axis @p axis points in the model's space.
    [[nodiscard]] glm::vec3 pointing(std::size_t bone, const glm::vec3& axis) const {
        return glm::normalize(glm::vec3{model.at(bone) * glm::vec4{axis, 0.0F}});
    }
};

/// @return The angle between two unit vectors, in radians.
float angle(const glm::vec3& from, const glm::vec3& to) {
    return std::acos(std::fmin(1.0F, std::fmax(-1.0F, glm::dot(from, to))));
}
}  // namespace

TEST(TwoBoneIK, TheFootReachesATargetAndTheBonesKeepTheirLengths) {
    Leg leg;
    const glm::vec3 target{0.2F, 0.3F, 0.1F};

    ASSERT_TRUE(solveTwoBone(leg.skeleton, leg.local, leg.model, TwoBoneGoal{.bone = 2, .target = target}));

    EXPECT_NEAR(glm::distance(leg.at(2), target), 0.0F, kTolerance);
    EXPECT_NEAR(glm::distance(leg.at(0), glm::vec3{0.0F, 1.0F, 0.0F}), 0.0F, kTolerance);
    EXPECT_NEAR(glm::distance(leg.at(0), leg.at(1)), std::sqrt(0.26F), kTolerance);
    EXPECT_NEAR(glm::distance(leg.at(1), leg.at(2)), std::sqrt(0.26F), kTolerance);
}

TEST(TwoBoneIK, TheKneeBendsTheWayTheAnimationBendsIt) {
    Leg leg;

    ASSERT_TRUE(solveTwoBone(leg.skeleton, leg.local, leg.model, TwoBoneGoal{.bone = 2, .target = {0.0F, 0.4F, 0.0F}}));

    EXPECT_NEAR(glm::distance(leg.at(2), glm::vec3{0.0F, 0.4F, 0.0F}), 0.0F, kTolerance);
    EXPECT_GT(leg.at(1).z, 0.1F);  // Forward, more than at rest: the foot came up.
    EXPECT_NEAR(leg.at(1).x, 0.0F, kTolerance);
}

TEST(TwoBoneIK, APoleChoosesWhereTheKneePoints) {
    for (const float side : {1.0F, -1.0F}) {
        Leg leg;
        const glm::vec3 target{0.0F, 0.4F, 0.0F};

        ASSERT_TRUE(solveTwoBone(leg.skeleton, leg.local, leg.model,
                                 TwoBoneGoal{.bone = 2, .target = target, .pole = glm::vec3{side * 2.0F, 0.7F, 0.0F}}));

        EXPECT_NEAR(glm::distance(leg.at(2), target), 0.0F, kTolerance);
        EXPECT_GT(leg.at(1).x * side, 0.2F);
        EXPECT_NEAR(leg.at(1).z, 0.0F, kTolerance);
    }
}

TEST(TwoBoneIK, TheFootKeepsItsOrientation) {
    Leg leg;
    leg.local.at(2).rotation = glm::angleAxis(0.4F, glm::vec3{1.0F, 0.0F, 0.0F});
    aylo::plugins::animation::toModelSpace(leg.skeleton, leg.local, leg.model);
    const glm::vec3 toes = leg.pointing(2, {0.0F, 0.0F, 1.0F});

    ASSERT_TRUE(
        solveTwoBone(leg.skeleton, leg.local, leg.model,
                     TwoBoneGoal{.bone = 2, .target = {0.3F, 0.5F, 0.2F}, .pole = glm::vec3{0.0F, 0.5F, 3.0F}}));

    EXPECT_NEAR(glm::distance(leg.pointing(2, {0.0F, 0.0F, 1.0F}), toes), 0.0F, kTolerance);
}

TEST(TwoBoneIK, ATargetOutOfReachStretchesTheLegTowardIt) {
    Leg leg;

    ASSERT_TRUE(solveTwoBone(leg.skeleton, leg.local, leg.model, TwoBoneGoal{.bone = 2, .target = {3.0F, 1.0F, 0.0F}}));

    const float length = 2.0F * std::sqrt(0.26F);
    EXPECT_NEAR(glm::distance(leg.at(2), glm::vec3{length, 1.0F, 0.0F}), 0.0F, 1e-3F);
}

TEST(TwoBoneIK, TheWeightBlendsWithTheAnimationAndABoneWithoutGrandparentIsRefused) {
    Leg rest;
    Leg none;
    EXPECT_FALSE(solveTwoBone(none.skeleton, none.local, none.model,
                              TwoBoneGoal{.bone = 2, .target = {0.3F, 0.3F, 0.0F}, .weight = 0.0F}));
    EXPECT_NEAR(glm::distance(none.at(2), rest.at(2)), 0.0F, kTolerance);

    Leg half;
    ASSERT_TRUE(solveTwoBone(half.skeleton, half.local, half.model,
                             TwoBoneGoal{.bone = 2, .target = {0.3F, 0.3F, 0.0F}, .weight = 0.5F}));
    EXPECT_GT(glm::distance(half.at(2), rest.at(2)), 0.05F);
    EXPECT_GT(glm::distance(half.at(2), glm::vec3{0.3F, 0.3F, 0.0F}), 0.05F);

    Leg knee;
    EXPECT_FALSE(
        solveTwoBone(knee.skeleton, knee.local, knee.model, TwoBoneGoal{.bone = 1, .target = glm::vec3{0.0F}}));
}

TEST(LookAt, ABoneTurnsItsAxisTowardTheTarget) {
    Leg leg;
    const glm::vec3 target{3.0F, 1.7F, 3.0F};

    solveLookAt(leg.skeleton, leg.local, leg.model, LookAtGoal{.bone = 3, .target = target});

    EXPECT_NEAR(glm::distance(leg.pointing(3, {0.0F, 0.0F, 1.0F}), glm::normalize(target - leg.at(3))), 0.0F,
                kTolerance);
}

TEST(LookAt, ItTurnsNoFurtherThanItsLimitAndBlendsByItsWeight) {
    Leg leg;
    const glm::vec3 forward{0.0F, 0.0F, 1.0F};
    const float limit = glm::pi<float>() / 6.0F;

    solveLookAt(leg.skeleton, leg.local, leg.model,
                LookAtGoal{.bone = 3, .target = {-5.0F, 1.7F, 0.0F}, .maxAngle = limit});
    EXPECT_NEAR(angle(leg.pointing(3, forward), forward), limit, 1e-3F);
    EXPECT_LT(leg.pointing(3, forward).x, 0.0F);

    Leg half;
    solveLookAt(half.skeleton, half.local, half.model,
                LookAtGoal{.bone = 3, .target = {5.0F, 1.7F, 0.0F}, .weight = 0.5F});
    EXPECT_NEAR(angle(half.pointing(3, forward), forward), glm::pi<float>() / 4.0F, 1e-3F);
}

TEST(Constraints, ThePluginPutsAFootOnATargetOfTheWorld) {
    aylo::test::plugins::AssetsFolder folder;
    folder.write("models/leg.glb", aylo::test::plugins::bytesOf(aylo::test::plugins::kLegGlb));
    aylo::ecs::App app{aylo::ecs::RunMode::kServer};
    app.insertResource(aylo::plugins::AssetDirectory{.path = folder.root()});
    app.addPlugin(aylo::plugins::transform::TransformPlugin{});
    app.addPlugin(aylo::plugins::animation::AnimationPlugin{});
    const aylo::core::asset::AssetId model =
        app.getWorld().getResources().getMut<aylo::plugins::animation::AnimationAssets>()->load("models/leg.glb");
    auto& components = app.getWorld().getComponents();
    const Entity character = app.getWorld().spawn();
    // Turned a quarter to the left: its forward (+z) is the world's +x.
    const glm::quat turn = glm::angleAxis(glm::pi<float>() / 2.0F, glm::vec3{0.0F, 1.0F, 0.0F});
    components.add(character,
                   Transform3D{.position = {5.0F, 0.0F, 0.0F}, .rotation = {turn.x, turn.y, turn.z, turn.w}});
    components.add(character, aylo::plugins::animation::Animator{
                                  .skeleton = model, .exposedBones = {aylo::plugins::animation::boneId("Foot")}});
    app.runFrame();
    app.runFrame();
    const auto pose = components.get<aylo::plugins::animation::AnimatorPose>(character);
    ASSERT_TRUE(pose);
    Entity foot;
    for (const auto& exposed : pose->exposed) {
        foot = exposed.entity;
    }
    ASSERT_NE(foot, Entity{});

    // A step 0.3 high, a little ahead: the knee bends forward, along the world's +x.
    const glm::vec3 step{5.1F, 0.3F, 0.0F};
    components.add(foot, TwoBoneIK{.target = step});
    app.runFrame();
    app.runFrame();

    EXPECT_NEAR(glm::distance(components.get<GlobalTransform3D>(foot)->position, step), 0.0F, 1e-3F);
    const auto knee = pose->skeleton->skeleton.find("Knee");
    ASSERT_TRUE(knee);
    EXPECT_GT(components.get<aylo::plugins::animation::AnimatorPose>(character)->model.at(*knee)[3].z, 0.1F);

    // A look-at on the same bone, after: the toes point up at the sky.
    components.add(foot, LookAt{.target = {5.1F, 10.0F, 0.0F}});
    app.runFrame();
    app.runFrame();
    const glm::vec4& rotation = components.get<GlobalTransform3D>(foot)->rotation;
    const glm::vec3 toes = glm::quat{rotation.w, rotation.x, rotation.y, rotation.z} * glm::vec3{0.0F, 0.0F, 1.0F};
    EXPECT_NEAR(glm::distance(glm::normalize(toes), glm::vec3{0.0F, 1.0F, 0.0F}), 0.0F, 1e-3F);
}
