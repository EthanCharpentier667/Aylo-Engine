/*
** EPITECH PROJECT, 2026
** aylo
** File description:
** EditorAnimGraphEditTests
*/

#include <gtest/gtest.h>

#include <cstddef>
#include <cstdint>
#include <glm/ext/vector_float2.hpp>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "core/asset/AssetId.hpp"
#include "editor/anim/AnimGraphEdit.hpp"
#include "editor/scene/Timeline.hpp"
#include "plugins/animation/AnimGraph.hpp"

namespace {
namespace anim = aylo::editor::anim;
using aylo::plugins::animation::AnimGraph;
using aylo::plugins::animation::Comparison;
using aylo::plugins::animation::ParameterType;
using aylo::plugins::animation::readAnimGraph;

/// @brief A walk graph of two layers: idle and walk on the base, wave and rest above.
constexpr std::string_view kWalk = R"([parameter name="speed" type=float]
[parameter name="jump" type=trigger]
[state name="idle" clip="Idle"]
[state name="walk" clip="Walk"]
[transition from="idle" to="walk"]
when = { parameter="speed", above=0.1 }
[transition from="*" to="idle" exit=1]
when = { parameter="jump" }
[layer name="upper"]
[state name="rest"]
[state name="wave" clip="Wave"]
[transition from="rest" to="wave" exit=1]
)";

AnimGraph walk() { return readAnimGraph(kWalk, "walk.animgraph"); }

/// @return The graph @p graph as the game reads it; fails the test when it cannot.
AnimGraph read(const AnimGraph& graph) {
    anim::GraphCheck check = anim::checked(graph);
    EXPECT_TRUE(check.graph) << check.error;
    return check.graph ? std::move(*check.graph) : graph;
}
}  // namespace

TEST(AnimGraphEdit, AStateIsAddedWithAFreeNameWhereItWasAskedFor) {
    AnimGraph graph = walk();
    const std::size_t first = anim::addState(graph, 0, glm::vec2{10.0F, 20.0F});
    const std::size_t second = anim::addState(graph, 1, glm::vec2{0.0F});

    const AnimGraph again = read(graph);

    EXPECT_EQ(graph.states.at(first).name, "state");
    EXPECT_EQ(graph.states.at(second).name, "state 2");
    const std::optional<std::size_t> added = again.findState("state");
    ASSERT_TRUE(added);
    EXPECT_EQ(again.states.at(*added).layer, 0U);
    EXPECT_EQ(again.states.at(*added).place, std::optional{glm::vec2(10.0F, 20.0F)});
    EXPECT_EQ(again.states.at(*again.findState("state 2")).layer, 1U);
}

TEST(AnimGraphEdit, ARenamedStateKeepsItsNodeSelected) {
    const AnimGraph before = walk();
    AnimGraph renamed = before;
    renamed.states.at(1).name = "march";
    const AnimGraph after = read(renamed);
    const std::uint32_t idle = anim::nodeIdOf(before.states.at(0));
    const std::uint32_t walked = anim::nodeIdOf(before.states.at(1));

    EXPECT_EQ(anim::nodeAfter(before, after, walked), std::optional{anim::nodeIdOf(after.states.at(1))});
    EXPECT_EQ(anim::nodeAfter(after, before, anim::nodeIdOf(after.states.at(1))), std::optional{walked});  // undone
    EXPECT_EQ(anim::nodeAfter(before, after, idle), std::optional{idle});
    EXPECT_EQ(anim::nodeAfter(before, after, anim::kAnyStateNode), std::optional{anim::kAnyStateNode});

    AnimGraph fewer = before;
    ASSERT_TRUE(anim::removeState(fewer, 1));
    EXPECT_EQ(anim::nodeAfter(before, read(fewer), walked), std::nullopt);
}

TEST(AnimGraphEdit, AnyStateStaysWhereItIsWhileAStateIsDragged) {
    AnimGraph graph = walk();
    const glm::vec2 before = anim::anyStatePlaceOf(graph, 0);
    const std::vector<anim::NodePlace> dragged{
        {.node = anim::nodeIdOf(graph.states.at(0)), .place = glm::vec2{-900.0F, -400.0F}}};  // the leftmost, topmost

    anim::placeNodes(graph, 0, dragged);
    const AnimGraph again = read(graph);

    EXPECT_EQ(anim::placeOf(again, 0), glm::vec2(-900.0F, -400.0F));
    EXPECT_EQ(anim::anyStatePlaceOf(again, 0), before);
    EXPECT_FALSE(again.layers.at(1).anyPlace);
}

TEST(AnimGraphEdit, AnyStateIsMovedAndItsPlaceIsWrittenInItsLayer) {
    AnimGraph graph = walk();
    const std::vector<anim::NodePlace> dragged{{.node = anim::kAnyStateNode, .place = glm::vec2{30.0F, -50.0F}}};
    anim::placeNodes(graph, 0, dragged);
    anim::placeNodes(graph, 1, dragged);

    const AnimGraph again = read(graph);

    EXPECT_EQ(anim::anyStatePlaceOf(again, 0), glm::vec2(30.0F, -50.0F));
    EXPECT_EQ(anim::anyStatePlaceOf(again, 1), glm::vec2(30.0F, -50.0F));
    EXPECT_FALSE(again.states.at(0).place);
}

TEST(AnimGraphEdit, RemovingAStateTakesItsTransitionsAndKeepsTheOthersRight) {
    AnimGraph graph = walk();
    ASSERT_TRUE(anim::removeState(graph, 0));

    const AnimGraph again = read(graph);

    ASSERT_EQ(again.states.size(), 3U);
    ASSERT_EQ(again.transitions.size(), 1U);  // only rest -> wave is left
    EXPECT_EQ(again.states.at(again.transitions.at(0).to).name, "wave");
    EXPECT_FALSE(anim::removeState(graph, *graph.findState("walk")));  // the last of its layer
}

TEST(AnimGraphEdit, TheEntryStateIsTheFirstOfItsLayer) {
    AnimGraph graph = walk();
    anim::setEntryState(graph, *graph.findState("walk"));

    const AnimGraph again = read(graph);

    EXPECT_EQ(again.states.at(again.layers.at(0).states.front()).name, "walk");
    EXPECT_EQ(again.states.at(0).name, "walk");
}

TEST(AnimGraphEdit, AStateBecomesABlendAndBack) {
    AnimGraph graph = walk();
    const std::size_t walking = *graph.findState("walk");
    ASSERT_EQ(anim::makeBlend(graph, walking), "");
    AnimGraph again = read(graph);
    EXPECT_TRUE(again.states.at(walking).isBlend());
    EXPECT_EQ(again.states.at(walking).motions.at(0).clip, "Walk");

    anim::makeSingle(again, walking);
    EXPECT_EQ(read(again).states.at(walking).clip, "Walk");

    AnimGraph none = readAnimGraph("[state name=\"idle\"]", "a.animgraph");
    EXPECT_FALSE(anim::makeBlend(none, 0).empty());
}

TEST(AnimGraphEdit, ATransitionIsAddedPassingAtTheEndAndMovedInPriority) {
    AnimGraph graph = walk();
    const std::size_t added = anim::addTransition(graph, *graph.findState("walk"), *graph.findState("idle"));
    EXPECT_EQ(graph.transitions.at(added).exit, std::optional{1.0F});

    EXPECT_EQ(anim::moveTransition(graph, added, true), added - 1);
    EXPECT_EQ(anim::moveTransition(graph, 0, true), 0U);
    const AnimGraph again = read(graph);
    EXPECT_EQ(again.states.at(again.transitions.at(added - 1).to).name, "idle");
    EXPECT_EQ(again.transitions.at(added - 1).from, again.findState("walk"));

    anim::removeTransition(graph, added - 1);
    EXPECT_EQ(read(graph).transitions.size(), 3U);
}

TEST(AnimGraphEdit, ConditionsFollowTheTypeOfTheirParameter) {
    AnimGraph graph = walk();
    ASSERT_TRUE(anim::addCondition(graph, 2));
    EXPECT_EQ(graph.transitions.at(2).conditions.at(0).comparison, Comparison::kAbove);
    anim::setConditionParameter(graph.transitions.at(2).conditions.at(0), graph, 1);
    EXPECT_EQ(graph.transitions.at(2).conditions.at(0).comparison, Comparison::kSet);

    anim::setParameterType(graph, 0, ParameterType::kBool);
    EXPECT_EQ(graph.transitions.at(0).conditions.at(0).comparison, Comparison::kEquals);
    static_cast<void>(read(graph));

    anim::removeCondition(graph, 0, 0);  // left with none: it passes at the end of the clip
    EXPECT_EQ(graph.transitions.at(0).exit, std::optional{1.0F});
    static_cast<void>(read(graph));
}

TEST(AnimGraphEdit, RemovingAParameterTakesItsConditionsUnlessABlendFollowsIt) {
    AnimGraph graph = walk();
    EXPECT_EQ(anim::removeParameter(graph, 0), "");
    AnimGraph again = read(graph);
    ASSERT_EQ(again.parameters.size(), 1U);
    EXPECT_EQ(again.transitions.at(1).conditions.at(0).parameter, 0U);  // jump moved down
    EXPECT_EQ(again.transitions.at(0).exit, std::optional{1.0F});

    AnimGraph blended = walk();
    ASSERT_EQ(anim::makeBlend(blended, 1), "");
    EXPECT_NE(anim::removeParameter(blended, 0), "");
    EXPECT_EQ(anim::addParameter(blended, ParameterType::kInt), 2U);
    EXPECT_EQ(blended.parameters.at(2).name, "parameter");
}

TEST(AnimGraphEdit, ALayerIsAddedWithAStateAndRemovedWithItsStates) {
    AnimGraph graph = walk();
    const std::size_t layer = anim::addLayer(graph);
    AnimGraph again = read(graph);
    ASSERT_EQ(again.layers.size(), 3U);
    EXPECT_EQ(again.layers.at(layer).name, "layer");
    EXPECT_EQ(again.layers.at(layer).states.size(), 1U);

    anim::removeLayer(again, 1);
    const AnimGraph removed = read(again);
    ASSERT_EQ(removed.layers.size(), 2U);
    EXPECT_EQ(removed.layers.at(1).name, "layer");
    EXPECT_EQ(removed.states.size(), 3U);
    EXPECT_EQ(removed.transitions.size(), 2U);
}

TEST(AnimGraphEdit, AnEditTheGameCannotReadIsRefusedWithWhy) {
    AnimGraph graph = walk();
    graph.states.at(1).name = "idle";

    const anim::GraphCheck check = anim::checked(graph);

    EXPECT_FALSE(check.graph);
    EXPECT_NE(check.error.find("a state 'idle' is already declared"), std::string::npos) << check.error;
}

TEST(AnimGraphEdit, NodesAreFoundByTheirStatesAndLaidOutWhenTheyHaveNoPlace) {
    AnimGraph graph = walk();
    const std::uint32_t node = anim::nodeIdOf(graph.states.at(1));

    EXPECT_EQ(anim::stateOfNode(graph, node), std::optional<std::size_t>{1});
    EXPECT_FALSE(anim::stateOfNode(graph, anim::kAnyStateNode));
    EXPECT_EQ(anim::placeOf(graph, 0), glm::vec2(0.0F));
    EXPECT_EQ(anim::placeOf(graph, 1), glm::vec2(anim::kLayoutStep.x, 0.0F));
    EXPECT_EQ(anim::placeOf(graph, 3), glm::vec2(anim::kLayoutStep.x, 0.0F));  // the second of its layer
}

TEST(AnimGraphEdit, AnEditIsUndoneAndAFileReadAgainStartsTheHistoryOver) {
    aylo::editor::scene::KeyedHistory<aylo::core::asset::AssetId, AnimGraph> history;
    const aylo::core::asset::AssetId id = aylo::core::asset::AssetId::fromPath("walk.animgraph");
    const auto copy = [](const AnimGraph& graph) { return graph; };
    AnimGraph graph = walk();
    static_cast<void>(history.endStep(id, graph, 0, copy));
    history.markSaved(id);

    history.changed(id, "Add a state", 1);
    static_cast<void>(anim::addState(graph, 0, glm::vec2{0.0F}));
    graph = read(graph);
    static_cast<void>(history.endStep(id, graph, 1, copy));  // the edit replaced it: version 1
    EXPECT_FALSE(history.isAtSaved(id));
    const std::optional<AnimGraph> before = history.undo(id, graph, copy, 2);
    ASSERT_TRUE(before);
    EXPECT_EQ(before->states.size(), 4U);
    static_cast<void>(history.endStep(id, *before, 2, copy));
    EXPECT_TRUE(history.isAtSaved(id));

    EXPECT_TRUE(history.endStep(id, walk(), 3, copy));  // read again from its file, with no edit
    EXPECT_FALSE(history.nextUndo(id));
}

TEST(AnimGraphEdit, MarkersArePlacedMovedAndRemovedInTheirClipsSection) {
    AnimGraph graph = walk();
    const auto [section, step] = anim::addMarker(graph, "Walk", 0.25F);
    const auto [same, hit] = anim::addMarker(graph, "Walk", 0.9F, 1.5F);
    EXPECT_EQ(same, section);
    EXPECT_EQ(graph.clips.at(section).markers.at(hit).to, std::optional{1.0F});
    EXPECT_EQ(anim::clipSectionOf(graph, "Walk"), std::optional{section});
    EXPECT_FALSE(anim::clipSectionOf(graph, "Idle"));

    anim::moveMarker(graph.clips.at(section).markers.at(hit), -0.5F);
    EXPECT_FLOAT_EQ(graph.clips.at(section).markers.at(hit).from, 0.4F);
    EXPECT_FLOAT_EQ(*graph.clips.at(section).markers.at(hit).to, 0.5F);
    anim::moveMarker(graph.clips.at(section).markers.at(hit), 1.0F);  // kept within the clip, its length kept
    EXPECT_FLOAT_EQ(graph.clips.at(section).markers.at(hit).from, 0.9F);
    EXPECT_FLOAT_EQ(*graph.clips.at(section).markers.at(hit).to, 1.0F);
    const AnimGraph again = read(graph);
    ASSERT_EQ(again.clips.size(), 1U);
    EXPECT_EQ(again.clips.at(0).markers.size(), 2U);

    anim::removeMarker(graph, section, step);
    anim::removeMarker(graph, section, 0);
    EXPECT_TRUE(graph.clips.empty());
}

TEST(AnimGraphEdit, TheClipsOfAFileBecomeAStateEach) {
    AnimGraph graph = walk();
    const std::vector<std::string> clips{"Armature|Walk", "Jump", "walk"};

    EXPECT_EQ(anim::addClipStates(graph, 1, "characters/anims.glb", clips, glm::vec2{100.0F, 50.0F}), 3U);

    const AnimGraph again = read(graph);
    ASSERT_EQ(again.states.size(), 7U);
    const auto walked = again.findState("Walk");  // without the armature's name
    ASSERT_TRUE(walked);
    EXPECT_EQ(again.states.at(*walked).clip, "Armature|Walk");
    EXPECT_EQ(again.states.at(*walked).animationsPath, "characters/anims.glb");
    EXPECT_EQ(again.states.at(*walked).layer, 1U);
    EXPECT_EQ(again.states.at(*walked).place, std::optional{glm::vec2(100.0F, 50.0F)});
    EXPECT_NE(again.states.at(*again.findState("Jump")).place, again.states.at(*walked).place);
    EXPECT_TRUE(again.findState("walk 2"));                                      // "walk" is a state of the base layer
    EXPECT_EQ(again.states.at(again.layers.at(1).states.front()).name, "rest");  // the entry state stays
}

TEST(AnimGraphEdit, AFileDroppedAgainAddsItsNewClipsOnly) {
    AnimGraph graph = walk();
    std::vector<std::string> clips{"Walk", "Jump"};
    ASSERT_EQ(anim::addClipStates(graph, 0, "anims.glb", clips, {}), 2U);
    graph = read(graph);
    clips.emplace_back("Land");

    EXPECT_EQ(anim::addClipStates(graph, 0, "anims.glb", clips, {}), 1U);
    EXPECT_EQ(anim::addClipStates(graph, 0, "anims.glb", clips, {}), 0U);
    EXPECT_TRUE(read(graph).findState("Land"));
}

TEST(AnimGraphEdit, AClipABlendPlaysGetsNoStateOfItsOwn) {
    AnimGraph graph = walk();
    ASSERT_EQ(anim::makeBlend(graph, 1), "");
    graph.states.at(1).motions.front().animationsPath = "anims.glb";

    EXPECT_EQ(anim::addClipStates(graph, 0, "anims.glb", std::vector<std::string>{"Walk"}, {}), 0U);
}

TEST(AnimGraphEdit, AMixamoClipIsNamedAfterItsFile) {
    AnimGraph graph = walk();
    const std::vector<std::string> clips{"mixamo.com"};

    ASSERT_EQ(anim::addClipStates(graph, 0, "characters/jump.fbx", clips, {}), 1U);
    ASSERT_EQ(anim::addClipStates(graph, 0, "characters/land.fbx", clips, {}), 1U);

    EXPECT_TRUE(read(graph).findState("jump"));
    EXPECT_TRUE(read(graph).findState("land"));
}

TEST(AnimGraphEdit, ANewGraphStartsInTheIdleClipOfTheFile) {
    AnimGraph graph = readAnimGraph(anim::kNewGraph, "hero.animgraph");
    const std::vector<std::string> clips{"Attack", "Armature|idle", "Walk"};

    ASSERT_EQ(anim::addClipStates(graph, 0, "anims.glb", clips, {}), 3U);

    const AnimGraph again = read(graph);
    ASSERT_EQ(again.states.size(), 3U);  // its own state is gone
    const auto first = again.findState("idle");
    ASSERT_TRUE(first);
    EXPECT_EQ(again.layers.front().states.front(), *first);
    EXPECT_EQ(again.states.at(*first).clip, "Armature|idle");
}

TEST(AnimGraphEdit, AClipIsKeptWhenItsNewFileHasIt) {
    const std::vector<std::string> clips{"Idle", "Walk"};
    EXPECT_EQ(anim::clipAmong(clips, "Walk"), "Walk");
    EXPECT_EQ(anim::clipAmong(clips, "Run"), "Idle");
    EXPECT_EQ(anim::clipAmong({}, "Run"), "Run");  // not known
}

TEST(AnimGraphEdit, AMaskTakesABoneOnceAndSwitchesWhatItTakesUnderIt) {
    AnimGraph graph = walk();
    EXPECT_FALSE(anim::addMaskBone(graph, 1, "", true));
    EXPECT_TRUE(anim::addMaskBone(graph, 1, "Spine", true));
    EXPECT_FALSE(anim::addMaskBone(graph, 1, "Spine", true));
    EXPECT_TRUE(anim::addMaskBone(graph, 1, "Head", false));

    AnimGraph again = read(graph);
    EXPECT_EQ(again.layers.at(1).subtrees, std::vector<std::string>{"Spine"});
    EXPECT_EQ(again.layers.at(1).bones, std::vector<std::string>{"Head"});

    anim::switchMaskBone(again, 1, 0, true);
    EXPECT_TRUE(again.layers.at(1).subtrees.empty());
    EXPECT_EQ(again.layers.at(1).bones, (std::vector<std::string>{"Head", "Spine"}));
    anim::switchMaskBone(again, 1, 0, false);
    EXPECT_EQ(again.layers.at(1).subtrees, std::vector<std::string>{"Head"});
}
