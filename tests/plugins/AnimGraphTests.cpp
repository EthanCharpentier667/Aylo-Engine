/*
** EPITECH PROJECT, 2026
** aylo
** File description:
** AnimGraphTests
*/

#include <gtest/gtest.h>

#include <cstddef>
#include <glm/ext/vector_float3.hpp>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "core/asset/AssetId.hpp"
#include "plugins/animation/AnimGraph.hpp"
#include "plugins/animation/Animator.hpp"
#include "plugins/animation/exceptions/AnimGraphException.hpp"

namespace {
using aylo::core::asset::AssetId;
using aylo::plugins::animation::AnimGraph;
using aylo::plugins::animation::Comparison;
using aylo::plugins::animation::LayerMode;
using aylo::plugins::animation::ParameterType;
using aylo::plugins::animation::RagdollJoint;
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
              "hero.animgraph:2:2: unknown section 'stat', expected animgraph, parameter, state, layer, transition, "
              "clip or ragdoll");
    EXPECT_EQ(errorOf("[state name=\"idle\" clip=Idle]\n"), "hero.animgraph:1:25: 'clip' must be a string, in quotes");
    EXPECT_EQ(errorOf("[state name=\"idle\" colour=\"red\"]\n"),
              "hero.animgraph:1:20: unknown 'colour' of a state, expected 'name', 'clip', 'animations', 'speed', "
              "'loop', 'x', 'y', 'rootMotion', 'editorX', 'editorY'");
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
    EXPECT_NE(errorOf(states + "[parameter name=\"b\" type=bool]\n[transition from=\"a\" to=\"b\"]\n"
                               "when = { parameter=\"b\", atLeast=true }")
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
    EXPECT_NE(errorOf("[state name=\"a\"]\nwhen = { parameter=\"x\" }").find("only a blend state"), std::string::npos);
    EXPECT_NE(errorOf("[animgraph]\nwhen = { parameter=\"x\" }\n[state name=\"a\"]").find("takes no entries"),
              std::string::npos);
    EXPECT_NE(errorOf("[state name=\"a \n").find("ends on its line"), std::string::npos);
}

TEST(AnimGraph, ReadsBlendStatesOnOneAndTwoAxes) {
    const AnimGraph graph = readAnimGraph(R"([parameter name="speed" type=float]
[parameter name="moveX" type=float]
[parameter name="moveY" type=int]

[state name="move" x="speed"]
motion = { clip="Idle", x=0 }
motion = { clip="Walk", x=1.5 }
motion = { clip="Run", x=5, animations="models/run.glb" }

[state name="strafe" x="moveX" y="moveY" loop=false]
motion = { clip="Still", x=0, y=0 }
motion = { clip="Right", x=1, y=0 }
motion = { clip="Ahead", x=0, y=1 }
)",
                                          "blend.animgraph");

    const auto& move = graph.states.at(0);
    EXPECT_TRUE(move.isBlend());
    EXPECT_EQ(move.x, std::optional<std::size_t>{0});
    EXPECT_FALSE(move.y);
    EXPECT_EQ(move.clipId, AssetId{});
    ASSERT_EQ(move.motions.size(), 3U);
    EXPECT_EQ(move.motions.at(1).clipId, aylo::plugins::animation::clipId("Walk"));
    EXPECT_FLOAT_EQ(move.motions.at(2).x, 5.0F);
    EXPECT_EQ(move.motions.at(2).animations, AssetId::fromPath("models/run.glb"));

    const auto& strafe = graph.states.at(1);
    EXPECT_EQ(strafe.y, std::optional<std::size_t>{2});
    EXPECT_FALSE(strafe.loop);
    EXPECT_EQ(strafe.triangulation.triangles.size(), 1U);
}

TEST(AnimGraph, RefusesABlendThatCouldNotPlay) {
    const std::string parameters = "[parameter name=\"speed\" type=float]\n[parameter name=\"jump\" type=trigger]\n";
    EXPECT_NE(errorOf(parameters + "[state name=\"m\" x=\"speed\"]").find("needs 'motion' lines"), std::string::npos);
    EXPECT_NE(errorOf(parameters + "[state name=\"m\" x=\"speed\" clip=\"Walk\"]\nmotion = { clip=\"A\", x=0 }")
                  .find("takes its clips from its 'motion' lines, not 'clip'"),
              std::string::npos);
    EXPECT_NE(errorOf(parameters + "[state name=\"m\" x=\"jump\"]\nmotion = { clip=\"A\", x=0 }")
                  .find("a blend follows a float or int parameter, and 'jump' is not one"),
              std::string::npos);
    EXPECT_NE(errorOf(parameters + "[state name=\"m\" x=\"sped\"]\nmotion = { clip=\"A\", x=0 }")
                  .find("unknown parameter 'sped'"),
              std::string::npos);
    EXPECT_NE(errorOf(parameters + "[state name=\"m\" y=\"speed\"]").find("needs an 'x' one too"), std::string::npos);
    EXPECT_NE(errorOf(parameters + "[state name=\"m\" x=\"speed\"]\nmotion = { clip=\"A\" }").find("needs an x"),
              std::string::npos);
    EXPECT_NE(
        errorOf(parameters + "[state name=\"m\" x=\"speed\"]\nmotion = { clip=\"A\", x=0, y=1 }").find("takes no y"),
        std::string::npos);
    EXPECT_NE(errorOf(parameters + "[state name=\"m\" x=\"speed\" y=\"speed\"]\nmotion = { clip=\"A\", x=0 }")
                  .find("needs a y"),
              std::string::npos);
    EXPECT_NE(errorOf(parameters + "[state name=\"m\" x=\"speed\"]\nmotion = { clip=\"A\", x=1 }\n"
                                   "motion = { clip=\"B\", x=1 }")
                  .find("at the same place"),
              std::string::npos);
    EXPECT_NE(errorOf(parameters + "[state name=\"m\" x=\"speed\"]\nclip = { clip=\"A\", x=1 }")
                  .find("unknown entry 'clip' of a state, expected 'motion'"),
              std::string::npos);
}

TEST(AnimGraph, ReadsLayersWithTheirModesWeightsAndMasks) {
    const AnimGraph graph = readAnimGraph(R"([parameter name="shoot" type=trigger]
[state name="run" clip="Run"]
[transition from="none" to="shoot"]
when = { parameter="shoot" }
[layer name="upper" weight=0.5]
mask = { subtree="Spine" }
mask = { bone="Head" }
[state name="none"]
[state name="shoot" clip="Shoot" loop=false]
[layer name="breath" mode=additive]
[state name="breathe" clip="Breathe"]
)",
                                          "hero.animgraph");

    ASSERT_EQ(graph.layers.size(), 3U);
    EXPECT_EQ(graph.layers.at(0).name, "base");
    EXPECT_EQ(graph.layers.at(0).states, (std::vector<std::size_t>{0}));
    EXPECT_TRUE(graph.layers.at(0).subtrees.empty() && graph.layers.at(0).bones.empty());
    const auto& upper = graph.layers.at(1);
    EXPECT_EQ(upper.id, AssetId::fromPath("upper"));
    EXPECT_EQ(upper.mode, LayerMode::kOverride);
    EXPECT_FLOAT_EQ(upper.weight, 0.5F);
    EXPECT_EQ(upper.subtrees, (std::vector<std::string>{"Spine"}));
    EXPECT_EQ(upper.bones, (std::vector<std::string>{"Head"}));
    EXPECT_EQ(upper.states, (std::vector<std::size_t>{1, 2}));
    EXPECT_EQ(graph.states.at(2).layer, 1U);
    EXPECT_EQ(graph.layers.at(2).mode, LayerMode::kAdditive);
    EXPECT_FLOAT_EQ(graph.layers.at(2).weight, 1.0F);
    EXPECT_EQ(graph.findLayer("breath"), std::optional<std::size_t>{2});
    EXPECT_FALSE(graph.findLayer("legs"));
    // A transition may come before its layer; it belongs to the layer of its states.
    ASSERT_EQ(graph.transitions.size(), 1U);
    EXPECT_EQ(graph.transitions.at(0).to, 2U);
}

TEST(AnimGraph, RefusesLayersThatCouldNotPlay) {
    const std::string base = "[state name=\"a\"]\n";
    EXPECT_NE(errorOf("[layer name=\"upper\"]\n[state name=\"a\"]").find("the base layer needs a [state]"),
              std::string::npos);
    EXPECT_NE(errorOf(base + "[layer name=\"upper\"]\n[layer name=\"legs\"]\n[state name=\"b\"]")
                  .find("the layer 'upper' needs a [state] before the next [layer]"),
              std::string::npos);
    EXPECT_NE(errorOf(base + "[layer name=\"upper\"]").find("the layer 'upper' needs a [state]"), std::string::npos);
    EXPECT_NE(errorOf(base + "[layer name=\"base\"]\n[state name=\"b\"]").find("a layer 'base' is already declared"),
              std::string::npos);
    EXPECT_NE(errorOf(base + "[layer name=\"upper\" mode=blend]\n[state name=\"b\"]")
                  .find("'mode' must be override or additive"),
              std::string::npos);
    EXPECT_NE(errorOf(base + "[layer name=\"upper\" weight=2]\n[state name=\"b\"]").find("'weight' is from 0 to 1"),
              std::string::npos);
    EXPECT_NE(errorOf(base + "[layer name=\"upper\"]\nmask = { subtree=\"Spine\", bone=\"Head\" }\n[state name=\"b\"]")
                  .find("a mask takes one 'subtree' or one 'bone'"),
              std::string::npos);
    EXPECT_NE(errorOf(base + "[layer name=\"upper\"]\nwhen = { parameter=\"x\" }\n[state name=\"b\"]")
                  .find("expected 'mask'"),
              std::string::npos);
    EXPECT_NE(errorOf(base + "[layer name=\"upper\"]\n[state name=\"b\"]\n[transition from=\"a\" to=\"b\" exit=1]")
                  .find("between two states of the same layer"),
              std::string::npos);
}

TEST(AnimGraph, ReadsTheMarkersAndIntervalsOfClips) {
    const AnimGraph graph = readAnimGraph(R"([state name="walk" clip="Walk"]
[clip name="Walk"]
marker = { name="footstep", at=0.25, side="client" }
interval = { name="hit", from=0.3, to=0.6, side="server" }
marker = { name="whoosh", at=1 }
[clip name="Walk" animations="models/other.glb"]
marker = { name="other", at=0 }
)",
                                          "hero.animgraph");

    ASSERT_EQ(graph.clips.size(), 2U);
    const auto& walk = graph.clips.at(0);
    ASSERT_EQ(walk.markers.size(), 3U);
    EXPECT_EQ(walk.markers.at(0).name, "footstep");
    EXPECT_EQ(walk.markers.at(0).side, aylo::plugins::animation::MarkerSide::kClient);
    EXPECT_FALSE(walk.markers.at(0).to);
    EXPECT_FLOAT_EQ(walk.markers.at(1).from, 0.3F);
    EXPECT_EQ(walk.markers.at(1).to, std::optional<float>{0.6F});
    EXPECT_EQ(walk.markers.at(2).side, aylo::plugins::animation::MarkerSide::kBoth);
    const AssetId clip = aylo::plugins::animation::clipId("Walk");
    EXPECT_EQ(graph.findClip(AssetId::fromPath("models/other.glb"), clip), &graph.clips.at(1));
    EXPECT_EQ(graph.findClip(AssetId::fromPath("models/hero.glb"), clip), &graph.clips.at(0)) << "any file";
    EXPECT_EQ(graph.findClip(AssetId::fromPath("models/hero.glb"), aylo::plugins::animation::clipId("Run")), nullptr);
}

TEST(AnimGraph, RefusesMarkersThatCouldNotBePassed) {
    const std::string base = "[state name=\"a\"]\n[clip name=\"Walk\"]\n";
    EXPECT_NE(errorOf(base + "marker = { name=\"s\", at=2 }").find("'at' is a part of the clip, from 0 to 1"),
              std::string::npos);
    EXPECT_NE(errorOf(base + "marker = { name=\"s\" }").find("'marker' needs 'at'"), std::string::npos);
    EXPECT_NE(errorOf(base + "interval = { name=\"h\", from=0.5, to=0.2 }").find("'to' is above 'from'"),
              std::string::npos);
    EXPECT_NE(errorOf(base + "marker = { name=\"s\", at=0.5, side=\"everyone\" }")
                  .find("'side' is \"server\", \"client\" or \"both\""),
              std::string::npos);
    EXPECT_NE(errorOf(base + "event = { name=\"s\" }").find("expected 'marker' or 'interval'"), std::string::npos);
    EXPECT_NE(errorOf(base + "[clip name=\"Walk\"]").find("already has a [clip] section"), std::string::npos);
}

TEST(AnimGraph, ReadsTheBodiesOfARagdoll) {
    const AnimGraph graph = readAnimGraph(R"([state name="idle"]
[ragdoll]
body = { bone="hips", tip="spine", radius=0.12, mass=12 }
body = { bone="head" }
body = { bone="calf_l", joint="hinge", min=0, max=130 }
)",
                                          "hero.animgraph");

    ASSERT_EQ(graph.ragdoll.size(), 3U);
    EXPECT_EQ(graph.ragdoll.at(0).bone, "hips");
    EXPECT_EQ(graph.ragdoll.at(0).tip, "spine");
    EXPECT_EQ(graph.ragdoll.at(0).radius, 0.12F);
    EXPECT_EQ(graph.ragdoll.at(0).mass, 12.0F);
    EXPECT_EQ(graph.ragdoll.at(1).joint, RagdollJoint::kCone);
    EXPECT_EQ(graph.ragdoll.at(1).swing, 45.0F);
    EXPECT_EQ(graph.ragdoll.at(1).twist, 20.0F);
    EXPECT_EQ(graph.ragdoll.at(2).joint, RagdollJoint::kHinge);
    EXPECT_EQ(graph.ragdoll.at(2).axis, glm::vec3(1.0F, 0.0F, 0.0F));
    EXPECT_EQ(graph.ragdoll.at(2).max, 130.0F);
}

TEST(AnimGraph, RefusesARagdollThatCouldNotFall) {
    const auto ragdoll = [](std::string_view bodies) {
        return errorOf("[state name=\"idle\"]\n[ragdoll]\n" + std::string{bodies});
    };
    EXPECT_EQ(ragdoll(""), "hero.animgraph:2:2: a ragdoll needs a body, as body = { bone=\"hips\" }");
    EXPECT_NE(ragdoll("bone = { bone=\"hips\" }").find("unknown entry 'bone' of a ragdoll"), std::string::npos);
    EXPECT_NE(ragdoll("body = { mass=2 }").find("a body needs a bone"), std::string::npos);
    EXPECT_NE(ragdoll("body = { bone=\"a\" }\nbody = { bone=\"a\" }").find("already has a body"), std::string::npos);
    EXPECT_NE(ragdoll("body = { bone=\"a\", radius=0 }").find("'radius' is above 0"), std::string::npos);
    EXPECT_NE(ragdoll("body = { bone=\"a\", joint=\"ball\" }").find("'joint' is"), std::string::npos);
    EXPECT_NE(ragdoll("body = { bone=\"a\", swing=200 }").find("from 0 to 180"), std::string::npos);
    EXPECT_NE(ragdoll("body = { bone=\"a\", max=20 }").find("whose joint is \"hinge\""), std::string::npos);
    EXPECT_NE(ragdoll("body = { bone=\"a\", joint=\"hinge\", swing=20 }").find("whose joint is \"cone\""),
              std::string::npos);
    EXPECT_NE(ragdoll("body = { bone=\"a\", joint=\"hinge\", max=20 }").find("needs 'min' and 'max'"),
              std::string::npos);
    EXPECT_NE(ragdoll("body = { bone=\"a\" }\n[ragdoll]\nbody = { bone=\"b\" }").find("one [ragdoll] section"),
              std::string::npos);
}
