/*
** EPITECH PROJECT, 2026
** aylo
** File description:
** EditorNodeGraphTests
*/

#include <gtest/gtest.h>

#include <array>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <glm/ext/vector_float2.hpp>
#include <glm/geometric.hpp>
#include <optional>
#include <vector>

#include "editor/graph/NodeGraph.hpp"

namespace {
using aylo::editor::graph::Arrow;
using aylo::editor::graph::GraphInput;
using aylo::editor::graph::GraphLink;
using aylo::editor::graph::GraphNode;
using aylo::editor::graph::NodeGraph;

constexpr float kTolerance = 1e-4F;

/// @return Two nodes 100 x 40, "idle" at (0, 0) and "walk" at (300, 0), and a third "run" at (300, 200).
std::vector<GraphNode> threeNodes() {
    return {GraphNode{.id = 1, .position = {0.0F, 0.0F}, .size = {100.0F, 40.0F}, .label = "idle"},
            GraphNode{.id = 2, .position = {300.0F, 0.0F}, .size = {100.0F, 40.0F}, .label = "walk"},
            GraphNode{.id = 3, .position = {300.0F, 200.0F}, .size = {100.0F, 40.0F}, .label = "run"}};
}

/// @return A left click at @p mouse (screen pixels; the view is the identity).
GraphInput clickAt(glm::vec2 mouse, bool additive = false) {
    return GraphInput{.mouse = mouse, .hovered = true, .leftClicked = true, .leftDown = true, .additive = additive};
}
}  // namespace

TEST(NodeGraphView, ScreenAndGraphGoBackAndForthAndZoomKeepsThePointUnderTheMouse) {
    aylo::editor::graph::GraphView view{.corner = {10.0F, 20.0F}, .offset = {-50.0F, 5.0F}, .zoom = 2.0F};
    const glm::vec2 point{30.0F, 40.0F};
    EXPECT_NEAR(glm::distance(view.toGraph(view.toScreen(point)), point), 0.0F, kTolerance);
    EXPECT_NEAR(glm::distance(view.toScreen(point), glm::vec2{10.0F + 160.0F, 20.0F + 70.0F}), 0.0F, kTolerance);

    const glm::vec2 mouse{200.0F, 100.0F};
    const glm::vec2 under = view.toGraph(mouse);
    view.zoomAt(mouse, 1.5F);
    EXPECT_FLOAT_EQ(view.zoom, 3.0F);
    EXPECT_NEAR(glm::distance(view.toGraph(mouse), under), 0.0F, kTolerance);
    view.zoomAt(mouse, 10.0F);
    EXPECT_FLOAT_EQ(view.zoom, 3.0F);  // the closest it goes
}

TEST(NodeGraphGeometry, AnArrowRunsFromBorderToBorderAndOppositeOnesSitApart) {
    const std::vector<GraphNode> nodes = threeNodes();
    const std::optional<Arrow> arrow = aylo::editor::graph::arrowBetween(nodes.at(0), nodes.at(1));
    ASSERT_TRUE(arrow);
    EXPECT_NEAR(glm::distance(arrow->start, glm::vec2{100.0F, 20.0F}), 0.0F, kTolerance);
    EXPECT_NEAR(glm::distance(arrow->end, glm::vec2{300.0F, 20.0F}), 0.0F, kTolerance);
    EXPECT_FALSE(aylo::editor::graph::arrowBetween(nodes.at(0), nodes.at(0)));

    const std::array<glm::vec2, 3> head = aylo::editor::graph::arrowHead(*arrow, 10.0F);
    EXPECT_NEAR(glm::distance(head.at(0), arrow->end), 0.0F, kTolerance);
    EXPECT_NEAR(head.at(1).x, 290.0F, kTolerance);
    EXPECT_NEAR(head.at(2).x, 290.0F, kTolerance);

    const std::vector<GraphLink> links{{.from = 1, .to = 2}, {.from = 2, .to = 1}, {.from = 1, .to = 9}};
    const auto arrows = aylo::editor::graph::arrowsOf(nodes, links);
    ASSERT_EQ(arrows.size(), 3U);
    ASSERT_TRUE(arrows.at(0) && arrows.at(1));
    EXPECT_GT(std::abs(arrows.at(0)->start.y - arrows.at(1)->start.y), 10.0F);
    EXPECT_FALSE(arrows.at(2));  // node 9 is missing
}

TEST(NodeGraphGeometry, HitTestsFindTheTopmostNodeTheBoxedOnesAndTheNearestArrow) {
    std::vector<GraphNode> nodes = threeNodes();
    nodes.push_back(GraphNode{.id = 4, .position = {50.0F, 10.0F}, .size = {100.0F, 40.0F}});
    EXPECT_EQ(aylo::editor::graph::nodeAt(nodes, {60.0F, 20.0F}), 3U);  // the last drawn, on top
    EXPECT_EQ(aylo::editor::graph::nodeAt(nodes, {10.0F, 5.0F}), 0U);
    EXPECT_FALSE(aylo::editor::graph::nodeAt(nodes, {200.0F, 100.0F}));
    EXPECT_EQ(aylo::editor::graph::nodesIn(nodes, {250.0F, -10.0F}, {450.0F, 300.0F}),
              (std::vector<std::uint32_t>{2, 3}));

    const std::vector<GraphLink> links{{.from = 1, .to = 2}, {.from = 2, .to = 3}};
    const auto arrows = aylo::editor::graph::arrowsOf(nodes, links);
    EXPECT_EQ(aylo::editor::graph::linkAt(arrows, {200.0F, 23.0F}, 6.0F), 0U);
    EXPECT_EQ(aylo::editor::graph::linkAt(arrows, {352.0F, 120.0F}, 6.0F), 1U);
    EXPECT_FALSE(aylo::editor::graph::linkAt(arrows, {200.0F, 120.0F}, 6.0F));
    EXPECT_NEAR(aylo::editor::graph::distanceTo(*arrows.at(0), {200.0F, 30.0F}), 10.0F, kTolerance);
}

TEST(NodeGraphInteraction, AClickSelectsAndShiftAddsAndABoxSelectsWhatItTouches) {
    std::vector<GraphNode> nodes = threeNodes();
    const std::vector<GraphLink> links;
    NodeGraph graph;
    EXPECT_TRUE(graph.update(nodes, links, clickAt({10.0F, 10.0F})).selectionChanged);
    EXPECT_EQ(graph.focusedNode(), 1U);
    static_cast<void>(graph.update(nodes, links, GraphInput{.mouse = {10.0F, 10.0F}, .hovered = true}));  // released
    static_cast<void>(graph.update(nodes, links, clickAt({310.0F, 10.0F}, true)));
    static_cast<void>(graph.update(nodes, links, GraphInput{.hovered = true}));
    EXPECT_EQ(graph.selection(), (std::vector<std::uint32_t>{2, 1}));

    // A click on nothing clears it and starts a box, which selects what it touches when let go.
    static_cast<void>(graph.update(nodes, links, clickAt({250.0F, 150.0F})));
    EXPECT_TRUE(graph.selection().empty());
    EXPECT_EQ(graph.gesture(), NodeGraph::Gesture::kBoxing);
    static_cast<void>(
        graph.update(nodes, links, GraphInput{.mouse = {500.0F, 300.0F}, .hovered = true, .leftDown = true}));
    const auto events = graph.update(nodes, links, GraphInput{.mouse = {500.0F, 300.0F}, .hovered = true});
    EXPECT_TRUE(events.selectionChanged);
    EXPECT_EQ(graph.selection(), (std::vector<std::uint32_t>{3}));
}

TEST(NodeGraphInteraction, DraggingMovesTheSelectedNodesAndEndsOneStep) {
    std::vector<GraphNode> nodes = threeNodes();
    const std::vector<GraphLink> links;
    NodeGraph graph;
    graph.view().zoom = 2.0F;  // a drag of 20 pixels is 10 graph units
    static_cast<void>(graph.update(nodes, links, clickAt({10.0F, 10.0F})));
    static_cast<void>(graph.update(nodes, links, GraphInput{.hovered = true}));  // let go: a click, no move
    static_cast<void>(graph.update(nodes, links, clickAt({610.0F, 10.0F}, true)));
    const auto moving = graph.update(
        nodes, links, GraphInput{.mouse = {630.0F, 10.0F}, .hovered = true, .leftDown = true, .drag = {20.0F, 0.0F}});
    EXPECT_EQ(moving.moved, (std::vector<std::uint32_t>{1, 2}));
    EXPECT_FLOAT_EQ(nodes.at(0).position.x, 10.0F);
    EXPECT_FLOAT_EQ(nodes.at(1).position.x, 310.0F);
    EXPECT_FLOAT_EQ(nodes.at(2).position.x, 300.0F);
    EXPECT_TRUE(graph.update(nodes, links, GraphInput{.hovered = true}).moveEnded);

    // A click that does not move ends no step.
    static_cast<void>(graph.update(nodes, links, clickAt({620.0F, 10.0F})));
    EXPECT_FALSE(graph.update(nodes, links, GraphInput{.hovered = true}).moveEnded);
}

TEST(NodeGraphInteraction, MenusConnectionsAndDeletionAreReported) {
    std::vector<GraphNode> nodes = threeNodes();
    const std::vector<GraphLink> links{{.from = 1, .to = 2}};
    NodeGraph graph;
    const auto onNode =
        graph.update(nodes, links, GraphInput{.mouse = {10.0F, 10.0F}, .hovered = true, .rightClicked = true});
    EXPECT_EQ(onNode.contextNode, 1U);
    EXPECT_EQ(graph.focusedNode(), 1U);
    const auto onLink =
        graph.update(nodes, links, GraphInput{.mouse = {200.0F, 21.0F}, .hovered = true, .rightClicked = true});
    EXPECT_EQ(onLink.contextLink, 0U);
    EXPECT_EQ(graph.focusedLink(), 0U);
    const auto onNothing =
        graph.update(nodes, links, GraphInput{.mouse = {200.0F, 300.0F}, .hovered = true, .rightClicked = true});
    ASSERT_TRUE(onNothing.contextCanvas);
    EXPECT_NEAR(glm::distance(*onNothing.contextCanvas, glm::vec2{200.0F, 300.0F}), 0.0F, kTolerance);

    graph.beginConnect(2);
    EXPECT_EQ(graph.connectingFrom(), 2U);
    const auto connected = graph.update(nodes, links, clickAt({310.0F, 210.0F}));
    EXPECT_EQ(connected.connected, (GraphLink{.from = 2, .to = 3}));
    EXPECT_FALSE(graph.connectingFrom());
    graph.beginConnect(2);
    EXPECT_FALSE(graph.update(nodes, links, clickAt({200.0F, 300.0F})).connected);  // on nothing: dropped

    static_cast<void>(graph.update(nodes, links, GraphInput{.hovered = true}));
    graph.select(3);
    const auto deleted = graph.update(nodes, links, GraphInput{.deletePressed = true});
    EXPECT_EQ(deleted.deletedNodes, (std::vector<std::uint32_t>{3}));
    graph.selectLink(0);
    EXPECT_EQ(graph.update(nodes, links, GraphInput{.deletePressed = true}).deletedLinks,
              (std::vector<std::size_t>{0}));
}

TEST(NodeGraphInteraction, ADoubleClickOpensANode) {
    NodeGraph graph;
    std::vector<GraphNode> nodes = threeNodes();
    GraphInput twice = clickAt({310.0F, 10.0F});
    EXPECT_FALSE(graph.update(nodes, {}, twice).opened);
    static_cast<void>(graph.update(nodes, {}, GraphInput{.hovered = true, .leftReleased = true}));
    twice.doubleClicked = true;
    EXPECT_EQ(graph.update(nodes, {}, twice).opened, std::optional<std::uint32_t>{2});
    EXPECT_EQ(graph.focusedNode(), std::optional<std::uint32_t>{2});
    EXPECT_EQ(graph.gesture(), NodeGraph::Gesture::kNone) << "it is not dragged";

    twice.mouse = {200.0F, 150.0F};  // on nothing
    EXPECT_FALSE(graph.update(nodes, {}, twice).opened);
}

TEST(NodeGraphInteraction, TheMiddleButtonPansAndTheWheelZooms) {
    std::vector<GraphNode> nodes = threeNodes();
    NodeGraph graph;
    static_cast<void>(graph.update(
        nodes, {}, GraphInput{.mouse = {50.0F, 50.0F}, .hovered = true, .middleDown = true, .drag = {30.0F, -10.0F}}));
    EXPECT_NEAR(glm::distance(graph.view().offset, glm::vec2{-30.0F, 10.0F}), 0.0F, kTolerance);
    static_cast<void>(graph.update(nodes, {}, GraphInput{.mouse = {50.0F, 50.0F}, .hovered = true, .wheel = 1.0F}));
    EXPECT_GT(graph.view().zoom, 1.0F);

    graph.frame(nodes, {800.0F, 600.0F});
    for (const GraphNode& node : nodes) {
        const glm::vec2 low = graph.view().toScreen(node.position);
        const glm::vec2 high = graph.view().toScreen(node.position + node.size);
        EXPECT_TRUE(low.x >= 0.0F && low.y >= 0.0F && high.x <= 800.0F && high.y <= 600.0F);
    }
}

TEST(NodeGraphInteraction, AGraphOfFiftyNodesStaysFluid) {
    std::vector<GraphNode> nodes;
    std::vector<GraphLink> links;
    for (std::uint32_t id = 0; id < 50; ++id) {
        nodes.push_back(GraphNode{
            .id = id, .position = {static_cast<float>(id % 10) * 200.0F, static_cast<float>(id / 10) * 100.0F}});
        links.push_back(GraphLink{.from = id, .to = (id + 1) % 50});
        links.push_back(GraphLink{.from = id, .to = (id + 7) % 50});
    }
    NodeGraph graph;
    const auto start = std::chrono::steady_clock::now();
    for (int frame = 0; frame < 600; ++frame) {
        const float x = static_cast<float>(frame % 100) * 20.0F;
        static_cast<void>(graph.update(
            nodes, links, GraphInput{.mouse = {x, 150.0F}, .hovered = true, .rightClicked = frame % 2 == 0}));
        static_cast<void>(aylo::editor::graph::arrowsOf(nodes, links));
    }
    const auto spent = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - start);
    // Ten seconds of frames at 60 a second, each with a hit test of every arrow: far below a frame each.
    EXPECT_LT(spent.count(), 600 * 4) << spent.count() << " ms";
}
