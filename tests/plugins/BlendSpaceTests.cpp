/*
** EPITECH PROJECT, 2026
** aylo
** File description:
** BlendSpaceTests
*/

#include <gtest/gtest.h>

#include <array>
#include <cmath>
#include <cstddef>
#include <glm/ext/vector_float2.hpp>
#include <numbers>
#include <numeric>
#include <vector>

#include "plugins/animation/BlendSpace.hpp"

namespace {
using aylo::plugins::animation::blendWeights1D;
using aylo::plugins::animation::blendWeights2D;
using aylo::plugins::animation::triangulate;

/// @brief Expects @p actual and @p expected to hold the same weights.
void expectWeights(const std::vector<float>& actual, const std::vector<float>& expected) {
    ASSERT_EQ(actual.size(), expected.size());
    for (std::size_t index = 0; index < actual.size(); ++index) {
        EXPECT_NEAR(actual[index], expected[index], 1e-5F) << "weight " << index;
    }
}

/// @return The sum of @p weights.
float sumOf(const std::vector<float>& weights) { return std::accumulate(weights.begin(), weights.end(), 0.0F); }

/// @return Eight directions on the unit circle and the centre, as a strafing blend space places them.
std::vector<glm::vec2> eightDirections() {
    std::vector<glm::vec2> points{{0.0F, 0.0F}};
    for (int step = 0; step < 8; ++step) {
        const float angle = static_cast<float>(step) * std::numbers::pi_v<float> / 4.0F;
        points.emplace_back(std::cos(angle), std::sin(angle));
    }
    return points;
}
}  // namespace

TEST(BlendSpace, OneAxisSharesBetweenTheTwoNeighbours) {
    const std::vector<float> positions{5.0F, 0.0F, 1.5F};  // run, idle, walk: any order

    expectWeights(blendWeights1D(positions, 0.0F), {0.0F, 1.0F, 0.0F});
    expectWeights(blendWeights1D(positions, -2.0F), {0.0F, 1.0F, 0.0F});
    expectWeights(blendWeights1D(positions, 0.75F), {0.0F, 0.5F, 0.5F});
    expectWeights(blendWeights1D(positions, 1.5F), {0.0F, 0.0F, 1.0F});
    expectWeights(blendWeights1D(positions, 4.0F), {(4.0F - 1.5F) / 3.5F, 0.0F, 1.0F - ((4.0F - 1.5F) / 3.5F)});
    expectWeights(blendWeights1D(positions, 9.0F), {1.0F, 0.0F, 0.0F});
    EXPECT_TRUE(blendWeights1D({}, 1.0F).empty());
}

TEST(BlendSpace, TriangulatesASquareAndEightDirections) {
    const std::vector<glm::vec2> square{{0.0F, 0.0F}, {1.0F, 0.0F}, {1.0F, 1.0F}, {0.0F, 1.0F}};
    EXPECT_EQ(triangulate(square).triangles.size(), 2U);
    EXPECT_EQ(triangulate(square).edges.size(), 5U);

    // The centre and eight points on a circle: eight triangles around the centre, none overlapping.
    EXPECT_EQ(triangulate(eightDirections()).triangles.size(), 8U);
}

TEST(BlendSpace, PointsOnALineHaveNoTriangleButTheirEdges) {
    const std::vector<glm::vec2> line{{0.0F, 0.0F}, {2.0F, 0.0F}, {1.0F, 0.0F}};
    const auto triangulation = triangulate(line);
    EXPECT_TRUE(triangulation.triangles.empty());
    EXPECT_EQ(triangulation.edges.size(), 2U);  // 0-2 passes through 1

    expectWeights(blendWeights2D(line, triangulation, {1.5F, 3.0F}), {0.0F, 0.5F, 0.5F});
    expectWeights(blendWeights2D(std::vector<glm::vec2>{{4.0F, 4.0F}}, triangulate({}), {0.0F, 0.0F}), {1.0F});
}

TEST(BlendSpace, TwoAxesAreBarycentricInsideAndAlongTheNearestEdgeOutside) {
    const std::vector<glm::vec2> points = eightDirections();
    const auto triangulation = triangulate(points);

    // On a clip's point, that clip alone.
    std::vector<float> weights = blendWeights2D(points, triangulation, {1.0F, 0.0F});
    EXPECT_NEAR(weights[1], 1.0F, 1e-5F);
    weights = blendWeights2D(points, triangulation, {0.0F, 0.0F});
    EXPECT_NEAR(weights[0], 1.0F, 1e-5F);

    // Halfway from the centre to the right: half idle, half right.
    weights = blendWeights2D(points, triangulation, {0.5F, 0.0F});
    EXPECT_NEAR(weights[0], 0.5F, 1e-5F);
    EXPECT_NEAR(weights[1], 0.5F, 1e-5F);
    EXPECT_NEAR(sumOf(weights), 1.0F, 1e-5F);

    // Inside a triangle, three clips.
    weights = blendWeights2D(points, triangulation, {0.4F, 0.2F});
    EXPECT_NEAR(sumOf(weights), 1.0F, 1e-5F);
    EXPECT_GT(weights[0], 0.0F);
    EXPECT_GT(weights[1], 0.0F);
    EXPECT_GT(weights[2], 0.0F);

    // Far to the right: the right clip alone, the nearest point of what the clips cover.
    weights = blendWeights2D(points, triangulation, {3.0F, 0.0F});
    EXPECT_NEAR(weights[1], 1.0F, 1e-5F);
    EXPECT_NEAR(sumOf(weights), 1.0F, 1e-5F);
}
