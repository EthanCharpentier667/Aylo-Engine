/*
** EPITECH PROJECT, 2026
** aylo
** File description:
** ExampleGamesTests
*/

#include <gtest/gtest.h>

#include <algorithm>
#include <cstdint>
#include <filesystem>
#include <glm/ext/vector_float3.hpp>
#include <map>
#include <memory>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "aylo/ecs/app/App.hpp"
#include "aylo/ecs/app/AppExit.hpp"
#include "aylo/ecs/entity/Name.hpp"
#include "aylo/ecs/query/Query.hpp"
#include "aylo/ecs/resource/ResourceTraits.hpp"
#include "aylo/ecs/schedule/Phase.hpp"
#include "aylo/ecs/schedule/RunMode.hpp"
#include "aylo/ecs/system/EventWriter.hpp"
#include "aylo/ecs/system/ResourceParam.hpp"
#include "aylo/ecs/system/Side.hpp"
#include "aylo/ecs/time/Time.hpp"
#include "aylo/engine/Engine.hpp"
#include "aylo/engine/EngineConfig.hpp"
#include "plugins/transform/Transform.hpp"

namespace {
using aylo::plugins::transform::Transform3D;

/// @brief Where the named entities of a game are, by name.
using Poses = std::map<std::string, Transform3D>;

/// @brief Where to put entities of a game, by name.
using Places = std::vector<std::pair<std::string, glm::vec3>>;

/// @brief What a test does to a game, and what it sees of it.
struct Watch {
    Places moved;                  ///< Where to put some entities, once they are there.
    std::uint32_t ticks = 0;       ///< The fixed ticks to run.
    std::shared_ptr<Poses> poses;  ///< The poses after the last tick, read once the game has stopped.
};
AYLO_ECS_RESOURCE(Watch, "test.games.Watch");

/// Between the frames, so that no system of the game is concerned.
void watchGame(aylo::ecs::Query<const aylo::ecs::Name, Transform3D> named, aylo::ecs::ResMut<Watch> watch,
               aylo::ecs::Res<aylo::ecs::Time> time, aylo::ecs::EventWriter<aylo::ecs::AppExit> exit) {
    const bool last = time->tick >= watch->ticks;
    for (auto [entity, name, transform] : named) {
        const std::string called{name.value.view()};
        if (const auto to = std::ranges::find(watch->moved, called, &Places::value_type::first);
            to != watch->moved.end()) {
            transform->position = to->second;
            watch->moved.erase(to);
        }
        if (last) {
            watch->poses->insert_or_assign(called, transform.get());
        }
    }
    if (last) {
        exit.send(aylo::ecs::AppExit{});
    }
}

/// @brief Runs the server of a game of examples/games for some fixed ticks.
/// @param moved Where to put some of its entities at the start, by name.
/// @return The poses at the end.
Poses runServer(std::string_view game, std::uint32_t ticks, Places moved) {
    const auto poses = std::make_shared<Poses>();
    aylo::engine::EngineConfig config{.mode = aylo::ecs::RunMode::kServer,
                                      .game = std::filesystem::path{AYLO_EXAMPLE_GAMES} / game / "game",
                                      .args = {"--port", "0"},
                                      .debug = false};  // no hot reload, and nothing written in the game's folder
    config.setup = [&](aylo::engine::Engine& engine) {
        engine.app()
            .insertResource(Watch{.moved = std::move(moved), .ticks = ticks, .poses = poses})
            .addSystem(aylo::ecs::Phase::kPreUpdate, "test.Watch", watchGame)
            .setSide(aylo::ecs::Side::kBoth)
            .after("aylo.graphics.events");
    };
    aylo::engine::Engine engine{std::move(config)};
    EXPECT_EQ(engine.run(), 0);
    return *poses;
}
}  // namespace

TEST(ExampleGames, TheWorkshopHoldsTogetherAndItsGateOpensForACrate) {
    // Two seconds, a crate put on the plate.
    const Poses poses = runServer("workshop", 120, {{"ByThePlate", {2.2F, 0.3F, 1.7F}}});

    ASSERT_TRUE(poses.contains("Plank6") && poses.contains("Crate6") && poses.contains("Lift") &&
                poses.contains("Gate"));
    // The bridge hangs by its two ends, the crates stay stacked on the level, and the lift waits at the bottom.
    EXPECT_NEAR(poses.at("Plank1").position.y, 1.09F, 0.05F);
    EXPECT_NEAR(poses.at("Plank11").position.y, 1.09F, 0.05F);
    EXPECT_NEAR(poses.at("Plank6").position.y, 0.75F, 0.1F);
    EXPECT_NEAR(poses.at("Crate6").position.y, 1.125F, 0.02F);
    EXPECT_NEAR(poses.at("Lift").position.y, 0.09F, 0.02F);
    // The crate on the plate holds the gate open, against its limit.
    EXPECT_LT(poses.at("Gate").rotation.y, -0.7F);
}
