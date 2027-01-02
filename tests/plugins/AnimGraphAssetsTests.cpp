/*
** EPITECH PROJECT, 2026
** aylo
** File description:
** AnimGraphAssetsTests
*/

#include <gtest/gtest.h>

#include <filesystem>
#include <memory>
#include <string>
#include <string_view>
#include <utility>

#include "SkinnedModels.hpp"
#include "TestModels.hpp"
#include "aylo/core/reload/ChangeSet.hpp"
#include "aylo/core/reload/HotReloader.hpp"
#include "aylo/core/reload/ReloadOutcome.hpp"
#include "aylo/ecs/app/App.hpp"
#include "aylo/ecs/schedule/RunMode.hpp"
#include "core/asset/AssetId.hpp"
#include "core/vfs/DirectorySource.hpp"
#include "plugins/AssetDirectory.hpp"
#include "plugins/AssetLoaders.hpp"
#include "plugins/HotReload.hpp"
#include "plugins/animation/AnimGraphAssets.hpp"
#include "plugins/animation/AnimGraphReloadable.hpp"
#include "plugins/animation/AnimationAssets.hpp"
#include "plugins/animation/AnimationPlugin.hpp"
#include "plugins/animation/Animator.hpp"
#include "plugins/animation/StateMachine.hpp"
#include "plugins/transform/TransformPlugin.hpp"

namespace {
using aylo::core::asset::AssetId;
using aylo::core::reload::ChangeSet;
using aylo::core::reload::ReloadOutcome;
using aylo::plugins::animation::AnimationAssets;
using aylo::plugins::animation::AnimationState;
using aylo::plugins::animation::Animator;
using aylo::plugins::animation::AnimatorPose;
using aylo::plugins::animation::AnimGraphAssets;
using aylo::plugins::animation::AnimGraphReloadable;
using aylo::plugins::animation::clipId;

constexpr std::string_view kTwoStates =
    "[state name=\"rest\"]\n[state name=\"bend\" clip=\"Bend\"]\n"
    "[parameter name=\"go\" type=trigger]\n"
    "[transition from=\"rest\" to=\"bend\" fade=0]\nwhen = { parameter=\"go\" }\n";

/// @brief A graph file in an assets folder.
struct Graphs {
    aylo::test::plugins::AssetsFolder folder;
    AnimGraphAssets graphs;

    Graphs() { graphs.setSource(std::make_shared<aylo::core::vfs::DirectorySource>(folder.root())); }
};
}  // namespace

TEST(AnimGraphAssets, ReadsAGraphOnFirstUse) {
    Graphs files;
    files.folder.write("hero.animgraph", kTwoStates);
    const AssetId id = files.graphs.load("./hero.animgraph");

    EXPECT_EQ(id, AssetId::fromPath("hero.animgraph"));
    EXPECT_EQ(files.graphs.get(id)->state, AnimationState::kQueued);
    const AnimGraphAssets::Entry* entry = files.graphs.read(id);
    ASSERT_NE(entry, nullptr);
    EXPECT_EQ(entry->state, AnimationState::kLoaded);
    EXPECT_EQ(entry->graph->states.size(), 2U);
    EXPECT_EQ(files.graphs.read(AssetId::fromPath("other.animgraph")), nullptr);
}

TEST(AnimGraphAssets, AFileThatCannotBeReadFailsNamingItOnce) {
    Graphs files;
    files.folder.write("broken.animgraph", "[state name=idle]");
    static_cast<void>(files.graphs.load("broken.animgraph"));
    static_cast<void>(files.graphs.load("missing.animgraph"));

    const auto failed = files.graphs.readQueued();
    ASSERT_EQ(failed.size(), 2U);
    for (const AnimGraphAssets::Entry* entry : failed) {
        EXPECT_EQ(entry->state, AnimationState::kFailed);
        EXPECT_TRUE(entry->error.starts_with("Animation graph '" + entry->path + "'")) << entry->error;
    }
    EXPECT_TRUE(files.graphs.readQueued().empty());
}

TEST(AnimGraphAssets, ReplacesAGraphWithoutTouchingItsFile) {
    Graphs files;
    files.folder.write("hero.animgraph", kTwoStates);
    const AssetId id = files.graphs.load("hero.animgraph");
    static_cast<void>(files.graphs.read(id));
    aylo::plugins::animation::AnimGraph edited =
        aylo::plugins::animation::readAnimGraph("[state name=\"rest\"]\n", "elsewhere");

    EXPECT_TRUE(files.graphs.replace(id, std::move(edited)));
    const AnimGraphAssets::Entry* entry = files.graphs.get(id);
    EXPECT_EQ(entry->graph->states.size(), 1U);
    EXPECT_EQ(entry->graph->path, "hero.animgraph");
    EXPECT_EQ(entry->version, 1U);
    EXPECT_FALSE(files.graphs.replace(AssetId::fromPath("other.animgraph"), {}));
    EXPECT_TRUE(files.graphs.reload("hero.animgraph"));
    EXPECT_EQ(files.graphs.get(id)->graph->states.size(), 2U);
    EXPECT_EQ(files.graphs.get(id)->version, 2U);
}

TEST(AnimGraphAssets, AFileTheEditorWroteOrIsAheadOfIsNotReadOverItsGraph) {
    Graphs files;
    files.folder.write("hero.animgraph", kTwoStates);
    const AssetId id = files.graphs.load("hero.animgraph");
    static_cast<void>(files.graphs.read(id));
    const aylo::plugins::animation::AnimGraph edited =
        aylo::plugins::animation::readAnimGraph("[state name=\"rest\"]\n", "hero.animgraph");
    EXPECT_TRUE(files.graphs.replace(id, edited));

    files.graphs.setUnsaved({id});
    EXPECT_FALSE(files.graphs.reload("hero.animgraph"));
    EXPECT_EQ(files.graphs.get(id)->graph->states.size(), 1U);

    // Saved: the file says what the graph is, which keeps its version, and so its history.
    files.folder.write("hero.animgraph", aylo::plugins::animation::writeAnimGraph(edited));
    files.graphs.setUnsaved({});
    EXPECT_FALSE(files.graphs.reload("hero.animgraph"));
    EXPECT_EQ(files.graphs.get(id)->version, 1U);
}

TEST(AnimGraphReloadable, ReadsAGraphAgainAndKeepsTheLastOneWhenTheFileIsBroken) {
    Graphs files;
    files.folder.write("hero.animgraph", kTwoStates);
    const AssetId id = files.graphs.load("hero.animgraph");
    static_cast<void>(files.graphs.read(id));
    AnimGraphReloadable reloadable{&files.graphs, "assets"};
    EXPECT_EQ(reloadable.watched().at(0).extensions.at(0), ".animgraph");

    files.folder.write("hero.animgraph", "[state name=\"rest\"]\n");
    ReloadOutcome outcome = reloadable.reload(ChangeSet{.modified = {"assets/hero.animgraph"}});
    EXPECT_EQ(outcome.status, ReloadOutcome::Status::kApplied);
    EXPECT_EQ(outcome.what.at(0), "animation graph hero.animgraph");
    EXPECT_EQ(files.graphs.get(id)->graph->states.size(), 1U);

    files.folder.write("hero.animgraph", "[stat]\n");
    outcome = reloadable.reload(ChangeSet{.modified = {"assets/hero.animgraph"}});
    EXPECT_EQ(outcome.status, ReloadOutcome::Status::kFailed);
    EXPECT_NE(outcome.message.find("hero.animgraph:1:2"), std::string::npos) << outcome.message;
    EXPECT_EQ(files.graphs.get(id)->graph->states.size(), 1U);

    // A graph the game never asked for is not read.
    outcome = reloadable.reload(ChangeSet{.added = {"assets/other.animgraph"}});
    EXPECT_EQ(outcome.status, ReloadOutcome::Status::kApplied);
    EXPECT_TRUE(outcome.what.empty());
}

TEST(AnimationPlugin, RunsTheGraphOfAnAnimator) {
    aylo::test::plugins::AssetsFolder folder;
    folder.write("models/bar.glb", aylo::test::plugins::bytesOf(aylo::test::plugins::kSkinnedBarGlb));
    folder.write("hero.animgraph", kTwoStates);
    aylo::ecs::App app{aylo::ecs::RunMode::kServer};
    app.insertResource(aylo::plugins::AssetDirectory{.path = folder.root()});
    app.addPlugin(aylo::plugins::transform::TransformPlugin{});
    app.addPlugin(aylo::plugins::animation::AnimationPlugin{});
    auto& resources = app.getWorld().getResources();
    const AssetId bar = resources.getMut<AnimationAssets>()->load("models/bar.glb");
    // As a capsule names it.
    ASSERT_TRUE(resources.get<aylo::plugins::AssetLoaders>()->load("hero.animgraph"));
    const auto entity = app.getWorld().spawn();
    app.getWorld().getComponents().add(entity, Animator{.skeleton = bar, .graph = AssetId::fromPath("hero.animgraph")});

    app.runFrame();
    EXPECT_EQ(app.getWorld().getComponents().get<Animator>(entity)->state, AssetId::fromPath("rest"));

    aylo::plugins::animation::setParameter(*app.getWorld().getComponents().getMut<Animator>(entity),
                                           AssetId::fromPath("go"), 1.0F);
    app.runFrame();
    const auto animator = app.getWorld().getComponents().get<Animator>(entity);
    EXPECT_EQ(animator->state, AssetId::fromPath("bend"));
    EXPECT_EQ(animator->clip, clipId("Bend"));
    EXPECT_FLOAT_EQ(animator->parameterValues.at(0), 0.0F);
    EXPECT_FALSE(app.getWorld().getComponents().get<AnimatorPose>(entity)->joints.empty());
}

TEST(AnimationPlugin, ADirectAnimatorIgnoresItsGraph) {
    aylo::test::plugins::AssetsFolder folder;
    folder.write("models/bar.glb", aylo::test::plugins::bytesOf(aylo::test::plugins::kSkinnedBarGlb));
    folder.write("hero.animgraph", kTwoStates);
    aylo::ecs::App app{aylo::ecs::RunMode::kServer};
    app.insertResource(aylo::plugins::AssetDirectory{.path = folder.root()});
    app.addPlugin(aylo::plugins::transform::TransformPlugin{});
    app.addPlugin(aylo::plugins::animation::AnimationPlugin{});
    auto& resources = app.getWorld().getResources();
    const AssetId bar = resources.getMut<AnimationAssets>()->load("models/bar.glb");
    const AssetId graph = resources.getMut<AnimGraphAssets>()->load("hero.animgraph");
    const auto entity = app.getWorld().spawn();
    app.getWorld().getComponents().add(
        entity, Animator{.skeleton = bar, .clip = clipId("Bend"), .graph = graph, .direct = true});

    app.runFrame();
    const auto animator = app.getWorld().getComponents().get<Animator>(entity);
    EXPECT_EQ(animator->clip, clipId("Bend"));
    EXPECT_EQ(animator->state, AssetId{});
}

TEST(AnimationPlugin, FollowsItsGraphFilesWhenHotReloadIsOn) {
    aylo::test::plugins::AssetsFolder folder;
    aylo::core::reload::HotReloader reloader{folder.root().parent_path(), [](std::string_view) {}};
    aylo::ecs::App app{aylo::ecs::RunMode::kServer};
    app.insertResource(aylo::plugins::AssetDirectory{.path = folder.root()});
    app.insertResource(aylo::plugins::HotReload{.reloader = &reloader});
    app.addPlugin(aylo::plugins::transform::TransformPlugin{});
    app.addPlugin(aylo::plugins::animation::AnimationPlugin{});

    EXPECT_EQ(reloader.size(), 1U);
}
