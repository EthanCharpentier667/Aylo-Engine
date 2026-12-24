/*
** EPITECH PROJECT, 2026
** aylo
** File description:
** BlendSpace
*/

#pragma once

#include <array>
#include <cstddef>
#include <glm/ext/vector_float2.hpp>
#include <vector>

#include "plugins/animation/Export.hpp"

/// @file
/// @brief The weights of the clips of a blend state: by one parameter (a 1D blend tree) or two (a 2D blend space,
/// triangulated). Plain math, no ECS.

namespace aylo::plugins::animation {

/// @brief The weights of clips placed at @p positions on one axis, at @p x: the two neighbours of @p x share it
/// linearly; past the ends, the end clip alone.
/// @return One weight per position, summing to 1; empty when @p positions is.
[[nodiscard]] AYLO_PLUGIN_ANIMATION_API std::vector<float> blendWeights1D(const std::vector<float>& positions, float x);

/// @brief The triangulation of the points of a 2D blend, computed once when the graph is read.
struct Triangulation {
    std::vector<std::array<std::size_t, 3>> triangles;  ///< Indices into the points; none if they are on a line.
    std::vector<std::array<std::size_t, 2>> edges;      ///< Every edge, of the triangles or between points on a line.
};

/// @brief Triangulates @p points greedily: the shortest edges first, none crossing another or passing through a
/// point.
[[nodiscard]] AYLO_PLUGIN_ANIMATION_API Triangulation triangulate(const std::vector<glm::vec2>& points);

/// @brief The weights of clips placed at @p points on two axes, at @p at: barycentric in the triangle of
/// @p triangulation that holds @p at; outside them all (or with none), linear along the nearest edge, or the
/// nearest point.
/// @return One weight per point, summing to 1; empty when @p points is.
[[nodiscard]] AYLO_PLUGIN_ANIMATION_API std::vector<float> blendWeights2D(const std::vector<glm::vec2>& points,
                                                                          const Triangulation& triangulation,
                                                                          glm::vec2 at);

}  // namespace aylo::plugins::animation
