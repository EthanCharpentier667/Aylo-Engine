/*
** EPITECH PROJECT, 2026
** aylo
** File description:
** Markers
*/

#include "plugins/animation/Markers.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <vector>

#include "plugins/animation/AnimGraph.hpp"

namespace aylo::plugins::animation {
namespace {
/// @brief A point of a clip where something is passed.
struct Point {
    float at = 0.0F;
    MarkerCrossing crossing;
    std::size_t order = 0;  ///< In the file, for points at the same place.
};

/// @return Every point of @p clip, played forward (true) or backward.
std::vector<Point> pointsOf(const GraphClip& clip, bool forward) {
    std::vector<Point> points;
    for (const GraphMarker& marker : clip.markers) {
        const std::size_t order = points.size();
        if (!marker.to) {
            points.push_back(
                {.at = marker.from, .crossing = {.marker = &marker, .phase = MarkerPhase::kInstant}, .order = order});
            continue;
        }
        const MarkerPhase atFrom = forward ? MarkerPhase::kBegin : MarkerPhase::kEnd;
        const MarkerPhase atTo = forward ? MarkerPhase::kEnd : MarkerPhase::kBegin;
        points.push_back({.at = marker.from, .crossing = {.marker = &marker, .phase = atFrom}, .order = order});
        points.push_back({.at = *marker.to, .crossing = {.marker = &marker, .phase = atTo}, .order = order + 1});
    }
    return points;
}

/// @brief Appends the points of @p points between @p low and @p high (each end included or not) to @p out, in the
/// order a time going @p forward passes them.
void collect(const std::vector<Point>& points, float low, bool withLow, float high, bool withHigh, bool forward,
             std::vector<MarkerCrossing>& out) {
    std::vector<const Point*> passed;
    for (const Point& point : points) {
        const bool aboveLow = withLow ? point.at >= low : point.at > low;
        const bool belowHigh = withHigh ? point.at <= high : point.at < high;
        if (aboveLow && belowHigh) {
            passed.push_back(&point);
        }
    }
    std::ranges::stable_sort(passed, [forward](const Point* left, const Point* right) {
        return forward ? left->at < right->at : left->at > right->at;
    });
    for (const Point* point : passed) {
        out.push_back(point->crossing);
    }
}
}  // namespace

void crossMarkers(const GraphClip& clip, float from, float moved, bool loop, bool fromStart,
                  std::vector<MarkerCrossing>& out) {
    if (clip.markers.empty() || (moved == 0.0F && !fromStart)) {
        return;
    }
    const bool forward = moved >= 0.0F;
    const std::vector<Point> points = pointsOf(clip, forward);
    float position = std::clamp(from, 0.0F, 1.0F);
    float left = std::abs(moved);
    bool withStart = fromStart;
    for (int lap = 0; lap <= kMaxLoops; ++lap) {
        const float room = forward ? 1.0F - position : position;
        const bool wraps = loop && left > room;
        const float step = std::min(left, room);
        const float reached = forward ? position + step : position - step;
        // Around a loop, the end and the start are one point: passed once, as the start of the next lap.
        if (forward) {
            collect(points, position, withStart, reached, !wraps, true, out);
        } else {
            collect(points, reached, !wraps, position, withStart, false, out);
        }
        left -= step;
        if (!wraps) {
            return;
        }
        position = forward ? 0.0F : 1.0F;
        withStart = true;
    }
}

}  // namespace aylo::plugins::animation
