/*
** EPITECH PROJECT, 2026
** aylo
** File description:
** EditorWindowTests
*/

#include <gtest/gtest.h>

#include <filesystem>
#include <fstream>
#include <glm/ext/vector_int2.hpp>
#include <glm/ext/vector_uint2.hpp>
#include <memory>
#include <optional>
#include <string>
#include <utility>

#include "FakeBackend.hpp"
#include "aylo/contract/platform/WindowPlacement.hpp"
#include "aylo/ecs/app/App.hpp"
#include "aylo/ecs/schedule/RunMode.hpp"
#include "core/config/Settings.hpp"
#include "editor/EditorPlugin.hpp"
#include "editor/EditorSession.hpp"
#include "editor/shell/WindowFile.hpp"
#include "plugins/capsule/CapsulePlugin.hpp"

namespace {
namespace shell = aylo::editor::shell;
using aylo::contract::platform::WindowPlacement;

/// @brief Runs an App with the editor and @p session for a few frames, its window told to be at @p placement, for a
/// game that asks for a fullscreen window of 800x600.
/// @return What the platform was asked to open.
aylo::contract::platform::WindowConfig openEditor(const std::shared_ptr<aylo::editor::EditorSession>& session,
                                                  const std::optional<WindowPlacement>& placement) {
    const auto state = std::make_shared<aylo::test::plugins::FakeBackendState>();
    state->placement = placement;
    aylo::core::config::Settings settings = aylo::test::plugins::makeFakeSettings();
    settings.set("window.size", std::vector<double>{800.0, 600.0});
    settings.set("window.fullscreen", true);
    aylo::ecs::App app{aylo::ecs::RunMode::kClient};
    aylo::test::plugins::addDrawingPlugins(app, aylo::test::plugins::makeFakeRegistry(state), std::move(settings));
    app.addPlugin(aylo::plugins::capsule::CapsulePlugin{});
    app.addPlugin(aylo::editor::EditorPlugin{aylo::editor::EditorOptions{
        .layoutFile = std::filesystem::path{}, .captureOutput = false, .session = session}});
    app.runFrame();
    app.runFrame();
    return state->window;
}
}  // namespace

TEST(EditorWindow, OpensAtItsOwnSizeNotTheGames) {
    const auto session = std::make_shared<aylo::editor::EditorSession>(false);
    const auto window = openEditor(session, std::nullopt);
    ASSERT_TRUE(window.placement.has_value());
    EXPECT_EQ(*window.placement, shell::kFirstWindow);
}

TEST(EditorWindow, OpensWhereThePreviousAppLeftIt) {
    const auto session = std::make_shared<aylo::editor::EditorSession>(false);
    const WindowPlacement moved{.size = {1234, 777}, .position = glm::ivec2{40, 60}};
    static_cast<void>(openEditor(session, moved));
    const auto rebuilt = openEditor(session, moved);
    ASSERT_TRUE(rebuilt.placement.has_value());
    EXPECT_EQ(*rebuilt.placement, moved);
}

TEST(EditorWindow, KeepsTheSizeBeforeItWasMaximized) {
    const WindowPlacement before{.size = {1000, 700}, .position = glm::ivec2{10, 20}};
    const WindowPlacement kept =
        shell::keepPlacement(before, {.size = {2560, 1400}, .position = glm::ivec2{0, 0}, .maximized = true});
    EXPECT_TRUE(kept.maximized);
    EXPECT_EQ(kept.size, before.size);
    EXPECT_EQ(kept.position, before.position);
    EXPECT_FALSE(shell::keepPlacement(kept, before).maximized);
}

TEST(EditorWindow, IgnoresAMinimizedWindow) {
    const WindowPlacement before{.size = {1000, 700}};
    EXPECT_EQ(shell::keepPlacement(before, {.size = {0, 0}}), before);
}

TEST(EditorWindow, ReadsBackWhatItWrote) {
    const std::filesystem::path file =
        std::filesystem::temp_directory_path() / "aylo-editor-window-tests" / "window.txt";
    std::filesystem::remove(file);
    EXPECT_FALSE(shell::readWindowFile(file).has_value());
    for (const WindowPlacement& placement :
         {WindowPlacement{.size = {1500, 800}, .position = glm::ivec2{-1200, 30}, .maximized = true},
          WindowPlacement{.size = {640, 480}}}) {
        shell::writeWindowFile(file, placement);
        EXPECT_EQ(shell::readWindowFile(file), placement);
    }
    for (const std::string text : {"", "size 3 2", "size many", "size 99999999 800"}) {
        std::ofstream{file, std::ios::trunc} << text;
        EXPECT_FALSE(shell::readWindowFile(file).has_value()) << text;
    }
    std::filesystem::remove_all(file.parent_path());
}
