/*
** EPITECH PROJECT, 2026
** aylo
** File description:
** EditorMissingPluginTests
*/

#include <gtest/gtest.h>

#include <algorithm>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <ios>
#include <iterator>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <system_error>
#include <vector>

#include "FakeBackend.hpp"
#include "aylo/core/reload/HotReloader.hpp"
#include "aylo/ecs/app/App.hpp"
#include "aylo/ecs/app/Plugin.hpp"
#include "aylo/ecs/app/PluginRegistry.hpp"
#include "aylo/ecs/world/World.hpp"
#include "editor/EditorSession.hpp"
#include "editor/EditorState.hpp"
#include "editor/gui/Theme.hpp"
#include "editor/gui/Toasts.hpp"
#include "editor/panels/MissingPlugins.hpp"
#include "editor/panels/Panels.hpp"
#include "editor/panels/SceneActions.hpp"
#include "editor/scene/ObjectTemplates.hpp"
#include "editor/scene/SceneEdit.hpp"
#include "plugins/AssetDirectory.hpp"
#include "plugins/HotReload.hpp"
#include "plugins/animation/AnimationPlugin.hpp"
#include "plugins/capsule/Capsule.hpp"
#include "plugins/capsule/CapsulePlugin.hpp"
#include "plugins/capsule/Capsules.hpp"
#include "plugins/mesh/MeshPlugin.hpp"

namespace {
namespace capsule = aylo::plugins::capsule;
namespace panels = aylo::editor::panels;
namespace scene = aylo::editor::scene;
using aylo::editor::EditorState;
using aylo::editor::gui::Toasts;
using aylo::editor::gui::Tone;

/// @brief A game with scenes and no model yet, which the engine could give the plugin of.
class EditorMissingPlugin : public testing::Test {
  protected:
    void SetUp() override {
        std::filesystem::remove_all(_game);
        std::filesystem::create_directories(_game / "assets");
        writeProject("engine.settings.plugins = { \"aylo.Capsule\" }\n");
        build(false);
        ASSERT_EQ(scene::createCapsuleFile(app->getWorld(), _game / "assets", "level.scene", scene::SceneMode::k3D),
                  std::nullopt);
        panels::openScene(*editor, "level.scene");
        ASSERT_TRUE(editor->scene) << editor->status;
    }

    void TearDown() override {
        editor.reset();
        std::error_code error;
        std::filesystem::remove_all(_game, error);
    }

    /// @brief Makes the App and the editor again, as a reload does, with the plugin of the models or not.
    void build(bool withModels) {
        editor.reset();
        app.emplace(aylo::ecs::RunMode::kStandalone);
        app->getWorld().getResources().insert(aylo::plugins::AssetDirectory{.path = _game / "assets"});
        app->getWorld().getResources().insert(aylo::plugins::HotReload{.reloader = &_reloader});
        app->getPluginRegistry().add("aylo.Mesh", [] { return std::make_unique<aylo::plugins::mesh::MeshPlugin>(); });
        const auto state = std::make_shared<aylo::test::plugins::FakeBackendState>();
        aylo::test::plugins::addDrawingPlugins(*app, aylo::test::plugins::makeFakeRegistry(state),
                                               aylo::test::plugins::makeFakeSettings());
        app->addPlugin(capsule::CapsulePlugin{});
        if (withModels) {
            app->addPlugin(aylo::plugins::animation::AnimationPlugin{});
            app->addPlugin(aylo::plugins::mesh::MeshPlugin{});
        }
        app->finishPlugins();
        editor = std::make_unique<EditorState>(*app, std::filesystem::path{}, session);
    }

    void writeProject(std::string_view text) const {
        std::ofstream{_game / "project.luau", std::ios::binary | std::ios::trunc} << text;
    }
    [[nodiscard]] std::string readProject() const {
        std::ifstream stream{_game / "project.luau", std::ios::binary};
        return {std::istreambuf_iterator<char>{stream}, std::istreambuf_iterator<char>{}};
    }

    std::shared_ptr<aylo::editor::EditorSession> session{std::make_shared<aylo::editor::EditorSession>(false)};
    std::optional<aylo::ecs::App> app;
    std::unique_ptr<EditorState> editor;

  private:
    std::filesystem::path _game{
        std::filesystem::temp_directory_path() /
        (std::string{"aylo-missing-plugin-"} + ::testing::UnitTest::GetInstance()->current_test_info()->name())};
    aylo::core::reload::HotReloader _reloader{_game};
};
}  // namespace

TEST_F(EditorMissingPlugin, ADroppedModelBringsItsPluginThenIsPlaced) {
    panels::placeAsset(*editor, "crate.glb", {}, {.at3D = glm::vec3{1.0F, 0.0F, 2.0F}}, scene::ObjectWorld::k3D);
    EXPECT_EQ(readProject(), "engine.settings.plugins = { \"aylo.Capsule\", \"aylo.Mesh\" }\n");
    ASSERT_EQ(session->toasts.getAll().size(), 1U);
    EXPECT_EQ(session->toasts.getAll().front().text,
              "aylo.Mesh added to your game (project.luau), as crate.glb needs it");
    EXPECT_EQ(panels::editedCapsule(*editor)->getNodes().size(), 1U);

    build(true);
    panels::openScene(*editor, "level.scene");
    panels::finishAfterReload(*editor);
    EXPECT_TRUE(panels::editedCapsule(*editor)->findNode("crate")) << editor->status;
    EXPECT_FALSE(session->afterReload);
}

TEST_F(EditorMissingPlugin, AnObjectOfTheCreateMenuBringsItsPlugin) {
    const auto objects = scene::getObjectTemplates();
    const auto cube = std::ranges::find(objects, "Cube", &scene::ObjectTemplate::name);
    ASSERT_NE(cube, objects.end());
    panels::createObject(*editor, *cube, 0);
    EXPECT_NE(readProject().find("aylo.Mesh"), std::string::npos);
    build(true);
    panels::openScene(*editor, "level.scene");
    panels::finishAfterReload(*editor);
    EXPECT_TRUE(panels::editedCapsule(*editor)->findNode("Cube")) << editor->status;
}

TEST_F(EditorMissingPlugin, SaysWhyItCannotAddOne) {
    const std::vector<std::string> mesh{"aylo.Mesh"};
    // Named already, and yet not there: adding it again would go round in circles.
    writeProject("engine.settings.plugins = { \"aylo.Mesh\" }\n");
    EXPECT_FALSE(panels::addPlugins(*editor, mesh, "crate.glb"));
    EXPECT_NE(editor->status.find("project.luau names it"), std::string::npos) << editor->status;
    writeProject("engine.settings.plugins = LIST\n");
    EXPECT_FALSE(panels::addPlugins(*editor, mesh, "crate.glb"));
    EXPECT_NE(editor->status.find("computes its list"), std::string::npos) << editor->status;
    EXPECT_EQ(readProject(), "engine.settings.plugins = LIST\n");
    EXPECT_FALSE(panels::addPlugins(*editor, std::vector<std::string>{"aylo.Nothing"}, "it"));
    EXPECT_NE(editor->status.find("this engine does not have"), std::string::npos) << editor->status;
    // The reload would lose what is not saved, but for the scenes.
    editor->materialUnsaved = true;
    EXPECT_FALSE(panels::addPlugins(*editor, mesh, "crate.glb"));
    EXPECT_NE(editor->status.find("Save the material"), std::string::npos) << editor->status;
    EXPECT_EQ(session->toasts.getAll().size(), 4U);
}

TEST(EditorToasts, ShowsAMessageForTheTimeToReadIt) {
    Toasts toasts;
    const Toasts::Clock::time_point start{};
    toasts.add("short", Tone::kWarning, start);
    toasts.add(std::string(120, 'x'), Tone::kWarning, start);
    toasts.update(start + std::chrono::seconds{3});
    EXPECT_EQ(toasts.getAll().size(), 2U);
    toasts.update(start + std::chrono::seconds{6});
    ASSERT_EQ(toasts.getAll().size(), 1U);
    EXPECT_EQ(toasts.getAll().front().text.size(), 120U);
    toasts.update(start + std::chrono::minutes{1});
    EXPECT_TRUE(toasts.getAll().empty());
}

TEST(EditorToasts, NeverShowsTheSameTwice) {
    Toasts toasts;
    for (int time = 0; time < 3; ++time) {
        toasts.add("again", Tone::kWarning);
    }
    EXPECT_EQ(toasts.getAll().size(), 1U);
    for (int index = 0; index < 10; ++index) {
        toasts.add(std::to_string(index), Tone::kInfo);
    }
    EXPECT_EQ(toasts.getAll().size(), 4U);
    EXPECT_EQ(toasts.getAll().back().text, "9");
}
