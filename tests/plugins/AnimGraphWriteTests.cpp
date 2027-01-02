/*
** EPITECH PROJECT, 2026
** aylo
** File description:
** AnimGraphWriteTests
*/

#include <gtest/gtest.h>

#include <glm/ext/vector_float2.hpp>
#include <glm/ext/vector_float3.hpp>
#include <optional>
#include <string>
#include <string_view>

#include "plugins/animation/AnimGraph.hpp"

namespace {
using aylo::plugins::animation::AnimGraph;
using aylo::plugins::animation::Comparison;
using aylo::plugins::animation::LayerMode;
using aylo::plugins::animation::MarkerSide;
using aylo::plugins::animation::RagdollJoint;
using aylo::plugins::animation::readAnimGraph;
using aylo::plugins::animation::writeAnimGraph;

/// @brief Every kind of section, key and entry of the format.
constexpr std::string_view kEverything = R"(
[animgraph format=1 fade=0.25 root="Hips"]
[transition from="*" to="attack" fade=0.05]
when = { parameter="attack" }
[parameter name="speed" type=float default=0.5]
[parameter name="moveX" type=float]
[parameter name="grounded" type=bool default=true]
[parameter name="attack" type=trigger]
[parameter name="combo" type=int default=2]
[state name="idle" clip="Idle" editorX=40 editorY=-12.5]
[state name="move" x="speed" speed=1.2 rootMotion=true]
motion = { clip="Walk", x=0 }
motion = { clip="Run", x=5, animations="run/../run.fbx" }
[state name="strafe" x="moveX" y="speed" loop=false]
motion = { clip="Left", x=-1, y=0 }
motion = { clip="Right", x=1, y=0 }
motion = { clip="Forward", x=0, y=1 }
[state name="attack" clip="Swing \"hard\"" animations="attacks.glb" loop=false]
[transition from="idle" to="move"]
when = { parameter="speed", above=0.1 }
when = { parameter="grounded", equals=true }
[transition from="move" to="idle" exit=0.5]
when = { parameter="combo", differs=3 }
[transition from="attack" to="idle" exit=1]
[layer name="upper" mode=additive weight=0.75]
mask = { subtree="Spine" }
mask = { bone="Head" }
[state name="wave" clip="Wave"]
[state name="rest"]
[transition from="rest" to="wave"]
when = { parameter="speed", below=2 }
when = { parameter="speed", atLeast=0.5 }
when = { parameter="combo", atMost=3 }
[clip name="Walk"]
marker = { name="footstep", at=0.25, side="client" }
interval = { name="hit", from=0.3, to=0.55, side="server" }
[clip name="Run" animations="run.fbx"]
marker = { name="step", at=0 }
[ragdoll]
body = { bone="Hips", tip="Spine", radius=0.12, mass=12 }
body = { bone="Head", swing=30, twist=40 }
body = { bone="Knee", joint="hinge", axisZ=-1, min=-5, max=130 }
body = { bone="Foot", joint="fixed" }
)";
}  // namespace

TEST(AnimGraphWrite, WritesAGraphThatReadsBackTheSame) {
    const AnimGraph read = readAnimGraph(kEverything, "hero.animgraph");
    const std::string text = writeAnimGraph(read);
    const AnimGraph again = readAnimGraph(text, "hero.animgraph");

    EXPECT_EQ(writeAnimGraph(again), text) << text;
    EXPECT_EQ(again.fade, 0.25F);
    EXPECT_EQ(again.root, "Hips");
    ASSERT_EQ(again.parameters.size(), 5U);
    EXPECT_EQ(again.parameters.at(0).defaultValue, 0.5F);
    EXPECT_EQ(again.parameters.at(2).defaultValue, 1.0F);
    EXPECT_EQ(again.parameters.at(4).defaultValue, 2.0F);
    ASSERT_EQ(again.states.size(), 6U);
    EXPECT_EQ(again.states.at(0).place, std::optional{glm::vec2(40.0F, -12.5F)});
    EXPECT_FALSE(again.states.at(1).place);
    EXPECT_EQ(again.states.at(1).speed, 1.2F);
    EXPECT_TRUE(again.states.at(1).rootMotion);
    ASSERT_EQ(again.states.at(1).motions.size(), 2U);
    EXPECT_EQ(again.states.at(1).motions.at(1).animationsPath, "run.fbx");
    EXPECT_EQ(again.states.at(2).y, std::optional<std::size_t>{0});
    EXPECT_FALSE(again.states.at(2).triangulation.triangles.empty());
    EXPECT_EQ(again.states.at(3).clip, "Swing \"hard\"");
    EXPECT_FALSE(again.states.at(3).loop);
    ASSERT_EQ(again.layers.size(), 2U);
    EXPECT_EQ(again.layers.at(1).mode, LayerMode::kAdditive);
    EXPECT_EQ(again.layers.at(1).weight, 0.75F);
    EXPECT_EQ(again.layers.at(1).subtrees, std::vector<std::string>{"Spine"});
    EXPECT_EQ(again.layers.at(1).bones, std::vector<std::string>{"Head"});
    ASSERT_EQ(again.transitions.size(), 5U);
    EXPECT_FALSE(again.transitions.at(0).from);
    EXPECT_EQ(again.transitions.at(0).fade, 0.05F);
    EXPECT_EQ(again.transitions.at(1).fade, 0.25F);
    EXPECT_EQ(again.transitions.at(1).conditions.at(1).comparison, Comparison::kEquals);
    EXPECT_EQ(again.transitions.at(2).exit, std::optional{0.5F});
    EXPECT_EQ(again.transitions.at(2).conditions.at(0).comparison, Comparison::kDiffers);
    EXPECT_EQ(again.transitions.at(4).conditions.at(1).comparison, Comparison::kAtLeast);
    EXPECT_EQ(again.transitions.at(4).conditions.at(1).value, 0.5F);
    EXPECT_EQ(again.transitions.at(4).conditions.at(2).comparison, Comparison::kAtMost);
    ASSERT_EQ(again.clips.size(), 2U);
    EXPECT_EQ(again.clips.at(0).markers.at(1).to, std::optional{0.55F});
    EXPECT_EQ(again.clips.at(0).markers.at(1).side, MarkerSide::kServer);
    EXPECT_EQ(again.clips.at(1).animationsPath, "run.fbx");
    ASSERT_EQ(again.ragdoll.size(), 4U);
    EXPECT_EQ(again.ragdoll.at(0).tip, "Spine");
    EXPECT_EQ(again.ragdoll.at(0).radius, 0.12F);
    EXPECT_EQ(again.ragdoll.at(0).mass, 12.0F);
    EXPECT_EQ(again.ragdoll.at(1).swing, 30.0F);
    EXPECT_EQ(again.ragdoll.at(1).twist, 40.0F);
    EXPECT_EQ(again.ragdoll.at(2).joint, RagdollJoint::kHinge);
    EXPECT_EQ(again.ragdoll.at(2).axis, glm::vec3(0.0F, 0.0F, -1.0F));
    EXPECT_EQ(again.ragdoll.at(2).min, -5.0F);
    EXPECT_EQ(again.ragdoll.at(2).max, 130.0F);
    EXPECT_EQ(again.ragdoll.at(3).joint, RagdollJoint::kFixed);
}

TEST(AnimGraphWrite, LeavesTheDefaultsOut) {
    const std::string text =
        writeAnimGraph(readAnimGraph("[state name=\"idle\" clip=\"Idle\" speed=1 loop=true]", "a.animgraph"));

    EXPECT_EQ(text, "[animgraph format=1 fade=0.2]\n\n[state name=\"idle\" clip=\"Idle\"]\n");
}

TEST(AnimGraphWrite, WritesThePlaceAStateWasGiven) {
    AnimGraph graph = readAnimGraph("[state name=\"idle\"]", "a.animgraph");
    graph.states.at(0).place = glm::vec2{-3.0F, 120.0F};

    const AnimGraph again = readAnimGraph(writeAnimGraph(graph), "a.animgraph");

    EXPECT_EQ(again.states.at(0).place, std::optional{glm::vec2(-3.0F, 120.0F)});
}
