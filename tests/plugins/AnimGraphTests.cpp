/*
** EPITECH PROJECT, 2026
** aylo
** File description:
** AnimGraphTests
*/

#include <gtest/gtest.h>

#include <optional>
#include <string>
#include <string_view>

#include "core/asset/AssetId.hpp"
#include "plugins/animation/AnimGraph.hpp"
#include "plugins/animation/Animator.hpp"
#include "plugins/animation/exceptions/AnimGraphException.hpp"

namespace {
using aylo::core::asset::AssetId;
using aylo::plugins::animation::AnimGraph;
using aylo::plugins::animation::Comparison;
using aylo::plugins::animation::ParameterType;
using aylo::plugins::animation::readAnimGraph;
using aylo::plugins::animation::exceptions::AnimGraphException;

constexpr std::string_view kHero = R"(# The hero's moves.
[animgraph format=1 fade=0.25]

[parameter name="speed" type=float]
[parameter name="grounded" type=bool default=true]
[parameter name="attack" type=trigger]
[parameter name="combo" type=int default=2]

[state name="idle" clip="Idle"]
[state name="walk" clip="Walk" speed=1.5]
[state name="attack" clip="Swing" animations="models/../models/attacks.glb" loop=false]

[transition from="idle" to="walk" fade=0.1]
when = { parameter="speed", above=0.1 }
when = { parameter="grounded", equals=true }

[transition from="*" to="attack"]
when = { parameter="attack" }

[transition from="attack" to="idle" exit=1]
)";

/// @return The message readAnimGraph() throws for @p text, or an empty string when it reads it.
std::string errorOf(std::string_view text) {
    try {
        static_cast<void>(readAnimGraph(text, "hero.animgraph"));
    } catch (const AnimGraphException& error) {
        return error.what();
    }
    return {};
}
}  // namespace

TEST(AnimGraph, ReadsParametersStatesAndTransitions) {
    const AnimGraph graph = readAnimGraph(kHero, "hero.animgraph");

    EXPECT_EQ(graph.path, "hero.animgraph");
    EXPECT_FLOAT_EQ(graph.fade, 0.25F);
    ASSERT_EQ(graph.parameters.size(), 4U);
    EXPECT_EQ(graph.parameters.at(0).type, ParameterType::kFloat);
    EXPECT_EQ(graph.parameters.at(0).id, AssetId::fromPath("speed"));
    EXPECT_FLOAT_EQ(graph.parameters.at(1).defaultValue, 1.0F);
    EXPECT_EQ(graph.parameters.at(2).type, ParameterType::kTrigger);
    EXPECT_FLOAT_EQ(graph.parameters.at(3).defaultValue, 2.0F);

    ASSERT_EQ(graph.states.size(), 3U);
    EXPECT_EQ(graph.states.at(0).clipId, aylo::plugins::animation::clipId("Idle"));
    EXPECT_EQ(graph.states.at(0).animations, AssetId{});
    EXPECT_FLOAT_EQ(graph.states.at(1).speed, 1.5F);
    EXPECT_EQ(graph.states.at(2).animationsPath, "models/attacks.glb");
    EXPECT_EQ(graph.states.at(2).animations, AssetId::fromPath("models/attacks.glb"));
    EXPECT_FALSE(graph.states.at(2).loop);
    EXPECT_EQ(graph.findState(AssetId::fromPath("walk")), std::optional<std::size_t>{1});

    ASSERT_EQ(graph.transitions.size(), 3U);
    EXPECT_EQ(graph.transitions.at(0).from, std::optional<std::size_t>{0});
    EXPECT_FLOAT_EQ(graph.transitions.at(0).fade, 0.1F);
    ASSERT_EQ(graph.transitions.at(0).conditions.size(), 2U);
    EXPECT_EQ(graph.transitions.at(0).conditions.at(0).comparison, Comparison::kAbove);
    EXPECT_FLOAT_EQ(graph.transitions.at(0).conditions.at(1).value, 1.0F);
    EXPECT_FALSE(graph.transitions.at(1).from);
    EXPECT_FLOAT_EQ(graph.transitions.at(1).fade, 0.25F);  // the graph's
    EXPECT_EQ(graph.transitions.at(1).conditions.at(0).comparison, Comparison::kSet);
    EXPECT_EQ(graph.transitions.at(2).exit, std::optional<float>{1.0F});
    EXPECT_EQ(graph.transitions.at(2).line, 20U);
}

TEST(AnimGraph, ATransitionMayComeBeforeWhatItNames) {
    const AnimGraph graph = readAnimGraph(R"([transition from="a" to="b"]
when = { parameter="go" }
[state name="a"]
[state name="b" clip="B"]
[parameter name="go" type=trigger]
)",
                                          "order.animgraph");
    EXPECT_EQ(graph.transitions.at(0).to, 1U);
    EXPECT_EQ(graph.states.at(0).clipId, AssetId{});  // no clip: the rest pose
}

TEST(AnimGraph, NamesTheFileTheLineAndTheColumnOfAMistake) {
    EXPECT_EQ(errorOf("[state name=\"idle\"]\n[stat name=\"x\"]\n"),
              "hero.animgraph:2:2: unknown section 'stat', expected animgraph, parameter, state or transition");
    EXPECT_EQ(errorOf("[state name=\"idle\" clip=Idle]\n"), "hero.animgraph:1:25: 'clip' must be a string, in quotes");
    EXPECT_EQ(errorOf("[state name=\"idle\" colour=\"red\"]\n"),
              "hero.animgraph:1:20: unknown 'colour' of a state, expected 'name', 'clip', 'animations', 'speed', "
              "'loop'");
    EXPECT_EQ(errorOf("[state name=\"idle\"]\n[transition from=\"idle\" to=\"run\" exit=1]\n"),
              "hero.animgraph:2:28: unknown state 'run'");
    EXPECT_EQ(errorOf("# nothing\n"), "hero.animgraph: an animation graph needs a [state]");
}

TEST(AnimGraph, RefusesWhatCouldNeverWork) {
    const std::string states = "[state name=\"a\"]\n[state name=\"b\"]\n";
    EXPECT_NE(errorOf(states + "[parameter name=\"t\" type=trigger default=1]").find("a trigger has no default"),
              std::string::npos);
    EXPECT_NE(errorOf(states + "[parameter name=\"n\" type=int default=1.5]").find("whole number"), std::string::npos);
    EXPECT_NE(errorOf(states + "[parameter name=\"n\" type=text]").find("float, int, bool or trigger"),
              std::string::npos);
    EXPECT_NE(errorOf(states + "[parameter name=\"b\" type=bool]\n[transition from=\"a\" to=\"b\"]\n"
                               "when = { parameter=\"b\", above=0 }")
                  .find("tested with equals or differs"),
              std::string::npos);
    EXPECT_NE(errorOf(states + "[parameter name=\"t\" type=trigger]\n[transition from=\"a\" to=\"b\"]\n"
                               "when = { parameter=\"t\", equals=1 }")
                  .find("takes no comparison"),
              std::string::npos);
    EXPECT_NE(errorOf(states + "[parameter name=\"f\" type=float]\n[transition from=\"a\" to=\"b\"]\n"
                               "when = { parameter=\"f\", above=1, below=2 }")
                  .find("takes one of"),
              std::string::npos);
    EXPECT_NE(errorOf(states + "[transition from=\"a\" to=\"b\"]").find("needs a 'when' or an 'exit'"),
              std::string::npos);
    EXPECT_NE(errorOf(states + "[transition from=\"a\" to=\"b\" exit=2]").find("from 0 to 1"), std::string::npos);
    EXPECT_NE(errorOf(states + "[state name=\"a\"]").find("a state 'a' is already declared"), std::string::npos);
    EXPECT_NE(errorOf(states + "[animgraph format=1]").find("comes first"), std::string::npos);
    EXPECT_NE(errorOf("[animgraph format=2]\n" + states).find("this engine reads format 1"), std::string::npos);
    EXPECT_NE(errorOf("[state name=\"a\"]\nwhen = { parameter=\"x\" }").find("takes no entries"), std::string::npos);
    EXPECT_NE(errorOf("[state name=\"a \n").find("ends on its line"), std::string::npos);
}
