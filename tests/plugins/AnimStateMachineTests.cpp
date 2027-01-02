/*
** EPITECH PROJECT, 2026
** aylo
** File description:
** AnimStateMachineTests
*/

#include <gtest/gtest.h>

#include <cstddef>
#include <optional>
#include <string_view>

#include "core/asset/AssetId.hpp"
#include "plugins/animation/AnimGraph.hpp"
#include "plugins/animation/Animator.hpp"
#include "plugins/animation/StateMachine.hpp"

namespace {
using aylo::core::asset::AssetId;
using aylo::plugins::animation::Animator;
using aylo::plugins::animation::AnimGraph;
using aylo::plugins::animation::clipId;
using aylo::plugins::animation::parameterValue;
using aylo::plugins::animation::readAnimGraph;
using aylo::plugins::animation::setParameter;
using aylo::plugins::animation::stepGraph;

constexpr std::string_view kHero = R"([animgraph fade=0.3]
[parameter name="speed" type=float]
[parameter name="attack" type=trigger]
[parameter name="grounded" type=bool default=true]

[state name="idle" clip="Idle"]
[state name="walk" clip="Walk"]
[state name="run" clip="Run" speed=1.25]
[state name="attack" clip="Swing" loop=false animations="models/attacks.glb"]

[transition from="*" to="attack" fade=0.05]
when = { parameter="attack" }
[transition from="idle" to="walk" fade=0.2]
when = { parameter="speed", above=0.1 }
[transition from="walk" to="run"]
when = { parameter="speed", above=3 }
when = { parameter="grounded", equals=true }
[transition from="walk" to="idle"]
when = { parameter="speed", below=0.1 }
[transition from="run" to="walk"]
when = { parameter="speed", below=3 }
[transition from="attack" to="idle" exit=0.9]
)";

/// @return The id of the state named @p name.
AssetId state(std::string_view name) { return AssetId::fromPath(name); }

/// @brief An animator in the hero graph.
struct Hero {
    AnimGraph graph = readAnimGraph(kHero, "hero.animgraph");
    Animator animator;

    /// @brief One step, with a clip of 1 second.
    std::optional<std::size_t> step() { return stepGraph(animator, graph, 1.0F); }
    void set(std::string_view name, float value) { setParameter(animator, AssetId::fromPath(name), value); }
};
}  // namespace

TEST(AnimStateMachine, StartsInTheFirstStateWithoutAFade) {
    Hero hero;

    EXPECT_EQ(hero.step(), std::optional<std::size_t>{0});
    EXPECT_EQ(hero.animator.state, state("idle"));
    EXPECT_EQ(hero.animator.clip, clipId("Idle"));
    EXPECT_TRUE(hero.animator.playing);
    EXPECT_TRUE(hero.animator.loop);
    EXPECT_FLOAT_EQ(hero.animator.fadeDuration, 0.0F);
    // Nothing set: it stays.
    EXPECT_FALSE(hero.step());
}

TEST(AnimStateMachine, PassesTheFirstTransitionWhoseConditionsAllHold) {
    Hero hero;
    static_cast<void>(hero.step());
    hero.animator.time = 0.4F;

    hero.set("speed", 1.0F);
    EXPECT_EQ(hero.step(), std::optional<std::size_t>{1});
    EXPECT_EQ(hero.animator.clip, clipId("Walk"));
    EXPECT_FLOAT_EQ(hero.animator.time, 0.0F);
    // It fades from the clip it left, where it was.
    EXPECT_EQ(hero.animator.fromClip, clipId("Idle"));
    EXPECT_FLOAT_EQ(hero.animator.fromTime, 0.4F);
    EXPECT_FLOAT_EQ(hero.animator.fadeDuration, 0.2F);

    // Every condition must hold.
    hero.set("speed", 5.0F);
    hero.set("grounded", 0.0F);
    EXPECT_FALSE(hero.step());
    hero.set("grounded", 1.0F);
    EXPECT_EQ(hero.step(), std::optional<std::size_t>{2});
    EXPECT_FLOAT_EQ(hero.animator.speed, 1.25F);
    EXPECT_FLOAT_EQ(hero.animator.fadeDuration, 0.3F);  // the graph's fade
    EXPECT_FLOAT_EQ(hero.animator.fromSpeed, 1.0F) << "the walk goes on at its own speed";

    // One transition a step: walk, then idle.
    hero.set("speed", 0.0F);
    EXPECT_EQ(hero.step(), std::optional<std::size_t>{1});
    EXPECT_EQ(hero.step(), std::optional<std::size_t>{0});
}

TEST(AnimStateMachine, AtLeastAndAtMostTakeTheirValueIn) {
    const AnimGraph graph = readAnimGraph(R"([parameter name="combo" type=int]
[state name="rest" clip="Rest"]
[state name="swing" clip="Swing"]
[transition from="rest" to="swing"]
when = { parameter="combo", atLeast=2 }
[transition from="swing" to="rest"]
when = { parameter="combo", atMost=1 }
)",
                                          "combo.animgraph");
    Animator animator;
    const auto stateAt = [&](float combo) {
        setParameter(animator, AssetId::fromPath("combo"), combo);
        static_cast<void>(stepGraph(animator, graph, 1.0F));
        return animator.state;
    };
    EXPECT_EQ(stateAt(0.0F), state("rest"));
    EXPECT_EQ(stateAt(1.0F), state("rest"));
    EXPECT_EQ(stateAt(2.0F), state("swing"));
    EXPECT_EQ(stateAt(1.0F), state("rest"));
}

TEST(AnimStateMachine, ConsumesATriggerOnceAndWaitsForTheExitTime) {
    Hero hero;
    static_cast<void>(hero.step());

    hero.set("attack", 1.0F);
    EXPECT_EQ(hero.step(), std::optional<std::size_t>{3});
    EXPECT_FALSE(hero.animator.loop);
    EXPECT_EQ(hero.animator.animations, AssetId::fromPath("models/attacks.glb"));
    EXPECT_FLOAT_EQ(parameterValue(hero.animator, hero.graph.parameters.at(1)), 0.0F);
    // "*" never re-enters the state it leads to, and the trigger is spent.
    EXPECT_FALSE(hero.step());

    hero.animator.time = 0.5F;
    EXPECT_FALSE(hero.step());
    hero.animator.time = 0.95F;
    EXPECT_EQ(hero.step(), std::optional<std::size_t>{0});
}

TEST(AnimStateMachine, AParameterNoScriptSetHasItsDefault) {
    Hero hero;
    EXPECT_FLOAT_EQ(parameterValue(hero.animator, hero.graph.parameters.at(2)), 1.0F);
    hero.set("grounded", 0.0F);
    EXPECT_FLOAT_EQ(parameterValue(hero.animator, hero.graph.parameters.at(2)), 0.0F);
    EXPECT_EQ(hero.animator.parameterNames.size(), 1U);
    hero.set("grounded", 1.0F);
    EXPECT_EQ(hero.animator.parameterNames.size(), 1U);
}

TEST(AnimStateMachine, GoesBackToItsStateClipAfterTheScriptPlayedAnother) {
    Hero hero;
    static_cast<void>(hero.step());
    hero.animator.clip = clipId("Wave");  // engine.animation.play, then resume

    EXPECT_EQ(hero.step(), std::optional<std::size_t>{0});
    EXPECT_EQ(hero.animator.clip, clipId("Idle"));
    EXPECT_EQ(hero.animator.fromClip, clipId("Wave"));
    EXPECT_FLOAT_EQ(hero.animator.fadeDuration, 0.3F);
}

TEST(AnimStateMachine, ANewGraphKeepsTheStateItStillHas) {
    Hero hero;
    static_cast<void>(hero.step());
    hero.set("speed", 1.0F);
    static_cast<void>(hero.step());
    hero.animator.time = 0.5F;

    // Reloaded with the same states: walk goes on where it was.
    hero.graph = readAnimGraph(kHero, "hero.animgraph");
    EXPECT_FALSE(hero.step());
    EXPECT_EQ(hero.animator.state, state("walk"));
    EXPECT_FLOAT_EQ(hero.animator.time, 0.5F);

    // Reloaded without walk: the first state.
    hero.graph = readAnimGraph("[state name=\"rest\" clip=\"Rest\"]", "hero.animgraph");
    EXPECT_EQ(hero.step(), std::optional<std::size_t>{0});
    EXPECT_EQ(hero.animator.state, state("rest"));
}

TEST(AnimStateMachine, ALayerRunsItsOwnStatesOnTheSameParameters) {
    const AnimGraph graph = readAnimGraph(R"([parameter name="shoot" type=trigger]
[state name="run" clip="Run"]
[layer name="upper" weight=0.25]
[state name="none"]
[state name="shoot" clip="Shoot" loop=false]
[transition from="*" to="shoot" fade=0.1]
when = { parameter="shoot" }
[transition from="shoot" to="none" exit=1 fade=0.2]
)",
                                          "hero.animgraph");
    Animator animator;
    aylo::plugins::animation::LayerCursor cursor = aylo::plugins::animation::layerCursor(animator, 1);
    EXPECT_EQ(aylo::plugins::animation::stepLayer(animator, graph, 1, cursor, std::nullopt),
              std::optional<std::size_t>{1});
    EXPECT_EQ(cursor.state, state("none"));
    EXPECT_FLOAT_EQ(cursor.fadeDuration, 0.0F);

    // The base layer does not take a transition of another layer, nor consume its trigger.
    setParameter(animator, AssetId::fromPath("shoot"), 1.0F);
    EXPECT_EQ(stepGraph(animator, graph, 1.0F), std::optional<std::size_t>{0});
    EXPECT_FALSE(stepGraph(animator, graph, 1.0F));
    EXPECT_FLOAT_EQ(parameterValue(animator, graph.parameters.at(0)), 1.0F);

    EXPECT_EQ(aylo::plugins::animation::stepLayer(animator, graph, 1, cursor, std::nullopt),
              std::optional<std::size_t>{2});
    EXPECT_EQ(cursor.state, state("shoot"));
    EXPECT_EQ(cursor.fromState, state("none"));
    EXPECT_FLOAT_EQ(cursor.fadeDuration, 0.1F);
    EXPECT_FLOAT_EQ(parameterValue(animator, graph.parameters.at(0)), 0.0F);

    cursor.time = 0.5F;
    EXPECT_FALSE(aylo::plugins::animation::stepLayer(animator, graph, 1, cursor, 1.0F));
    cursor.time = 1.0F;
    EXPECT_EQ(aylo::plugins::animation::stepLayer(animator, graph, 1, cursor, 1.0F), std::optional<std::size_t>{1});

    aylo::plugins::animation::storeLayerCursor(animator, 1, graph.layers.size(), cursor);
    ASSERT_EQ(animator.layerStates.size(), 1U);
    EXPECT_EQ(animator.layerStates.at(0), state("none"));
    EXPECT_FLOAT_EQ(animator.layerFadeDurations.at(0), 0.2F);
    EXPECT_EQ(aylo::plugins::animation::layerCursor(animator, 1).fromState, state("shoot"));
}

TEST(AnimStateMachine, ALayerWeighsWhatTheScriptSetOrTheGraphsWeight) {
    const AnimGraph graph = readAnimGraph(R"([state name="run"]
[layer name="upper" weight=0.25]
[state name="none"]
)",
                                          "hero.animgraph");
    Animator animator;
    EXPECT_FLOAT_EQ(aylo::plugins::animation::layerWeight(animator, graph, 1), 0.25F);
    aylo::plugins::animation::setLayerWeight(animator, AssetId::fromPath("upper"), 0.75F);
    EXPECT_FLOAT_EQ(aylo::plugins::animation::layerWeight(animator, graph, 1), 0.75F);
    aylo::plugins::animation::setLayerWeight(animator, AssetId::fromPath("upper"), 3.0F);
    EXPECT_EQ(animator.layerNames.size(), 1U);
    EXPECT_FLOAT_EQ(aylo::plugins::animation::layerWeight(animator, graph, 1), 1.0F);
}

TEST(AnimStateMachine, ALayerPlaysAtTheSpeedTheScriptSetOrItsOwn) {
    const AnimGraph graph = readAnimGraph(R"([state name="run"]
[layer name="upper"]
[state name="none"]
)",
                                          "hero.animgraph");
    Animator animator;
    EXPECT_FLOAT_EQ(aylo::plugins::animation::layerSpeed(animator, graph, 1), 1.0F);
    aylo::plugins::animation::setLayerSpeed(animator, AssetId::fromPath("upper"), 0.5F);
    aylo::plugins::animation::setLayerSpeed(animator, AssetId::fromPath("base"), 2.0F);
    aylo::plugins::animation::setLayerSpeed(animator, AssetId::fromPath("upper"), -1.0F);
    EXPECT_EQ(animator.layerSpeedNames.size(), 2U);
    EXPECT_FLOAT_EQ(aylo::plugins::animation::layerSpeed(animator, graph, 0), 2.0F);
    EXPECT_FLOAT_EQ(aylo::plugins::animation::layerSpeed(animator, graph, 1), -1.0F);
    EXPECT_TRUE(animator.layerNames.empty()) << "a speed gives the layer no weight";
}

TEST(AnimStateMachine, AFrozenAnimatorKeepsItsTriggersForLater) {
    const AnimGraph graph = readAnimGraph(R"([parameter name="jump" type=trigger]
[state name="idle"]
[state name="jump"]
[transition from="idle" to="jump"]
when = { parameter="jump" }
)",
                                          "hero.animgraph");
    Animator animator{.timeScale = 0.0F};
    EXPECT_EQ(aylo::plugins::animation::stepGraph(animator, graph, 1.0F), std::optional<std::size_t>{0})
        << "it still enters its first state";
    aylo::plugins::animation::setParameter(animator, AssetId::fromPath("jump"), 1.0F);
    EXPECT_FALSE(aylo::plugins::animation::stepGraph(animator, graph, 1.0F));
    animator.timeScale = 1.0F;
    EXPECT_EQ(aylo::plugins::animation::stepGraph(animator, graph, 1.0F), std::optional<std::size_t>{1});
}
