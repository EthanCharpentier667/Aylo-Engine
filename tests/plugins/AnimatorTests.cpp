/*
** EPITECH PROJECT, 2026
** aylo
** File description:
** AnimatorTests
*/

#include <gtest/gtest.h>

#include <cstddef>
#include <glm/ext/matrix_float4x4.hpp>
#include <glm/ext/vector_float4.hpp>
#include <glm/geometric.hpp>
#include <memory>
#include <string>
#include <vector>

#include "SkinnedModels.hpp"
#include "TestModels.hpp"
#include "aylo/ecs/app/App.hpp"
#include "aylo/ecs/schedule/RunMode.hpp"
#include "aylo/model/Clip.hpp"
#include "core/asset/AssetId.hpp"
#include "core/vfs/DirectorySource.hpp"
#include "plugins/AssetDirectory.hpp"
#include "plugins/AssetLoaders.hpp"
#include "plugins/animation/AnimationAssets.hpp"
#include "plugins/animation/AnimationPlugin.hpp"
#include "plugins/animation/Animator.hpp"
#include "plugins/animation/Pose.hpp"

namespace {
using aylo::core::asset::AssetId;
using aylo::plugins::animation::animate;
using aylo::plugins::animation::AnimationAssets;
using aylo::plugins::animation::Animator;
using aylo::plugins::animation::AnimatorPose;
using aylo::plugins::animation::clipId;

/// @brief The skinned bar's files, in AnimationAssets.
struct Files {
    aylo::test::plugins::AssetsFolder folder;
    AnimationAssets assets;
    AssetId glb;
    AssetId fbx;
    AssetId bend;

    Files() {
        folder.write("models/bar.glb", aylo::test::plugins::bytesOf(aylo::test::plugins::kSkinnedBarGlb));
        folder.write("models/bar.fbx", aylo::test::plugins::bytesOf(aylo::test::plugins::kSkinnedBarFbx));
        folder.write("models/bend.fbx", aylo::test::plugins::bytesOf(aylo::test::plugins::kBendOnlyFbx));
        assets.setSource(std::make_shared<aylo::core::vfs::DirectorySource>(folder.root()));
        glb = assets.load("models/bar.glb");
        fbx = assets.load("models/bar.fbx");
        bend = assets.load("models/bend.fbx");
    }

    /// @return The joint matrices of the clip of @p file named @p name on the skeleton of @p skeleton at @p time.
    [[nodiscard]] std::vector<glm::mat4> expected(AssetId skeleton, AssetId file, std::size_t clip, float time) {
        const auto& bones = assets.read(skeleton)->animations->skeleton;
        const auto& source = *assets.read(file)->animations;
        aylo::plugins::animation::Pose pose = aylo::plugins::animation::restPoseOf(bones);
        const aylo::plugins::animation::BoundClip bound =
            aylo::plugins::animation::bindClip(source.clips.at(clip), source.skeleton, bones);
        aylo::plugins::animation::sampleClip(bound, time, pose);
        std::vector<glm::mat4> model;
        std::vector<glm::mat4> joints;
        aylo::plugins::animation::toModelSpace(bones, pose, model);
        aylo::plugins::animation::jointMatrices(bones, model, joints);
        return joints;
    }

    /// @return The name of the first clip of @p file.
    [[nodiscard]] std::string firstClip(AssetId file) { return assets.read(file)->animations->clips.at(0).name; }
};

/// @brief Expects @p actual and @p expected to hold the same matrices, within @p tolerance.
void expectSameJoints(const std::vector<glm::mat4>& actual, const std::vector<glm::mat4>& expected,
                      float tolerance = 1e-4F) {
    ASSERT_EQ(actual.size(), expected.size());
    for (std::size_t joint = 0; joint < actual.size(); ++joint) {
        for (const int column : {0, 1, 2, 3}) {
            EXPECT_NEAR(glm::distance(actual.at(joint)[column], expected.at(joint)[column]), 0.0F, tolerance)
                << "joint " << joint << ", column " << column;
        }
    }
}

/// @brief Expects every matrix of @p joints to be the identity.
void expectRest(const std::vector<glm::mat4>& joints) {
    expectSameJoints(joints, std::vector<glm::mat4>(joints.size(), glm::mat4{1.0F}));
}
}  // namespace

TEST(Animator, NoClipLeavesTheModelAtRest) {
    Files files;
    Animator animator{.skeleton = files.glb};
    AnimatorPose pose;

    animate(animator, pose, files.assets, 0.5F);

    ASSERT_FALSE(pose.joints.empty());
    expectRest(pose.joints);
}

TEST(Animator, PlaysAClipOfTheModelAndLoopsIt) {
    Files files;
    Animator animator{.skeleton = files.glb, .clip = clipId(files.firstClip(files.glb))};
    AnimatorPose pose;
    const float duration = files.assets.read(files.glb)->animations->clips.at(0).duration;

    animate(animator, pose, files.assets, duration * 0.5F);
    EXPECT_FLOAT_EQ(animator.time, duration * 0.5F);
    expectSameJoints(pose.joints, files.expected(files.glb, files.glb, 0, duration * 0.5F));

    // Past its end, a looping clip starts again.
    const auto result = animate(animator, pose, files.assets, duration * 0.75F);
    EXPECT_FALSE(result.finished);
    EXPECT_TRUE(animator.playing);
    EXPECT_NEAR(animator.time, duration * 0.25F, 1e-5F);
    expectSameJoints(pose.joints, files.expected(files.glb, files.glb, 0, duration * 0.25F));
}

TEST(Animator, AClipThatDoesNotLoopStopsOnItsLastKeyOnce) {
    Files files;
    Animator animator{.skeleton = files.glb, .clip = clipId("Bend"), .loop = false};
    AnimatorPose pose;
    const float duration = files.assets.read(files.glb)->animations->clips.at(0).duration;

    EXPECT_TRUE(animate(animator, pose, files.assets, duration + 1.0F).finished);
    EXPECT_FALSE(animator.playing);
    EXPECT_FLOAT_EQ(animator.time, duration);
    expectSameJoints(pose.joints, files.expected(files.glb, files.glb, 0, duration));

    EXPECT_FALSE(animate(animator, pose, files.assets, 1.0F).finished);
    EXPECT_FLOAT_EQ(animator.time, duration);
}

TEST(Animator, SpeedScalesTheTimeAndAStoppedAnimatorHoldsItsPose) {
    Files files;
    Animator animator{.skeleton = files.glb, .clip = clipId("Bend"), .speed = 0.5F};
    AnimatorPose pose;

    animate(animator, pose, files.assets, 0.4F);
    EXPECT_FLOAT_EQ(animator.time, 0.2F);

    animator.playing = false;
    animate(animator, pose, files.assets, 0.4F);
    EXPECT_FLOAT_EQ(animator.time, 0.2F);
    expectSameJoints(pose.joints, files.expected(files.glb, files.glb, 0, 0.2F));
}

TEST(Animator, ACrossfadeBlendsFromTheClipItPlayedThenForgetsIt) {
    Files files;
    const float duration = files.assets.read(files.glb)->animations->clips.at(0).duration;
    // From the end of Bend (folded) to no clip (at rest), over one second.
    Animator animator{
        .skeleton = files.glb, .loop = false, .fromClip = clipId("Bend"), .fromTime = duration, .fadeDuration = 1.0F};
    AnimatorPose pose;
    animator.speed = 0.0F;  // the clip faded out stays folded

    animate(animator, pose, files.assets, 0.5F);
    EXPECT_FLOAT_EQ(animator.fade, 0.5F);
    const glm::mat4 folded = files.expected(files.glb, files.glb, 0, duration).back();
    const glm::vec4 top{0.0F, 2.0F, 0.0F, 1.0F};
    const float halfway = glm::distance(pose.joints.back() * top, top);
    EXPECT_GT(halfway, 0.1F);
    EXPECT_LT(halfway, glm::distance(folded * top, top));

    animate(animator, pose, files.assets, 0.6F);
    EXPECT_FLOAT_EQ(animator.fadeDuration, 0.0F);
    EXPECT_EQ(animator.fromClip, AssetId{});
    expectRest(pose.joints);
}

TEST(Animator, PlaysAClipOfAnotherFileOfTheSameRig) {
    Files files;
    Animator animator{.skeleton = files.fbx, .animations = files.bend, .clip = clipId(files.firstClip(files.bend))};
    AnimatorPose pose;

    const auto result = animate(animator, pose, files.assets, 0.5F);

    EXPECT_TRUE(result.warnings.empty()) << result.warnings.front();
    expectSameJoints(pose.joints, files.expected(files.fbx, files.bend, 0, 0.5F));
}

TEST(Animator, AClipTheFileLacksLeavesTheModelAtRestAndIsReportedOnce) {
    Files files;
    Animator animator{.skeleton = files.glb, .clip = clipId("Dance")};
    AnimatorPose pose;

    const auto first = animate(animator, pose, files.assets, 0.1F);
    ASSERT_EQ(first.warnings.size(), 1U);
    EXPECT_NE(first.warnings.front().find("models/bar.glb"), std::string::npos) << first.warnings.front();
    expectRest(pose.joints);

    EXPECT_TRUE(animate(animator, pose, files.assets, 0.1F).warnings.empty());
}

TEST(Animator, WaitsForItsSkeleton) {
    Files files;
    Animator animator{.skeleton = clipId("models/none.glb"), .clip = clipId("Bend")};
    AnimatorPose pose;

    animate(animator, pose, files.assets, 0.5F);

    EXPECT_TRUE(pose.joints.empty());
    EXPECT_FLOAT_EQ(animator.time, 0.0F);
}

TEST(AnimationPlugin, GivesAnAnimatorItsPoseAndStopsAClipAtItsEnd) {
    aylo::test::plugins::AssetsFolder folder;
    folder.write("models/bar.glb", aylo::test::plugins::bytesOf(aylo::test::plugins::kSkinnedBarGlb));
    aylo::ecs::App app{aylo::ecs::RunMode::kServer};
    app.insertResource(aylo::plugins::AssetDirectory{.path = folder.root()});
    app.addPlugin(aylo::plugins::animation::AnimationPlugin{});
    const AssetId bar = app.getWorld().getResources().getMut<AnimationAssets>()->load("models/bar.glb");
    const auto entity = app.getWorld().spawn();
    app.getWorld().getComponents().add(
        entity, Animator{.skeleton = bar, .clip = clipId("Bend"), .time = 100.0F, .loop = false});

    app.runFrame();
    app.runFrame();

    const auto pose = app.getWorld().getComponents().get<AnimatorPose>(entity);
    ASSERT_TRUE(pose);
    EXPECT_FALSE(pose->joints.empty());
    EXPECT_FALSE(app.getWorld().getComponents().get<Animator>(entity)->playing);
}

TEST(AnimationPlugin, LoadsTheModelsACapsuleNames) {
    aylo::test::plugins::AssetsFolder folder;
    aylo::ecs::App app{aylo::ecs::RunMode::kServer};
    app.insertResource(aylo::plugins::AssetDirectory{.path = folder.root()});
    app.addPlugin(aylo::plugins::animation::AnimationPlugin{});

    const auto* loaders = app.getWorld().getResources().get<aylo::plugins::AssetLoaders>();
    ASSERT_NE(loaders, nullptr);
    EXPECT_TRUE(loaders->load("models/hero.fbx"));
    EXPECT_NE(app.getWorld().getResources().get<AnimationAssets>()->get(AssetId::fromPath("models/hero.fbx")), nullptr);
}
