/*
** EPITECH PROJECT, 2027
** aylo
** File description:
** EditorBlendTreeTests
*/

#include <gtest/gtest.h>

#include <array>
#include <cstddef>
#include <optional>
#include <string>
#include <string_view>

#include "editor/anim/AnimGraphEdit.hpp"
#include "editor/anim/BlendTree.hpp"
#include "editor/graph/NodeGraph.hpp"
#include "plugins/animation/AnimGraph.hpp"

namespace {
namespace anim = aylo::editor::anim;
using aylo::editor::graph::GraphLink;
using aylo::plugins::animation::AnimGraph;

constexpr std::string_view kMove = R"([parameter name="speed" type=float]
[parameter name="side" type=float]
[state name="move" x="speed"]
motion = { clip="Idle", x=0 }
motion = { clip="Walk", x=1.5 }
motion = { clip="Run", x=5, animations="run.fbx" }
)";

/// @return The graph, as the game reads it.
AnimGraph move() { return aylo::plugins::animation::readAnimGraph(kMove, "move.animgraph"); }
}  // namespace

TEST(BlendTree, ShowsTheMotionsBetweenTheStartAndTheEnd) {
    const anim::BlendNodes shown = anim::blendNodesOf(move(), 0);
    ASSERT_EQ(shown.nodes.size(), 5U);
    EXPECT_EQ(shown.nodes.front().id, anim::kBlendStart);
    EXPECT_EQ(shown.nodes.front().label, "Start: speed");
    EXPECT_EQ(shown.nodes.at(2).label, "Walk  1.5");
    EXPECT_EQ(shown.nodes.back().id, anim::kBlendEnd);
    EXPECT_LT(shown.nodes.front().position.x, shown.nodes.at(1).position.x);
    EXPECT_LT(shown.nodes.at(1).position.x, shown.nodes.back().position.x);
    ASSERT_EQ(shown.links.size(), 6U);
    EXPECT_EQ(shown.links.at(2), (GraphLink{.from = anim::kBlendStart, .to = 1}));
    EXPECT_EQ(shown.links.at(3), (GraphLink{.from = 1, .to = anim::kBlendEnd}));

    EXPECT_EQ(anim::motionOfNode(move().states.front(), 2), std::optional<std::size_t>{2});
    EXPECT_FALSE(anim::motionOfNode(move().states.front(), 3));
    EXPECT_FALSE(anim::motionOfNode(move().states.front(), anim::kBlendEnd));
}

TEST(BlendTree, MotionsAreAddedPastTheOthersAndTheLastOneStays) {
    AnimGraph graph = move();
    EXPECT_EQ(anim::addMotion(graph, 0), 3U);
    EXPECT_EQ(graph.states.front().motions.back().clip, "Idle");
    EXPECT_FLOAT_EQ(graph.states.front().motions.back().x, 6.0F);

    const std::array<std::string, 2> clips{"Run", "Sprint"};
    EXPECT_EQ(anim::addClipMotions(graph, 0, "run.fbx", clips), 1U) << "Run is there already";
    EXPECT_EQ(graph.states.front().motions.back().clip, "Sprint");
    EXPECT_FLOAT_EQ(graph.states.front().motions.back().x, 7.0F);
    EXPECT_TRUE(anim::checked(graph).graph) << anim::checked(graph).error;

    for (int left = 4; left > 0; --left) {
        EXPECT_TRUE(anim::removeMotion(graph, 0, 0));
    }
    EXPECT_FALSE(anim::removeMotion(graph, 0, 0));
    EXPECT_EQ(graph.states.front().motions.front().clip, "Sprint");
}

TEST(BlendTree, ASecondAxisPutsTheMotionsApart) {
    AnimGraph graph = move();
    anim::setSecondAxis(graph, 0, 1);
    const anim::GraphCheck check = anim::checked(graph);
    ASSERT_TRUE(check.graph) << check.error;
    const anim::BlendNodes shown = anim::blendNodesOf(*check.graph, 0);
    EXPECT_EQ(shown.nodes.front().label, "Start: speed, side");
    EXPECT_EQ(shown.nodes.at(2).label, "Walk  (1.5, 1)");

    anim::setSecondAxis(graph, 0, std::nullopt);
    EXPECT_FLOAT_EQ(graph.states.front().motions.at(1).y, 0.0F);
}
