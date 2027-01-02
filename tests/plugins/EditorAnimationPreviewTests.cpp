/*
** EPITECH PROJECT, 2026
** aylo
** File description:
** EditorAnimationPreviewTests
*/

#include <gtest/gtest.h>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <glm/geometric.hpp>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "SkinnedModels.hpp"
#include "TestModels.hpp"
#include "aylo/ecs/app/App.hpp"
#include "aylo/ecs/entity/Entity.hpp"
#include "aylo/ecs/event/EventCursor.hpp"
#include "aylo/ecs/hierarchy/Parent.hpp"
#include "aylo/ecs/resource/Resources.hpp"
#include "aylo/ecs/schedule/Schedules.hpp"
#include "aylo/ecs/world/World.hpp"
#include "aylo/model/Skeleton.hpp"
#include "core/asset/AssetId.hpp"
#include "editor/anim/AnimGraphEdit.hpp"
#include "editor/anim/AnimationDebug.hpp"
#include "editor/anim/AnimationHold.hpp"
#include "editor/anim/AnimationPreview.hpp"
#include "editor/anim/Bones.hpp"
#include "plugins/AssetDirectory.hpp"
#include "plugins/animation/AnimGraph.hpp"
#include "plugins/animation/AnimGraphAssets.hpp"
#include "plugins/animation/AnimationAssets.hpp"
#include "plugins/animation/AnimationPlugin.hpp"
#include "plugins/animation/Animator.hpp"
#include "plugins/animation/Bone.hpp"
#include "plugins/capsule/Capsule.hpp"
#include "plugins/capsule/CapsulePlugin.hpp"
#include "plugins/capsule/Capsules.hpp"
#include "plugins/transform/Transform.hpp"
#include "plugins/transform/TransformPlugin.hpp"

namespace {
namespace anim = aylo::editor::anim;
namespace capsule = aylo::plugins::capsule;
using aylo::plugins::animation::Animator;
using aylo::plugins::animation::clipId;
using aylo::plugins::transform::Transform3D;

/// @brief An App with the transforms, the capsules and the animations, the root motion model (clips Walk and Turn) in
/// its assets, and a capsule "actors/walker.actor" whose child "Body" animates it.
class AnimationPreviewTest : public ::testing::Test {
  protected:
    void SetUp() override {
        folder.write("models/walker.glb", aylo::test::plugins::bytesOf(aylo::test::plugins::kRootWalkGlb));
        folder.write("models/bar.glb", aylo::test::plugins::bytesOf(aylo::test::plugins::kSkinnedBarGlb));
        folder.write("models/leg.glb", aylo::test::plugins::bytesOf(aylo::test::plugins::kLegGlb));
        folder.write("models/broken.glb", std::string_view{"not a model"});
        app.insertResource(aylo::plugins::AssetDirectory{.path = folder.root()});
        app.addPlugin(aylo::plugins::transform::TransformPlugin{});
        app.addPlugin(capsule::CapsulePlugin{});
        app.addPlugin(aylo::plugins::animation::AnimationPlugin{});
        app.finishPlugins();
        auto& components = app.getWorld().getComponents();
        const aylo::core::asset::AssetId walker =
            app.getWorld().getResources().getMut<aylo::plugins::animation::AnimationAssets>()->load(
                "models/walker.glb");
        capsule::Capsule actor{"actors/walker.actor"};
        actor.editNode(0).values.set(components, Transform3D{});
        const std::uint32_t body = actor.addNode("Body", 0);
        actor.editNode(body).values.set(components, Transform3D{});
        actor.editNode(body).values.set(components, Animator{.skeleton = walker, .clip = clipId("Turn")});
        app.getWorld().getResources().getMut<capsule::Capsules>()->define(std::move(actor));
    }

    aylo::ecs::World& world() { return app.getWorld(); }

    aylo::test::plugins::AssetsFolder folder;
    aylo::ecs::App app;
};
}  // namespace

TEST_F(AnimationPreviewTest, AModelIsShownAloneFarAwayWithItsClips) {
    std::string error;
    const std::optional<anim::AnimationPreview> preview = anim::previewModel(world(), "models/walker.glb", error);
    ASSERT_TRUE(preview) << error;
    EXPECT_EQ(preview->source, "models/walker.glb");
    EXPECT_EQ(world().getComponents().get<Transform3D>(preview->anchor)->position, anim::kPreviewOrigin);
    EXPECT_EQ(world().getComponents().get<aylo::ecs::Parent>(preview->animated)->entity, preview->anchor);
    EXPECT_EQ(preview->clips, (std::vector<std::string>{"Walk", "Turn"}));
    EXPECT_TRUE(anim::isAlive(world(), *preview));

    anim::endPreview(world(), *preview);
    EXPECT_EQ(world().getEntityCount(), 0U);
}

TEST_F(AnimationPreviewTest, AClipPlaysPausesScrubsAndSlowsDown) {
    std::string error;
    std::optional<anim::AnimationPreview> preview = anim::previewModel(world(), "models/walker.glb", error);
    ASSERT_TRUE(preview) << error;
    anim::playClip(world(), *preview, "Walk", false, 0.5F);
    const Animator& animator = *world().getComponents().get<Animator>(preview->animated);
    EXPECT_EQ(animator.clip, clipId("Walk"));
    EXPECT_FALSE(animator.loop);
    EXPECT_FLOAT_EQ(animator.speed, 0.5F);
    EXPECT_TRUE(animator.direct);
    EXPECT_TRUE(anim::isPlaying(world(), *preview));
    EXPECT_NEAR(anim::lengthOf(world(), *preview), 25.0F / 24.0F, 1e-3F);

    anim::setPlaying(world(), *preview, false);
    anim::scrub(world(), *preview, 0.4F);
    EXPECT_FALSE(anim::isPlaying(world(), *preview));
    EXPECT_FLOAT_EQ(anim::timeOf(world(), *preview), 0.4F);
    anim::setPace(world(), *preview, 2.0F, true);
    EXPECT_FLOAT_EQ(world().getComponents().get<Animator>(preview->animated)->speed, 2.0F);
    EXPECT_TRUE(world().getComponents().get<Animator>(preview->animated)->loop);
}

TEST_F(AnimationPreviewTest, ACapsulePlaysThroughItsAnimatedEntity) {
    std::string error;
    std::optional<anim::AnimationPreview> preview = anim::previewCapsule(world(), "actors/walker.actor", error);
    ASSERT_TRUE(preview) << error;
    EXPECT_EQ(world().getComponents().get<Animator>(preview->animated)->clip, clipId("Turn"));
    EXPECT_EQ(preview->clips.size(), 2U);
    anim::playClip(world(), *preview, "Walk", true, 1.0F);
    EXPECT_EQ(world().getComponents().get<Animator>(preview->animated)->clip, clipId("Walk"));

    anim::endPreview(world(), *preview);
    EXPECT_FALSE(anim::isAlive(world(), *preview));
    EXPECT_EQ(world().getEntityCount(), 0U);
}

TEST_F(AnimationPreviewTest, WhatCannotBeShownSaysWhy) {
    std::string error;
    EXPECT_FALSE(anim::previewModel(world(), "models/broken.glb", error));
    EXPECT_NE(error.find("broken.glb"), std::string::npos) << error;
    EXPECT_FALSE(anim::previewCapsule(world(), "actors/nobody.actor", error));
    EXPECT_EQ(error, "No capsule 'actors/nobody.actor'");
    capsule::Capsule still{"actors/still.actor"};
    world().getResources().getMut<capsule::Capsules>()->define(std::move(still));
    EXPECT_FALSE(anim::previewCapsule(world(), "actors/still.actor", error));
    EXPECT_EQ(error, "'actors/still.actor' has no aylo.Animator");
    EXPECT_EQ(world().getEntityCount(), 0U);
}

TEST_F(AnimationPreviewTest, AnimatorsRestWhileEditingAndOnlyThePreviewPlays) {
    anim::addHoldAnimatorsSystems(app);
    app.getSchedules().setPaused(true);  // as the editor does while editing
    std::string error;
    std::optional<anim::AnimationPreview> preview = anim::previewModel(world(), "models/walker.glb", error);
    ASSERT_TRUE(preview) << error;
    anim::playClip(world(), *preview, "Turn", true, 1.0F);
    const aylo::core::asset::AssetId skeleton = world().getComponents().get<Animator>(preview->animated)->skeleton;
    const aylo::ecs::Entity character = world().spawn(
        Transform3D{}, Animator{.skeleton = skeleton, .clip = clipId("Turn"), .time = 0.25F, .loop = true});
    const auto poseOf = [this](aylo::ecs::Entity entity) -> const aylo::plugins::animation::AnimatorPose& {
        return *world().getComponents().get<aylo::plugins::animation::AnimatorPose>(entity);
    };
    const auto isSame = [](const aylo::plugins::animation::Pose& one, const aylo::plugins::animation::Pose& other) {
        return std::ranges::equal(one, other, [](const auto& left, const auto& right) {
            return left.translation == right.translation && left.rotation == right.rotation;
        });
    };
    const auto isAtRest = [&](aylo::ecs::Entity entity) {
        const aylo::plugins::animation::AnimatorPose& pose = poseOf(entity);
        return isSame(pose.local, aylo::plugins::animation::restPoseOf(pose.skeleton->skeleton));
    };
    const auto timeOf = [this](aylo::ecs::Entity entity) {
        return world().getComponents().get<Animator>(entity)->time;
    };

    anim::holdAnimators(world(), false, {preview->animated});
    anim::scrub(world(), *preview, 0.5F);
    app.runFrame();
    app.runFrame();
    EXPECT_TRUE(isAtRest(character));
    EXPECT_FLOAT_EQ(timeOf(character), 0.25F);
    EXPECT_FALSE(isAtRest(preview->animated));

    anim::holdAnimators(world(), true, {});  // Play
    app.getSchedules().setPaused(false);
    app.runFrame();
    EXPECT_FALSE(isAtRest(character));

    app.getSchedules().setPaused(true);  // Pause: as it was, whatever its animator says now
    const aylo::plugins::animation::Pose before = poseOf(character).local;
    world().getComponents().getMut<Animator>(character)->time = 0.75F;
    app.runFrame();
    EXPECT_TRUE(isSame(poseOf(character).local, before));
    EXPECT_FLOAT_EQ(timeOf(character), 0.75F);
    app.getSchedules().step();
    app.runFrame();
    EXPECT_FALSE(isSame(poseOf(character).local, before));
}

TEST_F(AnimationPreviewTest, AGraphRunsOnThePreviewDrivenByHand) {
    folder.write("models/walker.animgraph", std::string_view{R"([parameter name="go" type=trigger]
[state name="turn" clip="Turn"]
[state name="walk" clip="Walk"]
[transition from="turn" to="walk" fade=0.5]
when = { parameter="go" }
)"});
    aylo::core::asset::AssetId id;
    std::shared_ptr<const aylo::plugins::animation::AnimGraph> read;
    {
        auto graphs = world().getResources().getMut<aylo::plugins::animation::AnimGraphAssets>();
        id = graphs->load("models/walker.animgraph");
        read = graphs->read(id)->graph;
        ASSERT_NE(read, nullptr) << graphs->get(id)->error;
    }
    const aylo::plugins::animation::AnimGraph& graph = *read;
    std::string error;
    std::optional<anim::AnimationPreview> preview = anim::previewModel(world(), "models/walker.glb", error);
    ASSERT_TRUE(preview) << error;

    anim::runGraph(world(), *preview, id);
    app.runFrame();
    EXPECT_TRUE(anim::runsGraph(world(), *preview, id));
    anim::GraphCursor cursor = anim::cursorOf(world(), *preview, graph, 0);
    EXPECT_EQ(cursor.state, std::optional<std::size_t>{0});
    EXPECT_GE(cursor.part, 0.0F);
    EXPECT_FALSE(cursor.fromState);

    anim::setGraphParameter(world(), *preview, graph.parameters.at(0), 1.0F);
    EXPECT_FLOAT_EQ(anim::graphParameter(world(), *preview, graph.parameters.at(0)), 1.0F);
    app.runFrame();
    cursor = anim::cursorOf(world(), *preview, graph, 0);
    EXPECT_EQ(cursor.state, std::optional<std::size_t>{1});
    EXPECT_EQ(cursor.fromState, std::optional<std::size_t>{0});
    EXPECT_FLOAT_EQ(anim::graphParameter(world(), *preview, graph.parameters.at(0)), 0.0F);  // consumed

    anim::playClip(world(), *preview, "Turn", true, 1.0F);
    EXPECT_FALSE(anim::runsGraph(world(), *preview, id));
    anim::runGraph(world(), *preview, id);
    anim::stopGraph(world(), *preview);
    EXPECT_FALSE(anim::runsGraph(world(), *preview, id));
    EXPECT_EQ(world().getComponents().get<Animator>(preview->animated)->graph, aylo::core::asset::AssetId{});
}

TEST_F(AnimationPreviewTest, AMarkerPlacedInTheEditorFiresInTheGame) {
    folder.write("models/steps.animgraph", std::string_view{"[state name=\"walk\" clip=\"Walk\"]\n"});
    aylo::core::asset::AssetId id;
    {
        auto graphs = world().getResources().getMut<aylo::plugins::animation::AnimGraphAssets>();
        id = graphs->load("models/steps.animgraph");
        ASSERT_NE(graphs->read(id)->graph, nullptr);
        aylo::plugins::animation::AnimGraph edited = *graphs->get(id)->graph;
        const auto [section, marker] = anim::addMarker(edited, "Walk", 0.0F);
        edited.clips.at(section).markers.at(marker).name = "footstep";
        anim::GraphCheck check = anim::checked(edited);
        ASSERT_TRUE(check.graph) << check.error;
        ASSERT_TRUE(graphs->replace(id, std::move(*check.graph)));
    }
    std::string error;
    std::optional<anim::AnimationPreview> preview = anim::previewModel(world(), "models/walker.glb", error);
    ASSERT_TRUE(preview) << error;

    anim::runGraph(world(), *preview, id);
    // The first frame of an App lasts no time, so passes no marker: heard once, when the clip moves.
    app.runFrame();
    app.runFrame();

    aylo::ecs::EventCursor cursor;
    std::vector<std::string> heard;
    for (const aylo::plugins::animation::AnimationMarker& event :
         world().getEvents().read<aylo::plugins::animation::AnimationMarker>(cursor)) {
        heard.push_back(std::string{event.name.view()});
    }
    EXPECT_EQ(heard, std::vector<std::string>{"footstep"});
}

TEST_F(AnimationPreviewTest, ADebuggedAnimatorShowsItsBonesAndWhereItsGraphIs) {
    folder.write("models/debug.animgraph", std::string_view{"[state name=\"walk\" clip=\"Walk\"]\n"});
    aylo::core::asset::AssetId id;
    std::shared_ptr<const aylo::plugins::animation::AnimGraph> read;
    {
        auto graphs = world().getResources().getMut<aylo::plugins::animation::AnimGraphAssets>();
        id = graphs->load("models/debug.animgraph");
        read = graphs->read(id)->graph;
        ASSERT_NE(read, nullptr) << graphs->get(id)->error;
    }
    std::string error;
    std::optional<anim::AnimationPreview> preview = anim::previewModel(world(), "models/walker.glb", error);
    ASSERT_TRUE(preview) << error;
    EXPECT_TRUE(anim::bonesOf(world(), preview->animated).empty());  // no pose before its first frame
    EXPECT_EQ(anim::graphAnimatorOf(world(), preview->animated), nullptr);

    anim::runGraph(world(), *preview, id);
    app.runFrame();

    const std::vector<anim::BoneSegment> bones = anim::bonesOf(world(), preview->animated);
    const auto* skeleton = anim::skeletonOf(world(), aylo::core::asset::AssetId::fromPath("models/walker.glb"));
    ASSERT_NE(skeleton, nullptr);
    ASSERT_EQ(bones.size(), skeleton->bones.size());
    for (std::size_t bone = 0; bone < bones.size(); ++bone) {
        EXPECT_EQ(bones.at(bone).name, skeleton->bones.at(bone).name);
        const std::int32_t parent = skeleton->bones.at(bone).parent;
        EXPECT_EQ(bones.at(bone).from, parent < 0 ? bones.at(bone).to : bones.at(static_cast<std::size_t>(parent)).to);
    }
    EXPECT_LT(glm::distance(bones.front().to, anim::kPreviewOrigin), 10.0F);  // in the world, where the model is
    const Animator* animator = anim::graphAnimatorOf(world(), preview->animated);
    ASSERT_NE(animator, nullptr);
    EXPECT_EQ(anim::cursorOf(world(), *animator, *read, 0).state, std::optional<std::size_t>{0});
    EXPECT_TRUE(anim::bonesOf(world(), aylo::ecs::Entity{}).empty());
}

TEST_F(AnimationPreviewTest, TheClipsOfAnotherFilePlayOnTheModel) {
    std::string error;
    std::optional<anim::AnimationPreview> preview = anim::previewModel(world(), "models/bar.glb", error);
    ASSERT_TRUE(preview) << error;
    const std::vector<std::string> own = preview->clips;

    EXPECT_EQ(anim::addClips(world(), *preview, "models/walker.glb"), "");
    EXPECT_EQ(anim::addClips(world(), *preview, "models/walker.glb"), "");  // offered once

    EXPECT_EQ(preview->clips, own);
    ASSERT_EQ(preview->added.size(), 1U);
    EXPECT_EQ(preview->added.front().names, (std::vector<std::string>{"Walk", "Turn"}));

    anim::playClip(world(), *preview, "Walk", true, 1.0F, "models/walker.glb");
    const Animator& animator = *world().getComponents().get<Animator>(preview->animated);
    EXPECT_EQ(animator.animations, aylo::core::asset::AssetId::fromPath("models/walker.glb"));
    EXPECT_EQ(animator.skeleton, aylo::core::asset::AssetId::fromPath("models/bar.glb"));
    app.runFrame();
    const auto* pose = world().getComponents().get<aylo::plugins::animation::AnimatorPose>(preview->animated);
    ASSERT_NE(pose, nullptr);
    ASSERT_EQ(pose->clips.size(), 1U);  // found in its file and bound to the bones of the model
    EXPECT_NE(pose->clips.front()->bound.clip, nullptr);
    EXPECT_NEAR(anim::lengthOf(world(), *preview), 25.0F / 24.0F, 1e-3F);
}

TEST_F(AnimationPreviewTest, AFileThatCannotAnimateTheModelSaysWhy) {
    std::string error;
    std::optional<anim::AnimationPreview> preview = anim::previewModel(world(), "models/leg.glb", error);
    ASSERT_TRUE(preview) << error;

    EXPECT_NE(anim::addClips(world(), *preview, "models/walker.glb").find("the same names"), std::string::npos);
    EXPECT_NE(anim::addClips(world(), *preview, "models/broken.glb"), "");
    EXPECT_NE(anim::addClips(world(), *preview, "models/none.glb"), "");
    EXPECT_TRUE(preview->added.empty());

    preview = anim::previewModel(world(), "models/walker.glb", error);
    ASSERT_TRUE(preview) << error;
    EXPECT_NE(anim::addClips(world(), *preview, "models/leg.glb").find("no animation"), std::string::npos);
}

TEST_F(AnimationPreviewTest, TheFilesOfAGraphAreOfferedWhenTheyFitTheModel) {
    std::string error;
    std::optional<anim::AnimationPreview> preview = anim::previewModel(world(), "models/bar.glb", error);
    ASSERT_TRUE(preview) << error;
    const auto graph = aylo::plugins::animation::readAnimGraph(R"([parameter name="speed" type=float]
[state name="walk" clip="Walk" animations="models/walker.glb"]
[state name="kick" clip="Kick" animations="models/broken.glb"]
[state name="move" x="speed"]
motion = { clip="Walk", x=0 }
motion = { clip="Turn", x=1, animations="models/walker.glb" }
)",
                                                               "bar.animgraph");

    anim::addGraphClips(world(), *preview, graph);

    ASSERT_EQ(preview->added.size(), 1U);
    EXPECT_EQ(preview->added.front().file, "models/walker.glb");
}

TEST_F(AnimationPreviewTest, TheBonesOfAModelAreNamed) {
    auto assets = app.getWorld().getResources().getMut<aylo::plugins::animation::AnimationAssets>();
    const aylo::core::asset::AssetId walker = assets->load("models/walker.glb");
    const aylo::core::asset::AssetId broken = assets->load("models/broken.glb");

    const std::vector<std::string> bones = anim::boneNamesOf(app.getWorld(), walker);
    ASSERT_FALSE(bones.empty());
    EXPECT_EQ(anim::boneNameOf(bones, aylo::plugins::animation::boneId(bones.back())), bones.back());
    EXPECT_EQ(anim::boneNameOf(bones, aylo::plugins::animation::boneId("no such bone")), "");
    EXPECT_TRUE(anim::boneNamesOf(app.getWorld(), broken).empty());
    EXPECT_TRUE(anim::boneNamesOf(app.getWorld(), {}).empty());
}

TEST_F(AnimationPreviewTest, AChosenBoneIsSavedByItsName) {
    const aylo::core::asset::AssetId hand = anim::chooseBone(app.getWorld(), "hand_r");
    EXPECT_EQ(hand, aylo::plugins::animation::boneId("hand_r"));
    const auto* capsules = app.getWorld().getResources().get<capsule::Capsules>();
    ASSERT_NE(capsules->findAssetPath(hand), nullptr);
    EXPECT_EQ(*capsules->findAssetPath(hand), "hand_r");
}

TEST(EditorBones, ASearchLooksForThePartOfANameWhateverTheCase) {
    EXPECT_TRUE(anim::matchesSearch("mixamorig:LeftHand", ""));
    EXPECT_TRUE(anim::matchesSearch("mixamorig:LeftHand", "lefth"));
    EXPECT_FALSE(anim::matchesSearch("mixamorig:LeftHand", "right"));
}
