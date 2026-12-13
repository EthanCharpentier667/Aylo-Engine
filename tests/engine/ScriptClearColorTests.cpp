/*
** EPITECH PROJECT, 2026
** aylo
** File description:
** ScriptClearColorTests
*/

#include <gtest/gtest.h>

#include <chrono>
#include <memory>
#include <string>
#include <utility>

#include "FakeBackend.hpp"
#include "aylo/ecs/app/App.hpp"
#include "aylo/ecs/schedule/RunMode.hpp"
#include "aylo/ecs/time/TimePlugin.hpp"
#include "aylo/scripting/ScriptHost.hpp"
#include "plugins/graphics/GraphicsPlugin.hpp"
#include "plugins/input/InputPlugin.hpp"
#include "plugins/transform/TransformPlugin.hpp"

namespace {
/// @brief A client App with the graphics plugin over the fake backend, and a script host on it.
struct ClientScripts {
    std::shared_ptr<aylo::test::plugins::FakeBackendState> state =
        std::make_shared<aylo::test::plugins::FakeBackendState>();
    aylo::ecs::App app{aylo::ecs::RunMode::kClient};
    std::unique_ptr<aylo::scripting::ScriptHost> host;

    ClientScripts() {
        app.addPlugin(aylo::ecs::TimePlugin::manual(std::chrono::milliseconds{100}));
        app.addPlugin(aylo::plugins::transform::TransformPlugin{});
        app.addPlugin(aylo::plugins::input::InputPlugin{});
        app.addPlugin(aylo::plugins::graphics::GraphicsPlugin{aylo::test::plugins::makeFakeRegistry(state),
                                                              aylo::test::plugins::makeFakeSettings()});
        auto created = aylo::scripting::ScriptHost::create(app, {.isClient = true});
        EXPECT_TRUE(created) << (created ? "" : std::string{created.error().message()});
        host = std::move(*created);
    }

    /// @brief Runs a script and returns the message of its error, empty when it succeeded.
    [[nodiscard]] std::string run(const std::string& source) const {
        const auto result = host->run("clear-color-test", source);
        return result ? std::string{} : std::string{result.error().message()};
    }
};
}  // namespace

// The fading background of the manual (drawing-2d.md, "The background colour").
TEST(ScriptClearColor, AScriptChangesTheColourTheFrameIsClearedWith) {
    ClientScripts client;
    ASSERT_EQ(client.run(R"(
        engine.ecs.system("game.FadeBackground", {
            phase = "Update",
            side = "client",
            resources = { write = { "aylo.ClearColor" } },
            run = function(ctx)
                local clear = ctx.resources["aylo.ClearColor"]
                clear.value = { x = math.min(clear.value.x + 0.25, 1), y = 0, z = 0, w = 1 }
            end,
        })
    )"),
              "");

    client.app.runFrame();
    client.app.runFrame();
    // From the default 0.05, two frames of 0.25 each.
    EXPECT_NEAR(client.state->clearColor.x, 0.55F, 1e-5F);
    EXPECT_FLOAT_EQ(client.state->clearColor.y, 0.0F);
    EXPECT_FLOAT_EQ(client.state->clearColor.w, 1.0F);
}
