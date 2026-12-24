/*
** EPITECH PROJECT, 2026
** aylo
** File description:
** BlendSpace
*/

#include "plugins/animation/BlendSpace.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <glm/common.hpp>
#include <glm/ext/vector_float2.hpp>
#include <glm/ext/vector_float3.hpp>
#include <glm/geometric.hpp>
#include <limits>
#include <vector>

namespace aylo::plugins::animation {
namespace {
/// @brief How close to 0 a length or an area counts as 0, in the units of the blend's axes.
constexpr float kEpsilon = 1e-6F;

using Edge = std::array<std::size_t, 2>;

/// @return The cross product of @p a and @p b: twice the signed area of the triangle (0, @p a, @p b).
float cross(glm::vec2 a, glm::vec2 b) { return (a.x * b.y) - (a.y * b.x); }

/// @return Whether the segments @p a - @p b and @p c - @p d cross at a point inside both (not at an end).
bool crosses(glm::vec2 a, glm::vec2 b, glm::vec2 c, glm::vec2 d) {
    const float d1 = cross(b - a, c - a);
    const float d2 = cross(b - a, d - a);
    const float d3 = cross(d - c, a - c);
    const float d4 = cross(d - c, b - c);
    return ((d1 > kEpsilon && d2 < -kEpsilon) || (d1 < -kEpsilon && d2 > kEpsilon)) &&
           ((d3 > kEpsilon && d4 < -kEpsilon) || (d3 < -kEpsilon && d4 > kEpsilon));
}

/// @return Where @p at projects on the segment @p a - @p b: 0 at @p a, 1 at @p b, clamped.
float along(glm::vec2 a, glm::vec2 b, glm::vec2 at) {
    const glm::vec2 side = b - a;
    const float length = glm::dot(side, side);
    return length <= kEpsilon ? 0.0F : std::clamp(glm::dot(at - a, side) / length, 0.0F, 1.0F);
}

/// @return Whether @p point lies on the segment @p a - @p b, not at its ends.
bool inside(glm::vec2 a, glm::vec2 b, glm::vec2 point) {
    const float t = along(a, b, point);
    return t > kEpsilon && t < 1.0F - kEpsilon && glm::distance(a + ((b - a) * t), point) <= kEpsilon;
}

/// @return The edges of the greedy triangulation of @p points: every pair, the shortest first, kept unless it
/// crosses one kept or passes through a point.
std::vector<Edge> greedyEdges(const std::vector<glm::vec2>& points) {
    std::vector<Edge> candidates;
    for (std::size_t a = 0; a < points.size(); ++a) {
        for (std::size_t b = a + 1; b < points.size(); ++b) {
            candidates.push_back({a, b});
        }
    }
    std::ranges::stable_sort(candidates, {}, [&points](const Edge& edge) {
        return glm::distance(points.at(edge.at(0)), points.at(edge.at(1)));
    });
    std::vector<Edge> kept;
    for (const Edge& edge : candidates) {
        const glm::vec2 a = points.at(edge.at(0));
        const glm::vec2 b = points.at(edge.at(1));
        const bool throughPoint = std::ranges::any_of(points, [&](glm::vec2 point) { return inside(a, b, point); });
        const bool crossing = std::ranges::any_of(
            kept, [&](const Edge& other) { return crosses(a, b, points.at(other.at(0)), points.at(other.at(1))); });
        if (!throughPoint && !crossing) {
            kept.push_back(edge);
        }
    }
    return kept;
}

/// @return The barycentric coordinates of @p at in the triangle @p a, @p b, @p c (not flat).
glm::vec3 barycentric(glm::vec2 a, glm::vec2 b, glm::vec2 c, glm::vec2 at) {
    const float area = cross(b - a, c - a);
    const float u = cross(b - at, c - at) / area;
    const float v = cross(c - at, a - at) / area;
    return {u, v, 1.0F - u - v};
}

/// @return Whether no point of @p points but its corners lies in the triangle @p triangle: a face of the
/// triangulation.
bool holdsNoOtherPoint(const std::vector<glm::vec2>& points, const std::array<std::size_t, 3>& triangle) {
    const auto [a, b, c] = triangle;
    for (std::size_t other = 0; other < points.size(); ++other) {
        if (other == a || other == b || other == c) {
            continue;
        }
        const glm::vec3 weights = barycentric(points.at(a), points.at(b), points.at(c), points.at(other));
        if (weights.x >= -kEpsilon && weights.y >= -kEpsilon && weights.z >= -kEpsilon) {
            return false;
        }
    }
    return true;
}
}  // namespace

std::vector<float> blendWeights1D(const std::vector<float>& positions, float x) {
    std::vector<float> weights(positions.size(), 0.0F);
    if (positions.empty()) {
        return weights;
    }
    std::vector<std::size_t> order(positions.size());
    for (std::size_t index = 0; index < order.size(); ++index) {
        order.at(index) = index;
    }
    std::ranges::stable_sort(order, {}, [&positions](std::size_t index) { return positions.at(index); });
    if (x <= positions.at(order.front())) {
        weights.at(order.front()) = 1.0F;
        return weights;
    }
    if (x >= positions.at(order.back())) {
        weights.at(order.back()) = 1.0F;
        return weights;
    }
    for (std::size_t rank = 1; rank < order.size(); ++rank) {
        const float low = positions.at(order.at(rank - 1));
        const float high = positions.at(order.at(rank));
        if (x <= high) {
            const float t = high - low <= kEpsilon ? 1.0F : (x - low) / (high - low);
            weights.at(order.at(rank - 1)) = 1.0F - t;
            weights.at(order.at(rank)) = t;
            break;
        }
    }
    return weights;
}

Triangulation triangulate(const std::vector<glm::vec2>& points) {
    Triangulation result{.triangles = {}, .edges = greedyEdges(points)};
    const auto linked = [&result](std::size_t a, std::size_t b) {
        return std::ranges::any_of(result.edges, [&](const Edge& edge) {
            return (edge.at(0) == a && edge.at(1) == b) || (edge.at(0) == b && edge.at(1) == a);
        });
    };
    for (std::size_t a = 0; a < points.size(); ++a) {
        for (std::size_t b = a + 1; b < points.size(); ++b) {
            for (std::size_t c = b + 1; c < points.size(); ++c) {
                if (!linked(a, b) || !linked(b, c) || !linked(a, c) ||
                    std::abs(cross(points.at(b) - points.at(a), points.at(c) - points.at(a))) <= kEpsilon) {
                    continue;
                }
                if (holdsNoOtherPoint(points, {a, b, c})) {
                    result.triangles.push_back({a, b, c});
                }
            }
        }
    }
    return result;
}

std::vector<float> blendWeights2D(const std::vector<glm::vec2>& points, const Triangulation& triangulation,
                                  glm::vec2 at) {
    std::vector<float> weights(points.size(), 0.0F);
    if (points.empty()) {
        return weights;
    }
    for (const auto& [a, b, c] : triangulation.triangles) {
        const glm::vec3 inTriangle = barycentric(points.at(a), points.at(b), points.at(c), at);
        if (inTriangle.x >= -kEpsilon && inTriangle.y >= -kEpsilon && inTriangle.z >= -kEpsilon) {
            const glm::vec3 clamped = glm::max(inTriangle, glm::vec3{0.0F});
            const float sum = clamped.x + clamped.y + clamped.z;
            weights.at(a) = clamped.x / sum;
            weights.at(b) = clamped.y / sum;
            weights.at(c) = clamped.z / sum;
            return weights;
        }
    }
    // Outside: along the nearest edge, the closest point of the shape the clips cover.
    float nearest = std::numeric_limits<float>::max();
    std::size_t closest = 0;
    for (std::size_t point = 0; point < points.size(); ++point) {
        const float distance = glm::distance(points.at(point), at);
        if (distance < nearest) {
            nearest = distance;
            closest = point;
        }
    }
    weights.at(closest) = 1.0F;
    for (const Edge& edge : triangulation.edges) {
        const glm::vec2 a = points.at(edge.at(0));
        const glm::vec2 b = points.at(edge.at(1));
        const float t = along(a, b, at);
        const float distance = glm::distance(a + ((b - a) * t), at);
        if (distance < nearest - kEpsilon) {
            nearest = distance;
            std::ranges::fill(weights, 0.0F);
            weights.at(edge.at(0)) = 1.0F - t;
            weights.at(edge.at(1)) = t;
        }
    }
    return weights;
}

}  // namespace aylo::plugins::animation
