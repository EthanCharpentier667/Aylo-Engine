/*
** EPITECH PROJECT, 2026
** aylo
** File description:
** RootMotionTests
*/

#include <gtest/gtest.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstddef>
#include <glm/ext/scalar_constants.hpp>
#include <glm/ext/vector_float3.hpp>
#include <glm/ext/vector_float4.hpp>
#include <glm/geometric.hpp>
#include <memory>
#include <span>
#include <string_view>

#include "SkinnedModels.hpp"
#include "TestModels.hpp"
#include "aylo/ecs/app/App.hpp"
#include "aylo/ecs/schedule/RunMode.hpp"
#include "aylo/ecs/time/TimePlugin.hpp"
#include "core/asset/AssetId.hpp"
#include "core/vfs/DirectorySource.hpp"
#include "plugins/AssetDirectory.hpp"
#include "plugins/animation/AnimGraph.hpp"
#include "plugins/animation/AnimGraphAssets.hpp"
#include "plugins/animation/AnimationAssets.hpp"
#include "plugins/animation/AnimationPlugin.hpp"
#include "plugins/animation/Animator.hpp"
#include "plugins/animation/StateMachine.hpp"
#include "plugins/transform/Transform.hpp"
#include "plugins/transform/TransformPlugin.hpp"

namespace {
using aylo::core::asset::AssetId;
using aylo::plugins::animation::animate;
using aylo::plugins::animation::AnimateResult;
using aylo::plugins::animation::AnimationAssets;
using aylo::plugins::animation::Animator;
using aylo::plugins::animation::AnimatorPose;

constexpr std::string_view kGraph = R"([parameter name="turn" type=bool]
[state name="walk" clip="Walk" rootMotion=true]
[state name="turn" clip="Turn" rootMotion=true]
[state name="still" clip="Walk"]
[transition from="walk" to="turn"]
when = { parameter="turn", equals=true }
)";

/// @brief A root motion model, the one with an upright root by default, in AnimationAssets.
struct Walker {
    aylo::test::plugins::AssetsFolder folder;
    AnimationAssets assets;
    AssetId model;
    aylo::plugins::animation::AnimGraph graph = aylo::plugins::animation::readAnimGraph(kGraph, "walker.animgraph");

    explicit Walker(std::span<const std::byte> file = aylo::test::plugins::bytesOf(aylo::test::plugins::kRootWalkGlb)) {
        folder.write("models/walker.glb", file);
        assets.setSource(std::make_shared<aylo::core::vfs::DirectorySource>(folder.root()));
        model = assets.load("models/walker.glb");
        static_cast<void>(assets.read(model));
    }

    /// @return The clips' length: their keys run from 1/24 s to 25/24 s.
    [[nodiscard]] float duration() { return assets.read(model)->animations->clips.at(0).duration; }

    /// @return The index of the bone "Root" (under the armature's node).
    [[nodiscard]] std::size_t root() {
        const auto& bones = assets.read(model)->animations->skeleton.bones;
        for (std::size_t bone = 0; bone < bones.size(); ++bone) {
            if (bones.at(bone).name == "Root") {
                return bone;
            }
        }
        return 0;
    }
};

constexpr float kFirstKey = 1.0F / 24.0F;

/// @return Where the walk's root is at @p time: 2 m over its one second of keys.
float walkedAt(float time) { return 2.0F * std::clamp(time - kFirstKey, 0.0F, 1.0F); }

/// @return The total move of @p frames frames of @p delta seconds.
aylo::plugins::animation::RootMotion walk(Walker& walker, Animator& animator, AnimatorPose& pose, int frames,
                                          float delta) {
    aylo::plugins::animation::RootMotion total;
    for (int frame = 0; frame < frames; ++frame) {
        const AnimateResult result = animate(animator, pose, walker.assets, delta, &walker.graph);
        EXPECT_TRUE(result.movesRoot);
        total.translation += result.rootMotion.translation;
        total.yaw += result.rootMotion.yaw;
    }
    return total;
}
}  // namespace

TEST(RootMotion, AWalkMovesTheEntityForwardAndKeepsTheModelOnIt) {
    Walker walker;
    Animator animator{.skeleton = walker.model};
    AnimatorPose pose;

    const float step = walker.duration() / 20.0F;

    // Half the clip: half its walk forward, the root pinned where it started.
    const auto half = walk(walker, animator, pose, 10, step);
    EXPECT_NEAR(half.translation.z, walkedAt(10 * step), 1e-3F);
    EXPECT_NEAR(half.translation.x, 0.0F, 1e-3F);
    EXPECT_FLOAT_EQ(half.translation.y, 0.0F);
    EXPECT_NEAR(pose.model.at(walker.root())[3].z, 0.0F, 1e-4F) << "the root stays on the entity";

    // Around the loop: a whole cycle walks 2 m, with no jump back at the wrap.
    const auto lap = walk(walker, animator, pose, 20, step);
    EXPECT_NEAR(lap.translation.z, 2.0F, 1e-3F);
}

TEST(RootMotion, ATurnTurnsTheEntityAndMovesItInItsNewHeading) {
    Walker walker;
    Animator animator{.skeleton = walker.model};
    AnimatorPose pose;
    aylo::plugins::animation::enterState(animator, walker.graph, 1, 0.0F);

    const auto turned = walk(walker, animator, pose, 20, walker.duration() / 20.0F);
    EXPECT_EQ(animator.state, AssetId::fromPath("turn"));
    EXPECT_NEAR(turned.yaw, glm::half_pi<float>(), 1e-3F);
    EXPECT_NEAR(glm::length(turned.translation), 0.0F, 1e-3F) << "a turn in place";
}

TEST(RootMotion, ARootLyingAlongTheGroundTurnsTheEntityAsAnUprightOne) {
    Walker walker{aylo::test::plugins::bytesOf(aylo::test::plugins::kRootLyingGlb)};
    Animator animator{.skeleton = walker.model};
    AnimatorPose pose;
    aylo::plugins::animation::enterState(animator, walker.graph, 1, 0.0F);

    // Two laps, a half turn: each frame turns by its share of the clip, none by the noise of an axis pointing up.
    const float step = walker.duration() / 20.0F;
    float turned = 0.0F;
    for (int frame = 1; frame <= 40; ++frame) {
        const auto moved = walk(walker, animator, pose, 1, step);
        EXPECT_GE(moved.yaw, -5e-3F) << "frame " << frame;
        EXPECT_LE(moved.yaw, (glm::half_pi<float>() * step) + 5e-3F) << "frame " << frame;
        turned += moved.yaw;
        const glm::vec3 along{pose.model.at(walker.root())[1]};
        EXPECT_NEAR(along.z, 1.0F, 1e-3F) << "the root keeps its heading in the model, frame " << frame;
    }
    EXPECT_NEAR(turned, glm::pi<float>(), 1e-3F);
}

TEST(RootMotion, ARootLyingAlongTheGroundWalksStraight) {
    Walker walker{aylo::test::plugins::bytesOf(aylo::test::plugins::kRootLyingGlb)};
    Animator animator{.skeleton = walker.model};
    AnimatorPose pose;

    const auto lap = walk(walker, animator, pose, 20, walker.duration() / 20.0F);
    EXPECT_NEAR(lap.translation.z, 2.0F, 1e-3F);
    EXPECT_NEAR(lap.translation.x, 0.0F, 1e-3F);
    EXPECT_NEAR(lap.yaw, 0.0F, 1e-3F);
}

TEST(RootMotion, ACrossfadeMovesByTheStateEnteredOnly) {
    Walker walker;
    walker.graph.states.at(0).loop = false;
    walker.graph.states.at(1).loop = false;
    Animator animator{.skeleton = walker.model};
    AnimatorPose pose;
    const float step = walker.duration() / 20.0F;

    // The walk is over, 2 m from where it started; the turn starts at the origin and stays there.
    static_cast<void>(walk(walker, animator, pose, 25, step));
    aylo::plugins::animation::enterState(animator, walker.graph, 1, 5.5F * step);

    float turned = 0.0F;
    for (int frame = 1; frame <= 20; ++frame) {
        const auto moved = walk(walker, animator, pose, 1, step);
        EXPECT_NEAR(glm::length(moved.translation), 0.0F, 1e-3F) << "a turn in place, frame " << frame;
        EXPECT_NEAR(glm::length(glm::vec3{pose.model.at(walker.root())[3]}), 0.0F, 1e-3F)
            << "the walk faded out stays on the entity too, frame " << frame;
        turned += moved.yaw;
    }
    EXPECT_NEAR(turned, glm::half_pi<float>(), 1e-3F) << "the whole turn, whatever the fade";
}

TEST(RootMotion, ACrossfadeToAStateWithoutItKeepsTheModelOnTheEntity) {
    Walker walker;
    walker.graph.states.at(0).loop = false;
    walker.graph.states.at(2).loop = false;
    walker.graph.states.at(2).speed = 0.0F;  // still, at the start of the walk's clip
    Animator animator{.skeleton = walker.model};
    AnimatorPose pose;
    const float step = walker.duration() / 20.0F;

    static_cast<void>(walk(walker, animator, pose, 25, step));
    aylo::plugins::animation::enterState(animator, walker.graph, 2, 5.5F * step);
    for (int frame = 1; frame <= 10; ++frame) {
        const AnimateResult result = animate(animator, pose, walker.assets, step, &walker.graph);
        EXPECT_FALSE(result.movesRoot);
        EXPECT_NEAR(pose.model.at(walker.root())[3].z, 0.0F, 1e-3F) << "frame " << frame;
    }
}

TEST(RootMotion, AStateEnteredAgainDoesNotTakeItsWalkBack) {
    for (const float fade : {0.0F, 0.2F}) {
        Walker walker;
        Animator animator{.skeleton = walker.model};
        AnimatorPose pose;
        const float step = walker.duration() / 20.0F;

        const auto first = walk(walker, animator, pose, 15, step);
        aylo::plugins::animation::enterState(animator, walker.graph, 0, fade);
        const auto again = walk(walker, animator, pose, 10, step);
        EXPECT_NEAR(first.translation.z, walkedAt(15 * step), 1e-3F);
        EXPECT_NEAR(again.translation.z, walkedAt(10 * step), 1e-3F) << "fade " << fade;
    }
}

TEST(RootMotion, ATimeSetByHandDoesNotMoveTheEntity) {
    Walker walker;
    Animator animator{.skeleton = walker.model};
    AnimatorPose pose;
    const float step = walker.duration() / 20.0F;

    static_cast<void>(walk(walker, animator, pose, 4, step));
    animator.time = 14 * step;  // as a client that catches up with its server does
    const auto moved = walk(walker, animator, pose, 1, step);
    EXPECT_NEAR(moved.translation.z, 2.0F * step, 1e-3F);
}

TEST(RootMotion, AStateWithoutItLeavesTheRootInThePose) {
    Walker walker;
    walker.graph.states.at(0).rootMotion = false;
    Animator animator{.skeleton = walker.model};
    AnimatorPose pose;
    const AnimateResult result = animate(animator, pose, walker.assets, 0.5F, &walker.graph);
    EXPECT_FALSE(result.movesRoot);
    EXPECT_NEAR(pose.model.at(walker.root())[3].z, walkedAt(0.5F), 1e-3F)
        << "the clip moves the root, and the model with it";
}

TEST(RootMotion, ThePluginMovesTheTransformUnlessAScriptDoes) {
    for (const bool applies : {true, false}) {
        aylo::test::plugins::AssetsFolder folder;
        folder.write("models/walker.glb", aylo::test::plugins::bytesOf(aylo::test::plugins::kRootWalkGlb));
        folder.write("walker.animgraph", kGraph);
        aylo::ecs::App app{aylo::ecs::RunMode::kServer};
        app.addPlugin(aylo::ecs::TimePlugin::manual(std::chrono::milliseconds{50}));
        app.insertResource(aylo::plugins::AssetDirectory{.path = folder.root()});
        app.addPlugin(aylo::plugins::transform::TransformPlugin{});
        app.addPlugin(aylo::plugins::animation::AnimationPlugin{});
        auto& resources = app.getWorld().getResources();
        const auto entity = app.getWorld().spawn(
            aylo::plugins::transform::Transform3D{.position = {5.0F, 0.0F, 0.0F},
                                                  // Turned 90 degrees around y: its forward (+z) is the world's +x.
                                                  .rotation = {0.0F, std::sqrt(0.5F), 0.0F, std::sqrt(0.5F)}},
            Animator{.skeleton = resources.getMut<AnimationAssets>()->load("models/walker.glb"),
                     .graph = resources.getMut<aylo::plugins::animation::AnimGraphAssets>()->load("walker.animgraph"),
                     .applyRootMotion = applies});

        for (int frame = 0; frame < 30; ++frame) {
            app.runFrame();
        }

        const auto* transform = app.getWorld().getComponents().get<aylo::plugins::transform::Transform3D>(entity);
        const auto* motion = app.getWorld().getComponents().get<aylo::plugins::animation::RootMotion>(entity);
        ASSERT_NE(motion, nullptr) << "the move is there for a script to use";
        if (applies) {
            EXPECT_GT(transform->position.x, 5.0F) << "walked along its own forward";
            EXPECT_NEAR(transform->position.z, 0.0F, 1e-3F);
        } else {
            EXPECT_FLOAT_EQ(transform->position.x, 5.0F);
        }
    }
}
