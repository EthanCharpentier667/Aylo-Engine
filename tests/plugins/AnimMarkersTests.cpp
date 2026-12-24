/*
** EPITECH PROJECT, 2026
** aylo
** File description:
** AnimMarkersTests
*/

#include <gtest/gtest.h>

#include <string>
#include <utility>
#include <vector>

#include "plugins/animation/AnimGraph.hpp"
#include "plugins/animation/Markers.hpp"

namespace {
using aylo::plugins::animation::crossMarkers;
using aylo::plugins::animation::GraphClip;
using aylo::plugins::animation::GraphMarker;
using aylo::plugins::animation::MarkerCrossing;
using aylo::plugins::animation::MarkerPhase;

/// @return A clip with a step at 0.25, a step at 0.75 and a hit from 0.4 to 0.6.
GraphClip walk() {
    GraphClip clip{.clip = "Walk"};
    clip.markers.push_back(GraphMarker{.name = "step", .from = 0.25F});
    clip.markers.push_back(GraphMarker{.name = "hit", .from = 0.4F, .to = 0.6F});
    clip.markers.push_back(GraphMarker{.name = "step2", .from = 0.75F});
    return clip;
}

/// @return Each crossing as "name:phase".
std::vector<std::string> named(const std::vector<MarkerCrossing>& crossings) {
    std::vector<std::string> names;
    for (const MarkerCrossing& crossing : crossings) {
        const char* phase = crossing.phase == MarkerPhase::kBegin ? "begin"
                            : crossing.phase == MarkerPhase::kEnd ? "end"
                                                                  : "instant";
        names.push_back(crossing.marker->name + ":" + phase);
    }
    return names;
}

std::vector<std::string> cross(float from, float moved, bool loop, bool fromStart = false) {
    const GraphClip clip = walk();
    std::vector<MarkerCrossing> crossings;
    crossMarkers(clip, from, moved, loop, fromStart, crossings);
    return named(crossings);
}
}  // namespace

TEST(AnimMarkers, PassesTheMarkersAFrameMovesOverInOrder) {
    EXPECT_EQ(cross(0.1F, 0.1F, true), (std::vector<std::string>{}));
    EXPECT_EQ(cross(0.2F, 0.3F, true), (std::vector<std::string>{"step:instant", "hit:begin"}));
    EXPECT_EQ(cross(0.5F, 0.3F, true), (std::vector<std::string>{"hit:end", "step2:instant"}));
    // A marker where the frame starts was passed by the frame before; where it ends, by this one.
    EXPECT_EQ(cross(0.25F, 0.5F, true), (std::vector<std::string>{"hit:begin", "hit:end", "step2:instant"}));
    EXPECT_EQ(cross(0.0F, 0.25F, true), (std::vector<std::string>{"step:instant"}));
}

TEST(AnimMarkers, AFastFrameAroundTheLoopPassesEachMarkerEachTime) {
    EXPECT_EQ(cross(0.7F, 0.6F, true), (std::vector<std::string>{"step2:instant", "step:instant"}));
    EXPECT_EQ(cross(0.5F, 1.0F, true),
              (std::vector<std::string>{"hit:end", "step2:instant", "step:instant", "hit:begin"}));
    // Without a loop, the clip stops at its end.
    EXPECT_EQ(cross(0.7F, 0.6F, false), (std::vector<std::string>{"step2:instant"}));
}

TEST(AnimMarkers, AClipJustStartedPassesAMarkerAtItsStartAndBackwardEntersAtTheEnd) {
    GraphClip clip{.clip = "Jump"};
    clip.markers.push_back(GraphMarker{.name = "takeoff", .from = 0.0F});
    std::vector<MarkerCrossing> crossings;
    crossMarkers(clip, 0.0F, 0.1F, false, true, crossings);
    EXPECT_EQ(named(crossings), (std::vector<std::string>{"takeoff:instant"}));
    crossings.clear();
    crossMarkers(clip, 0.0F, 0.1F, false, false, crossings);
    EXPECT_TRUE(crossings.empty());
    // A clip frozen at its start has not started: it passes the marker once, when it moves.
    crossMarkers(clip, 0.0F, 0.0F, false, true, crossings);
    EXPECT_TRUE(crossings.empty());

    EXPECT_EQ(cross(0.7F, -0.5F, false), (std::vector<std::string>{"hit:begin", "hit:end", "step:instant"}));
}
