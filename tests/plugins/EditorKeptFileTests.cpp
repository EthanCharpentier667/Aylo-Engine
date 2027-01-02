/*
** EPITECH PROJECT, 2026
** aylo
** File description:
** EditorKeptFileTests
*/

#include <gtest/gtest.h>

#include <chrono>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <memory>
#include <optional>
#include <string>
#include <system_error>
#include <utility>
#include <vector>

#include "FakeBackend.hpp"
#include "aylo/ecs/app/App.hpp"
#include "aylo/ecs/schedule/RunMode.hpp"
#include "editor/EditorPlugin.hpp"
#include "editor/EditorSession.hpp"
#include "editor/scene/EditorLight.hpp"
#include "editor/scene/Gizmo.hpp"
#include "editor/scene/KeptEditor.hpp"
#include "editor/scene/KeptEditorFile.hpp"
#include "editor/scene/SceneCamera.hpp"
#include "plugins/AssetDirectory.hpp"
#include "plugins/capsule/Capsule.hpp"
#include "plugins/capsule/CapsulePlugin.hpp"

namespace {
namespace scene = aylo::editor::scene;
using aylo::plugins::capsule::CapsuleId;

/// @brief A game of two scenes and an actor, and a cache for the editor: a folder of its own for each test.
class EditorKeptFile : public ::testing::Test {
  protected:
    void SetUp() override {
        std::filesystem::remove_all(_root);
        for (const char* file : {"scenes/first.scene", "scenes/second.scene", "actors/tank.actor"}) {
            std::filesystem::create_directories((_assets / file).parent_path());
            std::ofstream{_assets / file} << "[capsule format=1]\n[node path=\".\"]\n[node path=\"Gun\"]\n";
        }
    }

    void TearDown() override {
        std::error_code error;
        std::filesystem::remove_all(_root, error);
    }

    /// @brief Runs the editor on the game, whose settings name the scene @p start: @p change is called on what is kept
    /// before it closes.
    /// @return What it had open.
    template <typename Change>
    scene::KeptEditor run(const std::string& start, Change change) {
        const auto session = std::make_shared<aylo::editor::EditorSession>(false);
        {
            const auto state = std::make_shared<aylo::test::plugins::FakeBackendState>();
            aylo::ecs::App app{aylo::ecs::RunMode::kClient};
            app.insertResource(aylo::plugins::AssetDirectory{.path = _assets});
            aylo::test::plugins::addDrawingPlugins(app, aylo::test::plugins::makeFakeRegistry(state),
                                                   aylo::test::plugins::makeFakeSettings());
            app.addPlugin(aylo::plugins::capsule::CapsulePlugin{});
            app.addPlugin(
                aylo::editor::EditorPlugin{aylo::editor::EditorOptions{.layoutFile = _root / "cache" / "layout.ini",
                                                                       .scene = start,
                                                                       .captureOutput = false,
                                                                       .session = session}});
            app.runFrame();
            app.runFrame();
        }
        scene::KeptEditor open = session->kept.value_or(scene::KeptEditor{});
        change(*session->kept);
        return open;
    }

    scene::KeptEditor run(const std::string& start) {
        return run(start, [](const scene::KeptEditor& /*kept*/) {});
    }

    const std::filesystem::path _root{
        std::filesystem::temp_directory_path() /
        (std::string{"aylo-editor-kept-file-"} + ::testing::UnitTest::GetInstance()->current_test_info()->name())};
    const std::filesystem::path _assets{_root / "game" / "assets"};
};

/// @return The whole text of @p file.
std::string readAll(const std::filesystem::path& file) {
    std::ifstream stream{file, std::ios::binary};
    return {std::istreambuf_iterator<char>{stream}, std::istreambuf_iterator<char>{}};
}
}  // namespace

TEST_F(EditorKeptFile, ReadsBackWhatItWrote) {
    scene::KeptEditor kept;
    kept.scene = "scenes/my level.scene";
    kept.actors = {"actors/tank.actor", "actors/big tree.actor"};
    kept.shown = "actors/tank.actor";
    kept.selection = {.capsule = "actors/tank.actor", .nodes = {"Turret/Big gun", "."}};
    kept.camera.pivot = {1.5F, -2.25F, 1e-7F};
    kept.camera.distance = 12.0F;
    kept.gizmoTool = scene::GizmoTool::kScale;
    scene::ActorView view{.framed = true};
    view.camera.mode = scene::SceneMode::k2D;
    view.camera.zoom = 4.0F;
    kept.views.emplace(CapsuleId::fromPath("actors/tank.actor"), view);
    kept.view.light.mode = scene::EditorLightMode::kNever;
    kept.view.light.intensity = 0.1F;
    kept.view.light.shadows = !kept.view.light.shadows;
    kept.view.showGrid = false;
    kept.view.showAllColliders = true;
    kept.view.showBones = false;
    kept.view.autoSaveGraphs = false;
    kept.view.inScripts = true;
    kept.view.folder = "my enemies/bosses";

    const std::optional<scene::KeptEditor> read =
        scene::readKeptEditor(scene::writeKeptEditor(kept, "scenes/first.scene"), "scenes/first.scene");
    ASSERT_TRUE(read.has_value());
    EXPECT_EQ(read->scene, kept.scene);
    EXPECT_EQ(read->actors, kept.actors);
    EXPECT_EQ(read->shown, kept.shown);
    EXPECT_EQ(read->selection.capsule, kept.selection.capsule);
    EXPECT_EQ(read->selection.nodes, kept.selection.nodes);
    EXPECT_EQ(read->camera.pivot, kept.camera.pivot);
    EXPECT_EQ(read->camera.distance, kept.camera.distance);
    EXPECT_EQ(read->gizmoTool, kept.gizmoTool);
    EXPECT_EQ(read->view, kept.view);
    const scene::ActorView& tank = read->views.at(CapsuleId::fromPath("actors/tank.actor"));
    EXPECT_EQ(tank.camera.mode, scene::SceneMode::k2D);
    EXPECT_EQ(tank.camera.zoom, 4.0F);
}

TEST_F(EditorKeptFile, ReadsNothingOnceTheSettingsNameAnotherScene) {
    const std::string text = scene::writeKeptEditor(scene::KeptEditor{.scene = "scenes/second.scene"}, "");
    EXPECT_TRUE(scene::readKeptEditor(text, "").has_value());
    EXPECT_FALSE(scene::readKeptEditor(text, "scenes/first.scene").has_value());
    EXPECT_FALSE(scene::readKeptEditor("", "").has_value());
}

TEST_F(EditorKeptFile, WhatAnOlderEditorDidNotShowKeepsItsDefault) {
    const auto read = scene::readKeptEditor("start \nshows 0 1 1 1\n", "");
    ASSERT_TRUE(read.has_value());
    EXPECT_FALSE(read->view.showGrid);
    EXPECT_TRUE(read->view.showAllColliders);
    EXPECT_TRUE(read->view.showBones);
    EXPECT_TRUE(read->view.autoSaveGraphs);
}

TEST_F(EditorKeptFile, ALineThatMakesNoSenseIsLeftOut) {
    const std::optional<scene::KeptEditor> read =
        scene::readKeptEditor("start \nscene scenes/a.scene\ncamera 3 x\ntool 99\nlight 7\nactor 1 2\nwhat 1\n\n", "");
    ASSERT_TRUE(read.has_value());
    EXPECT_EQ(read->scene, "scenes/a.scene");
    EXPECT_EQ(read->camera.distance, scene::SceneCamera{}.distance);
    EXPECT_EQ(read->gizmoTool, scene::GizmoTool::kMove);
    EXPECT_EQ(read->view.light, scene::EditorLight{});
    EXPECT_TRUE(read->actors.empty());
}

TEST_F(EditorKeptFile, TakesOutTheFilesThatAreGone) {
    scene::KeptEditor kept{.scene = "scenes/gone.scene", .actors = {"actors/gone.actor", "actors/tank.actor"}};
    EXPECT_TRUE(scene::keepExisting(kept, _assets));
    EXPECT_TRUE(kept.scene.empty());
    EXPECT_EQ(kept.actors, (std::vector<std::string>{"actors/tank.actor"}));
    kept.actors.clear();
    EXPECT_FALSE(scene::keepExisting(kept, _assets));
}

TEST_F(EditorKeptFile, TwoGamesOfTheSameFolderNameHaveAFileEach) {
    const std::filesystem::path one = scene::keptEditorFile(_root, _root / "one" / "duel");
    EXPECT_NE(one, scene::keptEditorFile(_root, _root / "two" / "duel"));
    EXPECT_EQ(one, scene::keptEditorFile(_root, _root / "one" / "duel"));
    EXPECT_TRUE(one.filename().string().starts_with("duel-"));
    EXPECT_TRUE(scene::keptEditorFile(_root, _root / "duel" / "game").filename().string().starts_with("duel-"));
}

TEST_F(EditorKeptFile, WritesOnlyWhatIsNewAndNotAtEachFrame) {
    const std::filesystem::path file = _root / "cache" / "kept.txt";
    const scene::KeptEditorWriter::Clock::time_point start{std::chrono::hours{1}};
    scene::KeptEditorWriter writer;
    writer.update({}, start);  // follows nothing yet
    EXPECT_FALSE(std::filesystem::exists(file));
    writer.follow(file, "");
    writer.update({.scene = "a.scene"}, start + std::chrono::seconds{1});
    EXPECT_TRUE(readAll(file).contains("a.scene"));
    writer.update({.scene = "b.scene"}, start + std::chrono::milliseconds{1100});
    EXPECT_TRUE(readAll(file).contains("a.scene"));
    writer.update({.scene = "b.scene"}, start + std::chrono::milliseconds{1600});
    EXPECT_TRUE(readAll(file).contains("b.scene"));
    std::filesystem::remove(file);
    writer.flush({.scene = "b.scene"});  // nothing new
    EXPECT_FALSE(std::filesystem::exists(file));
}

TEST_F(EditorKeptFile, TheEditorOpensWhereItWasClosed) {
    EXPECT_EQ(run("scenes/first.scene",
                  [](scene::KeptEditor& kept) {
                      kept.scene = "scenes/second.scene";
                      kept.actors = {"actors/tank.actor"};
                      kept.selection = {.capsule = "scenes/second.scene", .nodes = {"Gun"}};
                      kept.camera.distance = 3.0F;
                      kept.view.showGrid = false;
                      kept.view.folder = "actors";
                  })
                  .scene,
              "scenes/first.scene");
    const scene::KeptEditor again = run("scenes/first.scene");
    EXPECT_EQ(again.scene, "scenes/second.scene");
    EXPECT_EQ(again.actors, (std::vector<std::string>{"actors/tank.actor"}));
    EXPECT_EQ(again.selection.nodes, (std::vector<std::string>{"Gun"}));
    EXPECT_FLOAT_EQ(again.camera.distance, 3.0F);
    EXPECT_FALSE(again.view.showGrid);
    EXPECT_EQ(again.view.folder, "actors");
}

TEST_F(EditorKeptFile, TheSettingsWinWhenTheyChangeOrWhenTheSceneIsGone) {
    const auto openSecond = [](scene::KeptEditor& kept) { kept.scene = "scenes/second.scene"; };
    static_cast<void>(run("", openSecond));
    EXPECT_EQ(run("scenes/first.scene", openSecond).scene, "scenes/first.scene");
    std::filesystem::remove(_assets / "scenes" / "second.scene");
    EXPECT_EQ(run("scenes/first.scene").scene, "scenes/first.scene");
}
