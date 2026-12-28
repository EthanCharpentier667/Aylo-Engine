/*
** EPITECH PROJECT, 2026
** aylo
** File description:
** TemplateGameTests
*/

#include <gtest/gtest.h>

#include <filesystem>
#include <format>
#include <random>
#include <string>
#include <system_error>

#include "aylo/ecs/query/QueryState.hpp"
#include "aylo/ecs/schedule/RunMode.hpp"
#include "aylo/ecs/world/World.hpp"
#include "aylo/engine/Engine.hpp"
#include "core/asset/AssetId.hpp"
#include "plugins/capsule/LoadedCapsule.hpp"
#include "plugins/graphics/Camera.hpp"

namespace {
namespace capsule = aylo::plugins::capsule;
using aylo::ecs::RunMode;
using aylo::engine::Engine;

/// @brief A copy of the game every new project starts from (examples/games/template), removed when the test ends.
class TemplateGameTest : public ::testing::Test {
  protected:
    void SetUp() override {
        std::filesystem::copy(std::filesystem::path{AYLO_TEST_GAMES} / "template" / "game", _game,
                              std::filesystem::copy_options::recursive);
    }

    void TearDown() override {
        std::error_code error;
        std::filesystem::remove_all(_game, error);
    }

    std::filesystem::path _game{std::filesystem::temp_directory_path() /
                                std::format("aylo_template_{:08x}", std::random_device{}())};
};
}  // namespace

TEST_F(TemplateGameTest, StartsOnASceneAPlayerCanSee) {
    Engine engine{{.mode = RunMode::kStandalone, .game = _game, .args = {"--headless"}, .debug = false}};
    EXPECT_EQ(engine.settings().getString("editor.scene", ""), "scenes/main.scene");
    testing::internal::CaptureStderr();
    for (int frame = 0; frame < 3; ++frame) {
        engine.app().runFrame();
    }
    const std::string log = testing::internal::GetCapturedStderr();
    EXPECT_EQ(log.find("failed"), std::string::npos) << log;

    aylo::ecs::World& world = engine.app().getWorld();
    const auto* loaded = world.getResources().get<capsule::LoadedCapsule>();
    ASSERT_NE(loaded, nullptr);
    EXPECT_EQ(loaded->capsule, aylo::core::asset::AssetId::fromPath("scenes/main.scene"));
    int cameras = 0;
    aylo::ecs::QueryState<const aylo::plugins::graphics::Camera3D> query{world.getComponents()};
    for ([[maybe_unused]] const auto& camera : query.iter(0)) {
        ++cameras;
    }
    EXPECT_EQ(cameras, 1);
}

TEST_F(TemplateGameTest, AServerRunsItWithoutTheBackendsOfAClient) {
    Engine engine{{.mode = RunMode::kServer, .game = _game, .args = {"--port", "0"}, .debug = false}};
    EXPECT_FALSE(engine.settings().has("renderer"));
    testing::internal::CaptureStderr();
    engine.app().runFrame();
    engine.app().runFrame();
    const std::string log = testing::internal::GetCapturedStderr();
    EXPECT_EQ(log.find("failed"), std::string::npos) << log;
    ASSERT_NE(engine.app().getWorld().getResources().get<capsule::LoadedCapsule>(), nullptr);
}
