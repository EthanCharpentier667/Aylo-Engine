/*
** EPITECH PROJECT, 2026
** aylo
** File description:
** AnimatorTests
*/

#include <gtest/gtest.h>

#include <cstddef>
#include <format>
#include <glm/ext/matrix_float4x4.hpp>
#include <glm/ext/vector_float4.hpp>
#include <glm/geometric.hpp>
#include <memory>
#include <string>
#include <string_view>
#include <tuple>
#include <vector>

#include "SkinnedModels.hpp"
#include "TestModels.hpp"
#include "aylo/ecs/app/App.hpp"
#include "aylo/ecs/schedule/RunMode.hpp"
#include "aylo/ecs/world/World.hpp"
#include "aylo/model/Clip.hpp"
#include "core/asset/AssetId.hpp"
#include "core/vfs/DirectorySource.hpp"
#include "plugins/AssetDirectory.hpp"
#include "plugins/AssetLoaders.hpp"
#include "plugins/animation/AnimGraph.hpp"
#include "plugins/animation/AnimGraphAssets.hpp"
#include "plugins/animation/AnimationAssets.hpp"
#include "plugins/animation/AnimationPlugin.hpp"
#include "plugins/animation/AnimationSides.hpp"
#include "plugins/animation/Animator.hpp"
#include "plugins/animation/Pose.hpp"
#include "plugins/animation/StateMachine.hpp"
#include "plugins/transform/TransformPlugin.hpp"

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

    /// @return The local pose of the skeleton of @p skeleton moved by the first clip of @p file at @p time.
    [[nodiscard]] aylo::plugins::animation::Pose localPose(AssetId skeleton, AssetId file, float time) {
        const auto& bones = assets.read(skeleton)->animations->skeleton;
        const auto& source = *assets.read(file)->animations;
        aylo::plugins::animation::Pose pose = aylo::plugins::animation::restPoseOf(bones);
        aylo::plugins::animation::sampleClip(
            aylo::plugins::animation::bindClip(source.clips.at(0), source.skeleton, bones), time, pose);
        return pose;
    }

    /// @return The joint matrices of the skeleton of @p skeleton in the local pose @p pose.
    [[nodiscard]] std::vector<glm::mat4> jointsOf(AssetId skeleton, const aylo::plugins::animation::Pose& pose) {
        const auto& bones = assets.read(skeleton)->animations->skeleton;
        std::vector<glm::mat4> model;
        std::vector<glm::mat4> joints;
        aylo::plugins::animation::toModelSpace(bones, pose, model);
        aylo::plugins::animation::jointMatrices(bones, model, joints);
        return joints;
    }

    /// @return The duration of the first clip of @p file.
    [[nodiscard]] float durationOf(AssetId file) { return assets.read(file)->animations->clips.at(0).duration; }

    /// @return A graph whose one state blends the bar's Bend (at speed 0) and the first clip of bar.fbx (at 2), and
    /// goes to "hold" (Bend alone) on the trigger "hold".
    [[nodiscard]] aylo::plugins::animation::AnimGraph blendGraph() {
        return aylo::plugins::animation::readAnimGraph(std::format(R"([parameter name="speed" type=float]
[parameter name="hold" type=trigger]
[state name="move" x="speed"]
motion = {{ clip="Bend", x=0 }}
motion = {{ clip="{}", x=2, animations="models/bar.fbx" }}
[state name="hold" clip="Bend"]
[transition from="move" to="hold" fade=0.5]
when = {{ parameter="hold" }}
)",
                                                                   firstClip(fbx)),
                                                       "move.animgraph");
    }

    /// @return The index of the bone named @p name in the skeleton of @p skeleton.
    [[nodiscard]] std::size_t boneIndex(AssetId skeleton, const std::string& name) {
        const auto& bones = assets.read(skeleton)->animations->skeleton.bones;
        for (std::size_t bone = 0; bone < bones.size(); ++bone) {
            if (bones.at(bone).name == name) {
                return bone;
            }
        }
        ADD_FAILURE() << "no bone " << name;
        return 0;
    }

    /// @return The name of the first clip of @p file.
    [[nodiscard]] std::string firstClip(AssetId file) { return assets.read(file)->animations->clips.at(0).name; }
};

/// @return The root motion model with the names of its clips swapped: its "Walk" turns.
std::string swappedWalker() {
    std::string bytes{aylo::test::plugins::kRootWalkGlb.begin(), aylo::test::plugins::kRootWalkGlb.end()};
    const std::size_t walk = bytes.find("\"Walk\"");
    const std::size_t turn = bytes.find("\"Turn\"");
    bytes.replace(walk, 6, "\"Turn\"");
    bytes.replace(turn, 6, "\"Walk\"");
    return bytes;
}

/// @brief The root motion model, twice: its "Walk" walks in one file and turns in the other.
struct Weapons : Files {
    AssetId rifle;
    AssetId pistol;

    Weapons() {
        folder.write("models/rifle.glb", aylo::test::plugins::bytesOf(aylo::test::plugins::kRootWalkGlb));
        folder.write("models/pistol.glb", swappedWalker());
        rifle = assets.load("models/rifle.glb");
        pistol = assets.load("models/pistol.glb");
    }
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
    Animator animator{.skeleton = files.glb,
                      .fromClip = clipId("Bend"),
                      .fromTime = duration,
                      .fromLoop = false,  // over: it stays folded, though what is entered loops
                      .fadeDuration = 1.0F};
    AnimatorPose pose;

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

TEST(Animator, TheClipFadedOutKeepsItsOwnSpeed) {
    Files files;
    for (const float entered : {0.0F, 1.0F, 3.0F}) {
        Animator animator{.skeleton = files.glb,
                          .speed = entered,
                          .fromClip = clipId("Bend"),
                          .fromSpeed = 0.5F,
                          .fadeDuration = 1.0F};
        AnimatorPose pose;
        animate(animator, pose, files.assets, 0.2F);
        EXPECT_FLOAT_EQ(animator.fromTime, 0.1F) << "entered at speed " << entered;
    }
}

TEST(Animator, AClipThatIsOverFadesFromItsLastPoseIntoALoopingState) {
    Files files;
    const float duration = files.assets.read(files.glb)->animations->clips.at(0).duration;
    const auto graph = aylo::plugins::animation::readAnimGraph(R"([state name="attack" clip="Bend" speed=2 loop=false]
[state name="idle" clip="Bend" speed=0]
[transition from="attack" to="idle" exit=1 fade=1]
)",
                                                               "fade.animgraph");
    Animator animator{.skeleton = files.glb};
    AnimatorPose pose;
    animate(animator, pose, files.assets, duration, &graph);  // to its end, folded
    ASSERT_FALSE(animator.playing);

    animate(animator, pose, files.assets, 0.001F, &graph);
    ASSERT_EQ(animator.state, AssetId::fromPath("idle"));
    ASSERT_GT(animator.fadeDuration, 0.0F);
    const glm::vec4 top{0.0F, 2.0F, 0.0F, 1.0F};
    const glm::mat4 folded = files.expected(files.glb, files.glb, 0, duration).back();
    EXPECT_LT(glm::distance(pose.joints.back() * top, folded * top), 0.02F) << "still folded as the fade starts";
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
    app.addPlugin(aylo::plugins::transform::TransformPlugin{});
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

/// Standalone, the client's side shares the server's animators: following their sync would undo what a script just set.
TEST(AnimationPlugin, AStandaloneWorldKeepsTheParametersAScriptSets) {
    aylo::test::plugins::AssetsFolder folder;
    folder.write("models/bar.glb", aylo::test::plugins::bytesOf(aylo::test::plugins::kSkinnedBarGlb));
    folder.write("models/bar.animgraph", std::string_view{R"([parameter name="phase" type=float]
[state name="rest"]
[state name="bend" clip="Bend"]
[transition from="rest" to="bend"]
when = { parameter="phase", above=0.5 }
)"});
    aylo::ecs::App app{aylo::ecs::RunMode::kStandalone};
    app.insertResource(aylo::plugins::AssetDirectory{.path = folder.root()});
    app.addPlugin(aylo::plugins::transform::TransformPlugin{});
    app.addPlugin(aylo::plugins::animation::AnimationPlugin{});
    aylo::ecs::World& world = app.getWorld();
    const AssetId bar = world.getResources().getMut<AnimationAssets>()->load("models/bar.glb");
    const AssetId graph =
        world.getResources().getMut<aylo::plugins::animation::AnimGraphAssets>()->load("models/bar.animgraph");
    const auto entity = world.spawn();
    world.getComponents().add(entity, Animator{.skeleton = bar, .graph = graph});
    for (int frame = 0; frame < 3; ++frame) {
        app.runFrame();
    }
    ASSERT_EQ(world.getComponents().get<Animator>(entity)->state, AssetId::fromPath("rest"));

    aylo::plugins::animation::setParameter(*world.getComponents().getMut<Animator>(entity), AssetId::fromPath("phase"),
                                           1.0F);
    app.runFrame();

    EXPECT_EQ(world.getComponents().get<Animator>(entity)->state, AssetId::fromPath("bend"));
}

TEST(AnimationPlugin, LoadsTheModelsACapsuleNames) {
    aylo::test::plugins::AssetsFolder folder;
    aylo::ecs::App app{aylo::ecs::RunMode::kServer};
    app.insertResource(aylo::plugins::AssetDirectory{.path = folder.root()});
    app.addPlugin(aylo::plugins::transform::TransformPlugin{});
    app.addPlugin(aylo::plugins::animation::AnimationPlugin{});

    const auto* loaders = app.getWorld().getResources().get<aylo::plugins::AssetLoaders>();
    ASSERT_NE(loaders, nullptr);
    EXPECT_TRUE(loaders->load("models/hero.fbx"));
    EXPECT_NE(app.getWorld().getResources().get<AnimationAssets>()->get(AssetId::fromPath("models/hero.fbx")), nullptr);
}

TEST(Animator, ABlendStateMixesItsClipsByItsParameterInOneCycle) {
    Files files;
    const aylo::plugins::animation::AnimGraph graph = files.blendGraph();
    Animator animator{.skeleton = files.glb};
    aylo::plugins::animation::setParameter(animator, AssetId::fromPath("speed"), 1.0F);
    AnimatorPose pose;
    const float glbDuration = files.durationOf(files.glb);
    const float fbxDuration = files.durationOf(files.fbx);

    animate(animator, pose, files.assets, 0.25F, &graph);

    EXPECT_EQ(animator.state, AssetId::fromPath("move"));
    EXPECT_EQ(animator.clip, AssetId{});
    // The time is the part of the cycle, which lasts the weighted mean of the clips' durations.
    const float phase = 0.25F / ((0.5F * glbDuration) + (0.5F * fbxDuration));
    EXPECT_NEAR(animator.time, phase, 1e-5F);
    aylo::plugins::animation::Pose expected;
    aylo::plugins::animation::blendPoses(files.localPose(files.glb, files.glb, phase * glbDuration),
                                         files.localPose(files.glb, files.fbx, phase * fbxDuration), 0.5F, expected);
    expectSameJoints(pose.joints, files.jointsOf(files.glb, expected));

    // A new value moves the weights, not the cycle: each clip goes on from the same part of it.
    aylo::plugins::animation::setParameter(animator, AssetId::fromPath("speed"), 0.0F);
    animate(animator, pose, files.assets, 0.1F, &graph);
    const float next = phase + (0.1F / glbDuration);
    EXPECT_NEAR(animator.time, next, 1e-5F);
    expectSameJoints(pose.joints, files.jointsOf(files.glb, files.localPose(files.glb, files.glb, next * glbDuration)));
}

TEST(Animator, ABlendStateIsFadedOutAsABlend) {
    Files files;
    const aylo::plugins::animation::AnimGraph graph = files.blendGraph();
    Animator animator{.skeleton = files.glb};
    aylo::plugins::animation::setParameter(animator, AssetId::fromPath("speed"), 2.0F);
    AnimatorPose pose;
    animate(animator, pose, files.assets, 0.2F, &graph);
    const float phase = animator.time;

    aylo::plugins::animation::setParameter(animator, AssetId::fromPath("hold"), 1.0F);
    animate(animator, pose, files.assets, 0.1F, &graph);

    EXPECT_EQ(animator.state, AssetId::fromPath("hold"));
    EXPECT_EQ(animator.fromState, AssetId::fromPath("move"));
    EXPECT_EQ(animator.fromClip, AssetId{});
    // The blend goes on under the fade: at speed 2, the fbx clip alone.
    const float fromPhase = phase + (0.1F / files.durationOf(files.fbx));
    EXPECT_NEAR(animator.fromTime, fromPhase, 1e-5F);
    aylo::plugins::animation::Pose expected;
    aylo::plugins::animation::blendPoses(files.localPose(files.glb, files.fbx, fromPhase * files.durationOf(files.fbx)),
                                         files.localPose(files.glb, files.glb, 0.1F), 0.1F / 0.5F, expected);
    expectSameJoints(pose.joints, files.jointsOf(files.glb, expected));

    animate(animator, pose, files.assets, 1.0F, &graph);
    EXPECT_EQ(animator.fromState, AssetId{});
    EXPECT_FLOAT_EQ(animator.fadeDuration, 0.0F);
}

TEST(Animator, ALayerOverridesTheBonesOfItsMaskByItsWeight) {
    Files files;
    const aylo::plugins::animation::AnimGraph graph = aylo::plugins::animation::readAnimGraph(R"([state name="rest"]
[layer name="tip"]
mask = { bone="Tip" }
[state name="bend" clip="Bend"]
)",
                                                                                              "layers.animgraph");
    Animator animator{.skeleton = files.glb};
    AnimatorPose pose;
    const std::size_t tip = files.boneIndex(files.glb, "Tip");
    const std::size_t root = files.boneIndex(files.glb, "Root");
    const aylo::plugins::animation::Pose rest =
        aylo::plugins::animation::restPoseOf(files.assets.read(files.glb)->animations->skeleton);

    animate(animator, pose, files.assets, 0.25F, &graph);

    ASSERT_EQ(animator.layerStates.size(), 1U);
    EXPECT_EQ(animator.layerStates.at(0), AssetId::fromPath("bend"));
    EXPECT_FLOAT_EQ(animator.layerTimes.at(0), 0.25F);
    aylo::plugins::animation::Pose expected = rest;
    expected.at(tip) = files.localPose(files.glb, files.glb, 0.25F).at(tip);
    expectSameJoints(pose.joints, files.jointsOf(files.glb, expected));
    EXPECT_NEAR(glm::distance(glm::vec4{pose.local.at(root).rotation.x, pose.local.at(root).rotation.y,
                                        pose.local.at(root).rotation.z, pose.local.at(root).rotation.w},
                              glm::vec4{rest.at(root).rotation.x, rest.at(root).rotation.y, rest.at(root).rotation.z,
                                        rest.at(root).rotation.w}),
                0.0F, 1e-5F);

    // At half its weight, the tip goes half way from the base layer's pose.
    aylo::plugins::animation::setLayerWeight(animator, AssetId::fromPath("tip"), 0.5F);
    animate(animator, pose, files.assets, 0.1F, &graph);
    aylo::plugins::animation::Pose bent = rest;
    bent.at(tip) = files.localPose(files.glb, files.glb, 0.35F).at(tip);
    aylo::plugins::animation::blendPoses(rest, bent, 0.5F, expected);
    expectSameJoints(pose.joints, files.jointsOf(files.glb, expected));
}

TEST(Animator, AnAdditiveLayerAddsWhatItsClipDoesOverItsFirstKey) {
    Files files;
    const aylo::plugins::animation::AnimGraph graph =
        aylo::plugins::animation::readAnimGraph(R"([state name="bend" clip="Bend"]
[layer name="more" mode=additive]
[state name="bend again" clip="Bend"]
)",
                                                "additive.animgraph");
    Animator animator{.skeleton = files.glb};
    AnimatorPose pose;

    animate(animator, pose, files.assets, 0.25F, &graph);

    // The bend, and the bend once more on top of it: what the clip does from its first key, added.
    aylo::plugins::animation::Pose expected = files.localPose(files.glb, files.glb, 0.25F);
    aylo::plugins::animation::addPose(expected, files.localPose(files.glb, files.glb, 0.25F),
                                      files.localPose(files.glb, files.glb, 0.0F), 1.0F);
    expectSameJoints(pose.joints, files.jointsOf(files.glb, expected));

    // At weight 0 it adds nothing.
    aylo::plugins::animation::setLayerWeight(animator, AssetId::fromPath("more"), 0.0F);
    animate(animator, pose, files.assets, 0.1F, &graph);
    expectSameJoints(pose.joints, files.expected(files.glb, files.glb, 0, 0.35F));
}

TEST(Animator, ALayerFollowsItsOwnSpeedWithItsMarkersAndTransitions) {
    Files files;
    // The upper layer's state already plays at 2: a script's speed multiplies it.
    const aylo::plugins::animation::AnimGraph graph =
        aylo::plugins::animation::readAnimGraph(R"([state name="legs" clip="Bend"]
[layer name="upper"]
mask = { bone="Tip" }
[state name="swing" clip="Bend" speed=2 loop=false]
[state name="done"]
[transition from="swing" to="done" exit=1]
[clip name="Bend"]
marker = { name="hit", at=0.5 }
)",
                                                "speeds.animgraph");
    Animator animator{.skeleton = files.glb};
    AnimatorPose pose;
    const float duration = files.durationOf(files.glb);
    aylo::plugins::animation::setLayerSpeed(animator, AssetId::fromPath("upper"), 0.25F);

    // Over 0.6 of the clip, the legs pass the marker and the upper layer, half as fast, does not.
    auto result = animate(animator, pose, files.assets, 0.6F * duration, &graph);
    EXPECT_NEAR(animator.time, 0.6F * duration, 1e-5F);
    ASSERT_EQ(animator.layerTimes.size(), 1U);
    EXPECT_NEAR(animator.layerTimes.at(0), 0.3F * duration, 1e-5F);
    EXPECT_EQ(result.markers.size(), 1U);

    // The base layer has a speed too, which its states do not write over.
    aylo::plugins::animation::setLayerSpeed(animator, AssetId::fromPath("base"), 0.0F);
    result = animate(animator, pose, files.assets, 0.6F * duration, &graph);
    EXPECT_NEAR(animator.time, 0.6F * duration, 1e-5F);
    EXPECT_NEAR(animator.layerTimes.at(0), 0.6F * duration, 1e-5F);
    EXPECT_EQ(result.markers.size(), 1U) << "the upper layer's";

    // Its exit time comes when its own time gets there.
    animate(animator, pose, files.assets, 0.6F * duration, &graph);
    EXPECT_EQ(animator.layerStates.at(0), AssetId::fromPath("swing"));
    aylo::plugins::animation::setLayerSpeed(animator, AssetId::fromPath("upper"), 1.0F);
    animate(animator, pose, files.assets, 0.6F * duration, &graph);
    animate(animator, pose, files.assets, 0.0F, &graph);
    EXPECT_EQ(animator.layerStates.at(0), AssetId::fromPath("done"));
}

TEST(Animator, TheTimeScaleSlowsEveryLayerAndCrossfadeAndFreezesThePose) {
    Files files;
    const aylo::plugins::animation::AnimGraph graph =
        aylo::plugins::animation::readAnimGraph(R"([parameter name="go" type=trigger]
[parameter name="swing" type=trigger]
[state name="still" clip="Bend" speed=0]
[state name="legs" clip="Bend"]
[transition from="still" to="legs" fade=0.4]
when = { parameter="go" }
[layer name="upper"]
mask = { bone="Tip" }
[state name="aim" clip="Bend"]
[state name="swing" clip="Bend"]
[transition from="aim" to="swing" fade=0.4]
when = { parameter="swing" }
)",
                                                "scale.animgraph");
    // Half the scale over twice the time is the same animation, every value of it.
    Animator plain{.skeleton = files.glb};
    Animator slowed{.skeleton = files.glb, .timeScale = 0.5F};
    AnimatorPose plainPose;
    AnimatorPose slowedPose;
    for (int frame = 0; frame < 6; ++frame) {
        if (frame == 2) {
            for (Animator* animator : {&plain, &slowed}) {
                aylo::plugins::animation::setParameter(*animator, AssetId::fromPath("go"), 1.0F);
                aylo::plugins::animation::setParameter(*animator, AssetId::fromPath("swing"), 1.0F);
            }
        }
        animate(plain, plainPose, files.assets, 0.05F, &graph);
        animate(slowed, slowedPose, files.assets, 0.1F, &graph);
    }
    EXPECT_FLOAT_EQ(slowed.time, plain.time);
    EXPECT_FLOAT_EQ(slowed.fade, plain.fade);
    EXPECT_GT(slowed.fade, 0.0F);
    EXPECT_FLOAT_EQ(slowed.layerTimes.at(0), plain.layerTimes.at(0));
    EXPECT_FLOAT_EQ(slowed.layerFades.at(0), plain.layerFades.at(0));
    EXPECT_GT(slowed.layerFades.at(0), 0.0F);
    expectSameJoints(slowedPose.joints, plainPose.joints);

    // Frozen, in the middle of the crossfades: nothing moves. Below 0 is frozen too, not backward.
    for (const float scale : {0.0F, -1.0F}) {
        slowed.timeScale = scale;
        animate(slowed, slowedPose, files.assets, 0.1F, &graph);
        EXPECT_FLOAT_EQ(slowed.time, plain.time);
        EXPECT_FLOAT_EQ(slowed.layerTimes.at(0), plain.layerTimes.at(0));
        expectSameJoints(slowedPose.joints, plainPose.joints);
    }
}

TEST(Animator, SaysTheMarkersOfItsClipItPasses) {
    Files files;
    const aylo::plugins::animation::AnimGraph graph =
        aylo::plugins::animation::readAnimGraph(R"([state name="bend" clip="Bend"]
[clip name="Bend"]
marker = { name="start", at=0 }
interval = { name="hit", from=0.25, to=0.5, side="server" }
)",
                                                "markers.animgraph");
    Animator animator{.skeleton = files.glb};
    AnimatorPose pose;
    const float duration = files.durationOf(files.glb);

    auto result = animate(animator, pose, files.assets, 0.3F * duration, &graph);
    ASSERT_EQ(result.markers.size(), 2U);
    EXPECT_EQ(result.markers.at(0).name, "start");
    EXPECT_EQ(result.markers.at(0).clip, clipId("Bend"));
    EXPECT_EQ(result.markers.at(1).name, "hit");
    EXPECT_EQ(result.markers.at(1).phase, aylo::plugins::animation::MarkerPhase::kBegin);
    EXPECT_EQ(result.markers.at(1).side, aylo::plugins::animation::MarkerSide::kServer);

    result = animate(animator, pose, files.assets, 0.3F * duration, &graph);
    ASSERT_EQ(result.markers.size(), 1U);
    EXPECT_EQ(result.markers.at(0).phase, aylo::plugins::animation::MarkerPhase::kEnd);
    EXPECT_TRUE(animate(animator, pose, files.assets, 0.0F, &graph).markers.empty());
}

TEST(AnimationPlugin, HearsTheMarkersOfTheSidesItRuns) {
    for (const auto& [mode, server, client] :
         {std::tuple{aylo::ecs::RunMode::kServer, true, false}, std::tuple{aylo::ecs::RunMode::kClient, false, true},
          std::tuple{aylo::ecs::RunMode::kStandalone, true, true}}) {
        aylo::ecs::App app{mode};
        app.addPlugin(aylo::plugins::transform::TransformPlugin{});
        app.addPlugin(aylo::plugins::animation::AnimationPlugin{});
        const auto* sides = app.getWorld().getResources().get<aylo::plugins::animation::AnimationSides>();
        ASSERT_NE(sides, nullptr);
        EXPECT_EQ(sides->server, server);
        EXPECT_EQ(sides->client, client);
    }
}

TEST(Animator, AFileReplacesAnotherInEveryStateAndMotionOfTheGraph) {
    Weapons files;
    const aylo::plugins::animation::AnimGraph graph =
        aylo::plugins::animation::readAnimGraph(R"([parameter name="pace" type=float]
[state name="walk" clip="Walk"]
[layer name="top"]
[state name="move" x="pace"]
motion = { clip="Walk", x=0, animations="models/rifle.glb" }
motion = { clip="Turn", x=1, animations="models/rifle.glb" }
)",
                                                "weapons.animgraph");
    Animator animator{.skeleton = files.rifle};
    AnimatorPose pose;
    animate(animator, pose, files.assets, 0.5F, &graph);
    expectSameJoints(pose.joints, files.expected(files.rifle, files.rifle, 0, 0.5F));

    animator.replacedAnimations = {files.rifle};  // the base layer's names no file: the skeleton's, which is that one
    animator.replacementAnimations = {files.pistol};
    animate(animator, pose, files.assets, 0.0F, &graph);
    expectSameJoints(pose.joints, files.expected(files.rifle, files.rifle, 1, 0.5F));
    ASSERT_FALSE(pose.clips.empty());
    for (const auto& bound : pose.clips) {
        EXPECT_EQ(bound->animations, files.pistol);
    }

    animator.replacedAnimations.clear();
    animator.replacementAnimations.clear();
    animate(animator, pose, files.assets, 0.0F, &graph);
    expectSameJoints(pose.joints, files.expected(files.rifle, files.rifle, 0, 0.5F));
}

TEST(Animator, AFileThatLacksAClipLeavesTheGraphItsOwn) {
    Weapons files;
    const aylo::plugins::animation::AnimGraph graph =
        aylo::plugins::animation::readAnimGraph("[state name=\"walk\" clip=\"Walk\"]\n", "weapons.animgraph");
    Animator animator{
        .skeleton = files.rifle, .replacedAnimations = {files.rifle}, .replacementAnimations = {files.glb}};
    AnimatorPose pose;
    const auto result = animate(animator, pose, files.assets, 0.5F, &graph);
    ASSERT_EQ(result.warnings.size(), 1U);
    EXPECT_NE(result.warnings.front().find("models/bar.glb"), std::string::npos) << result.warnings.front();
    expectSameJoints(pose.joints, files.expected(files.rifle, files.rifle, 0, 0.5F));
    EXPECT_TRUE(animate(animator, pose, files.assets, 0.0F, &graph).warnings.empty());  // said once

    animator.replacementAnimations = {AssetId::fromPath("models/unknown.glb")};  // a client that did not ask for it
    animate(animator, pose, files.assets, 0.0F, &graph);
    expectSameJoints(pose.joints, files.expected(files.rifle, files.rifle, 0, 0.5F));
}

TEST(Animator, AClipAScriptPlaysIsNotReplaced) {
    Weapons files;
    const aylo::plugins::animation::AnimGraph graph =
        aylo::plugins::animation::readAnimGraph("[state name=\"turn\" clip=\"Turn\"]\n", "weapons.animgraph");
    Animator animator{.skeleton = files.rifle,
                      .clip = clipId("Walk"),
                      .graph = AssetId::fromPath("weapons.animgraph"),
                      .state = AssetId::fromPath("turn"),
                      .direct = true,
                      .replacedAnimations = {files.rifle},
                      .replacementAnimations = {files.pistol}};
    AnimatorPose pose;
    animate(animator, pose, files.assets, 0.5F, &graph);
    expectSameJoints(pose.joints, files.expected(files.rifle, files.rifle, 0, 0.5F));
}

TEST(Animator, AReplacedClipKeepsItsMarkersUnlessTheOtherFileHasSome) {
    Weapons files;
    const auto marked = [&](const std::string& more) {
        const aylo::plugins::animation::AnimGraph graph = aylo::plugins::animation::readAnimGraph(
            std::format(R"([state name="walk" clip="Walk" animations="models/rifle.glb"]
[clip name="Walk" animations="models/rifle.glb"]
marker = {{ name="rifle", at=0 }}
{})",
                        more),
            "weapons.animgraph");
        Animator animator{
            .skeleton = files.rifle, .replacedAnimations = {files.rifle}, .replacementAnimations = {files.pistol}};
        AnimatorPose pose;
        const auto result = animate(animator, pose, files.assets, 0.1F, &graph);
        return result.markers.size() == 1 ? result.markers.front().name : std::string{};
    };
    EXPECT_EQ(marked(""), "rifle");
    EXPECT_EQ(marked("[clip name=\"Walk\" animations=\"models/pistol.glb\"]\nmarker = { name=\"pistol\", at=0 }\n"),
              "pistol");
}
