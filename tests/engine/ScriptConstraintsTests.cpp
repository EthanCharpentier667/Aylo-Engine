/*
** EPITECH PROJECT, 2026
** aylo
** File description:
** ScriptConstraintsTests
*/

#include <gtest/gtest.h>

#include <chrono>
#include <memory>
#include <string>
#include <utility>

#include "ScriptProbe.hpp"
#include "SkinnedModels.hpp"
#include "TestModels.hpp"
#include "aylo/ecs/app/App.hpp"
#include "aylo/ecs/app/PluginEntry.hpp"
#include "aylo/ecs/schedule/RunMode.hpp"
#include "aylo/ecs/time/FixedTimestep.hpp"
#include "aylo/ecs/time/TimePlugin.hpp"
#include "aylo/engine/Engine.hpp"
#include "aylo/engine/plugin/PluginLoader.hpp"
#include "aylo/replication/ReplicationPlugin.hpp"
#include "aylo/scripting/ScriptHost.hpp"
#include "core/library/LibraryEntry.hpp"
#include "core/system/ExecutablePath.hpp"
#include "plugins/AssetDirectory.hpp"
#include "plugins/animation/AnimationPlugin.hpp"
#include "plugins/physics/PhysicsPlugin.hpp"
#include "plugins/physics/PhysicsSettings.hpp"
#include "plugins/transform/TransformPlugin.hpp"

namespace {
/// @brief A server App with the animation and physics plugins, one fixed step a frame, a script host with the setup
/// forms of the plugin libraries, and an assets folder holding the leg model.
struct ServerScripts {
    aylo::engine::plugin::PluginLoader loader;
    aylo::test::plugins::AssetsFolder assets;
    aylo::ecs::App app{aylo::ecs::RunMode::kServer};
    std::unique_ptr<aylo::scripting::ScriptHost> host;

    ServerScripts() {
        assets.write("models/leg.glb", aylo::test::plugins::bytesOf(aylo::test::plugins::kLegGlb));
        app.insertResource(aylo::plugins::AssetDirectory{.path = assets.root()});
        app.addPlugin(aylo::ecs::TimePlugin::manual(std::chrono::milliseconds{20}, aylo::ecs::FixedTimestep{50, 1}));
        app.addPlugin(aylo::plugins::transform::TransformPlugin{});
        app.addPlugin(aylo::plugins::animation::AnimationPlugin{});
        app.addPlugin(aylo::plugins::physics::PhysicsPlugin{aylo::plugins::physics::PhysicsSettings{
            .gravity = {0.0F, 0.0F},
            .maxBodies = 16,
            .maxBodyPairs = 16,
            .maxContactConstraints = 16,
            .tempAllocatorBytes = 1024 * 1024,
        }});
        app.addPlugin(aylo::replication::ReplicationPlugin{});
        loader.load(aylo::core::system::getExecutableDirectory() / aylo::engine::Engine::kPluginsDirectory);
        aylo::core::library::LibraryRegistrar registrar;
        registrar.provide(aylo::ecs::kPluginRegistryService, app.getPluginRegistry());
        loader.registerInto(registrar);
        app.getPluginRegistry().addScriptForms("test.Probe", aylo::tests::kProbeForms);
        auto created = aylo::scripting::ScriptHost::create(app, {.isServer = true});
        EXPECT_TRUE(created) << (created ? "" : std::string{created.error().message()});
        host = std::move(*created);
    }

    /// @brief Runs a script and returns the message of its error, empty when it succeeded.
    [[nodiscard]] std::string run(const std::string& source) const {
        const auto result = host->run("constraints-test", source);
        return result ? std::string{} : std::string{result.error().message()};
    }
};
}  // namespace

TEST(ScriptConstraints, AFootStaysOnASlopeWithATargetFromARaycast) {
    ServerScripts server;
    ASSERT_EQ(server.run(R"(
        engine.ecs.component("game.Hiker", { fields = {} })
        local leg = engine.assets.animations("models/leg.glb")
        probe.frames = 0
        engine.ecs.system("game.Spawn", {
            phase = "Startup",
            run = function(ctx)
                -- A slope of 20 degrees, rising toward +x.
                ctx.commands:spawn({
                    ["aylo.Transform3D"] = {
                        position = vector.create(0, -0.5, 0),
                        rotation = engine.math.quat.fromEuler(0, 0, math.rad(20)),
                    },
                    ["aylo.Collider3D"] = { shape = "box", size = vector.create(20, 1, 20) },
                })
                ctx.commands:spawn({
                    ["game.Hiker"] = {},
                    ["aylo.Transform3D"] = { position = vector.create(1, 0.2, 0) },
                    ["aylo.Animator"] = { skeleton = leg, exposedBones = { "Foot" } },
                })
            end,
        })
        engine.ecs.system("game.PlantFoot", {
            phase = "Update",
            query = { read = { "aylo.Transform3D" }, with = { "game.Hiker" } },
            components = { read = { "aylo.GlobalTransform3D" }, write = { "aylo.TwoBoneIK" } },
            calls = { "aylo.animation.bone", "aylo.physics.raycast3D" },
            run = function(ctx)
                for entity, transform in ctx.query do
                    local foot = engine.animation.bone(ctx, entity, "Foot")
                    -- Straight down from above where the animation puts the foot (at the model's origin).
                    local hit = engine.physics.raycast3D(ctx, transform.position + vector.create(0, 2, 0),
                        vector.create(0, -1, 0), 10)
                    if foot and hit then
                        local ik = ctx:get(foot, "aylo.TwoBoneIK")
                        if ik then
                            ik.target = hit.point
                        else
                            ctx.commands:add(foot, "aylo.TwoBoneIK", { target = hit.point })
                        end
                        local placed = ctx:get(foot, "aylo.GlobalTransform3D")
                        probe.frames += 1
                        probe.hit = hit.point
                        probe.foot = placed.position
                    end
                end
            end,
        })
    )"),
              "");

    for (int frame = 0; frame < 20; ++frame) {
        server.app.runFrame();
    }

    EXPECT_EQ(server.run("assert(probe.frames > 10, tostring(probe.frames))"), "");
    // The slope's top at x = 1, above the ground the animation stands on.
    EXPECT_EQ(server.run("assert(probe.hit.y > 0.2 and probe.hit.y < 0.4, tostring(probe.hit))"), "");
    // The foot on it, not in it where the animation puts it (y = 0.2).
    EXPECT_EQ(server.run("assert(vector.magnitude(probe.foot - probe.hit) < 0.01, tostring(probe.foot))"), "");
}
