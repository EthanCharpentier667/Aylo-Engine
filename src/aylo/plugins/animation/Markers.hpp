/*
** EPITECH PROJECT, 2026
** aylo
** File description:
** Markers
*/

#pragma once

#include <cstdint>
#include <vector>

#include "plugins/animation/AnimGraph.hpp"
#include "plugins/animation/Export.hpp"

/// @file
/// @brief Which markers of a clip a frame passes: plain math on parts of the clip, no ECS.

namespace aylo::plugins::animation {

/// @brief What passing a marker means.
enum class MarkerPhase : std::uint8_t {
    kInstant,  ///< An instant was passed.
    kBegin,    ///< An interval was entered.
    kEnd,      ///< An interval was left.
};

/// @brief A marker passed.
struct MarkerCrossing {
    const GraphMarker* marker{nullptr};  ///< The marker, in the graph.
    MarkerPhase phase{MarkerPhase::kInstant};
};

/// @brief Appends to @p out the markers of @p clip passed by a time moving from @p from by @p moved, both in parts of
/// the clip (1 is its length; @p moved below 0 plays backward), in the order they are passed.
/// @details A looping clip wraps around, as many times as the move does (a fast frame passes each marker each time, up
/// to kMaxLoops); one that does not loop stops at its ends. A marker at @p from is passed only with @p fromStart (the
/// clip has just started), so a marker is never sent twice. Backward, an interval is entered at its end.
AYLO_PLUGIN_ANIMATION_API void crossMarkers(const GraphClip& clip, float from, float moved, bool loop, bool fromStart,
                                            std::vector<MarkerCrossing>& out);

/// @brief The most times a frame goes around a looping clip for its markers.
inline constexpr int kMaxLoops = 4;

}  // namespace aylo::plugins::animation
