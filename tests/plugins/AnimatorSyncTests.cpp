/*
** EPITECH PROJECT, 2026
** aylo
** File description:
** AnimatorSyncTests
*/

#include <gtest/gtest.h>

#include <string_view>
#include <vector>

#include "core/asset/AssetId.hpp"
#include "plugins/animation/AnimGraph.hpp"
#include "plugins/animation/Animator.hpp"
#include "plugins/animation/AnimatorSync.hpp"
#include "plugins/animation/StateMachine.hpp"

namespace {
using aylo::core::asset::AssetId;
using aylo::plugins::animation::Animator;
using aylo::plugins::animation::AnimatorSync;
using aylo::plugins::animation::AnimGraph;
using aylo::plugins::animation::followSync;
using aylo::plugins::animation::syncOf;

constexpr std::string_view kHero = R"([parameter name="speed" type=float]
[parameter name="shoot" type=trigger]
[state name="idle" clip="Idle"]
[state name="run" clip="Run"]
[transition from="idle" to="run" fade=0.2]
when = { parameter="speed", above=1 }
[layer name="upper"]
[state name="aim"]
[state name="shoot" clip="Shoot" loop=false]
[transition from="aim" to="shoot" fade=0.1]
when = { parameter="shoot" }
)";

AssetId id(std::string_view name) { return AssetId::fromPath(name); }

/// @brief A server's animator and a client's, on the hero graph, both in idle and aim.
struct Pair {
    AnimGraph graph = aylo::plugins::animation::readAnimGraph(kHero, "hero.animgraph");
    Animator server;
    Animator client;

    Pair() {
        for (Animator* animator : {&server, &client}) {
            aylo::plugins::animation::enterState(*animator, graph, 0, 0.0F);
            aylo::plugins::animation::LayerCursor cursor{.state = id("aim")};
            aylo::plugins::animation::storeLayerCursor(*animator, 1, graph.layers.size(), cursor);
        }
    }

    void follow(bool fresh = true) {
        const std::vector<float> lengths{2.0F, 1.0F};
        followSync(client, syncOf(server), fresh, &graph, lengths);
    }
};
}  // namespace

TEST(AnimatorSync, SaysWhatEachLayerPlaysAndWhatScriptsSet) {
    Pair pair;
    aylo::plugins::animation::setParameter(pair.server, id("speed"), 3.0F);
    aylo::plugins::animation::setLayerWeight(pair.server, id("upper"), 0.5F);
    aylo::plugins::animation::enterState(pair.server, pair.graph, 1, 0.2F);
    pair.server.fade = 0.05F;
    pair.server.time = 0.05F;

    const AnimatorSync sync = syncOf(pair.server);

    EXPECT_EQ(sync.clip, aylo::plugins::animation::clipId("Run"));
    EXPECT_EQ(sync.states, (std::vector<AssetId>{id("run"), id("aim")}));
    EXPECT_EQ(sync.times, (std::vector<float>{0.05F, 0.0F}));
    ASSERT_EQ(sync.fades.size(), 2U);
    EXPECT_FLOAT_EQ(sync.fades.at(0), 0.15F);
    EXPECT_FLOAT_EQ(sync.fades.at(1), 0.0F);
    EXPECT_EQ(sync.parameterNames, (std::vector<AssetId>{id("speed")}));
    EXPECT_EQ(sync.layerWeights, (std::vector<float>{0.5F}));

    // Only the times moved: nothing to send until the next resync.
    AnimatorSync later = sync;
    later.times.at(0) = 0.5F;
    later.fades.at(0) = 0.0F;
    EXPECT_TRUE(aylo::plugins::animation::sameButTimes(sync, later));
    later.parameterValues.at(0) = 4.0F;
    EXPECT_FALSE(aylo::plugins::animation::sameButTimes(sync, later));
}

TEST(AnimatorSync, AClientFollowsTheSpeedsTheServerSet) {
    Pair pair;
    const AnimatorSync before = syncOf(pair.server);
    aylo::plugins::animation::setLayerSpeed(pair.server, id("upper"), 0.5F);
    const AnimatorSync layer = syncOf(pair.server);
    EXPECT_FALSE(aylo::plugins::animation::sameButTimes(before, layer));
    pair.server.timeScale = 0.25F;
    EXPECT_FALSE(aylo::plugins::animation::sameButTimes(layer, syncOf(pair.server)));

    pair.follow(false);

    EXPECT_FLOAT_EQ(pair.client.timeScale, 0.25F);
    EXPECT_FLOAT_EQ(aylo::plugins::animation::layerSpeed(pair.client, pair.graph, 1), 0.5F);
}

TEST(AnimatorSync, AClientFollowsTheFilesTheServerReplaces) {
    Pair pair;
    const AnimatorSync before = syncOf(pair.server);
    pair.server.replacedAnimations = {id("rifle.glb")};
    pair.server.replacementAnimations = {id("pistol.glb")};
    const AnimatorSync pistol = syncOf(pair.server);
    EXPECT_FALSE(aylo::plugins::animation::sameButTimes(before, pistol));
    pair.follow(false);
    EXPECT_EQ(pair.client.replacedAnimations, (std::vector<AssetId>{id("rifle.glb")}));
    EXPECT_EQ(aylo::plugins::animation::playedFile(pair.client, id("rifle.glb")), id("pistol.glb"));

    pair.server.replacementAnimations = {id("knife.glb")};
    EXPECT_FALSE(aylo::plugins::animation::sameButTimes(pistol, syncOf(pair.server)));
    pair.server.replacedAnimations.clear();
    pair.server.replacementAnimations.clear();
    pair.follow(false);
    EXPECT_EQ(aylo::plugins::animation::playedFile(pair.client, id("rifle.glb")), id("rifle.glb"));
}

TEST(AnimatorSync, AClientEntersTheServersStateWithItsFadeAndTime) {
    Pair pair;
    aylo::plugins::animation::enterState(pair.server, pair.graph, 1, 0.2F);
    pair.server.time = 0.1F;
    pair.server.fade = 0.1F;
    aylo::plugins::animation::LayerCursor shooting{.state = id("shoot"), .time = 0.05F, .fadeDuration = 0.1F};
    aylo::plugins::animation::storeLayerCursor(pair.server, 1, pair.graph.layers.size(), shooting);
    aylo::plugins::animation::setParameter(pair.server, id("speed"), 3.0F);

    pair.follow(false);  // a new state is entered even with times already seen

    EXPECT_EQ(pair.client.state, id("run"));
    EXPECT_EQ(pair.client.clip, aylo::plugins::animation::clipId("Run"));
    EXPECT_EQ(pair.client.fromState, id("idle"));
    EXPECT_FLOAT_EQ(pair.client.fadeDuration, 0.1F);
    EXPECT_FLOAT_EQ(pair.client.time, 0.1F);
    EXPECT_EQ(pair.client.parameterValues, (std::vector<float>{3.0F}));
    const aylo::plugins::animation::LayerCursor upper = aylo::plugins::animation::layerCursor(pair.client, 1);
    EXPECT_EQ(upper.state, id("shoot"));
    EXPECT_EQ(upper.fromState, id("aim"));
    EXPECT_FLOAT_EQ(upper.fadeDuration, 0.1F);
    EXPECT_FLOAT_EQ(upper.time, 0.05F);
}

TEST(AnimatorSync, AClientSnapsItsTimeOnlyWhenFarOffAroundTheLoop) {
    Pair pair;
    pair.server.time = 1.0F;
    pair.client.time = 1.1F;
    pair.follow();
    EXPECT_FLOAT_EQ(pair.client.time, 1.1F) << "close enough: kept";

    pair.client.time = 1.5F;
    pair.follow(false);
    EXPECT_FLOAT_EQ(pair.client.time, 1.5F) << "times already followed: kept";
    pair.follow();
    EXPECT_FLOAT_EQ(pair.client.time, 1.0F) << "far off: snapped";

    // Around the loop of 2 seconds, 1.95 and 0.05 are 0.1 apart.
    pair.server.time = 1.95F;
    pair.client.time = 0.05F;
    pair.follow();
    EXPECT_FLOAT_EQ(pair.client.time, 0.05F);
}

TEST(AnimatorSync, AClientFollowsAClipTheServersScriptPlays) {
    Pair pair;
    pair.server.direct = true;
    pair.server.fromAnimations = pair.server.animations;
    pair.server.fromClip = pair.server.clip;
    pair.server.clip = aylo::plugins::animation::clipId("Wave");
    pair.server.fadeDuration = 0.3F;
    pair.server.speed = 2.0F;
    pair.client.speed = 0.5F;
    pair.client.loop = false;

    pair.follow();

    EXPECT_TRUE(pair.client.direct);
    EXPECT_FLOAT_EQ(pair.client.fromSpeed, 0.5F) << "the clip faded out goes on as it was";
    EXPECT_FALSE(pair.client.fromLoop);
    EXPECT_EQ(pair.client.clip, aylo::plugins::animation::clipId("Wave"));
    EXPECT_EQ(pair.client.fromClip, aylo::plugins::animation::clipId("Idle"));
    EXPECT_FLOAT_EQ(pair.client.fadeDuration, 0.3F);
    EXPECT_FLOAT_EQ(pair.client.speed, 2.0F);
    EXPECT_EQ(pair.client.state, id("idle"));
}
