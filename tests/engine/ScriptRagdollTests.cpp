/*
** EPITECH PROJECT, 2026
** aylo
** File description:
** ScriptRagdollTests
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
#include "plugins/ragdoll/RagdollPlugin.hpp"
#include "plugins/transform/TransformPlugin.hpp"

namespace {
constexpr int kTickRate = 50;  ///< Frames in a second, one tick each.

/// @brief A server App with the animation, physics and ragdoll plugins, a script host with the setup forms of the
/// plugin libraries, and an assets folder holding the leg model and its graph.
struct ServerScripts {
    aylo::engine::plugin::PluginLoader loader;
    aylo::test::plugins::AssetsFolder assets;
    aylo::ecs::App app{aylo::ecs::RunMode::kServer};
    std::unique_ptr<aylo::scripting::ScriptHost> host;

    ServerScripts() {
        assets.write("models/leg.glb", aylo::test::plugins::bytesOf(aylo::test::plugins::kLegGlb));
        assets.write("leg.animgraph", std::string_view{R"([state name="stand"]
[ragdoll]
body = { bone="Hip", radius=0.05, mass=8 }
body = { bone="Knee", radius=0.05, joint="hinge", min=-10, max=120 }
body = { bone="Foot", radius=0.04, mass=1, swing=30, twist=10 }
)"});
        app.insertResource(aylo::plugins::AssetDirectory{.path = assets.root()});
        app.addPlugin(
            aylo::ecs::TimePlugin::manual(std::chrono::milliseconds{20}, aylo::ecs::FixedTimestep{kTickRate, 1}));
        app.addPlugin(aylo::plugins::transform::TransformPlugin{});
        app.addPlugin(aylo::plugins::animation::AnimationPlugin{});
        app.addPlugin(aylo::plugins::physics::PhysicsPlugin{
            aylo::plugins::physics::PhysicsSettings{.gravity3D = {0.0F, -9.81F, 0.0F},
                                                    .maxBodies = 32,
                                                    .maxBodyPairs = 128,
                                                    .maxContactConstraints = 128,
                                                    .tempAllocatorBytes = 4 * 1024 * 1024}});
        app.addPlugin(aylo::plugins::ragdoll::RagdollPlugin{});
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
        const auto result = host->run("ragdoll-test", source);
        return result ? std::string{} : std::string{result.error().message()};
    }

    void frames(int count) {
        for (int frame = 0; frame < count; ++frame) {
            app.runFrame();
        }
    }
};
}  // namespace

TEST(ScriptRagdoll, ACharacterDiesIsPushedAndGetsUp) {
    ServerScripts server;
    ASSERT_EQ(server.run(R"(
        engine.ecs.component("game.Hero", { fields = {} })
        local model = engine.assets.animations("models/leg.glb")
        local graph = engine.assets.animgraph("leg.animgraph")
        probe.want = "stand"
        engine.ecs.system("game.Spawn", {
            phase = "Startup",
            run = function(ctx)
                ctx.commands:spawn({
                    ["aylo.Transform3D"] = { position = vector.create(0, -0.5, 0) },
                    ["aylo.Collider3D"] = { size = vector.create(100, 1, 100) },
                })
                ctx.commands:spawn({
                    ["game.Hero"] = {},
                    ["aylo.Transform3D"] = {},
                    ["aylo.Animator"] = { skeleton = model, graph = graph },
                    ["aylo.Ragdoll"] = {},
                })
            end,
        })
        engine.ecs.system("game.Die", {
            phase = "Update",
            query = { read = { "aylo.Ragdoll" }, with = { "game.Hero" } },
            run = function(ctx)
                for hero, ragdoll in ctx.query do
                    if probe.want == "fall" and not ragdoll.active then
                        ctx.commands:patch(hero, "aylo.Ragdoll", { active = true, velocity = vector.create(0, 0, 1) })
                    elseif probe.want == "stand" and ragdoll.active then
                        ctx.commands:patch(hero, "aylo.Ragdoll", { active = false, blend = 0.5 })
                    end
                end
            end,
        })
        engine.ecs.system("game.Push", {
            phase = "FixedUpdate",
            query = { read = { "aylo.RagdollPart", "aylo.Transform3D" } },
            calls = { "aylo.physics.applyImpulse3D" },
            after = { "aylo.Physics.SyncBodies" },
            before = { "aylo.Physics.SyncToPhysics" },
            run = function(ctx)
                probe.parts = 0
                for part, body, transform in ctx.query do
                    probe.parts += 1
                    if body.bone == engine.assetId("Hip") then
                        probe.hip = transform.position
                        if probe.push then
                            probe.push = false
                            engine.physics.applyImpulse3D(ctx, part, vector.create(40, 0, 0))
                        end
                    end
                end
            end,
        })
        engine.ecs.system("game.Watch", {
            phase = "Update",
            query = { read = { "aylo.Transform3D" }, with = { "game.Hero" } },
            run = function(ctx)
                for _, transform in ctx.query do
                    probe.at = transform.position
                end
            end,
        })
    )"),
              "");
    server.frames(5);
    ASSERT_EQ(server.run("assert(probe.parts == 0, 'it stands')"), "");

    ASSERT_EQ(server.run("probe.want = 'fall'"), "");
    server.frames(kTickRate);
    EXPECT_EQ(server.run("assert(probe.parts == 3, tostring(probe.parts))"), "");
    EXPECT_EQ(server.run("assert(probe.hip.y < 0.6, tostring(probe.hip.y))"), "");

    ASSERT_EQ(server.run("probe.before = probe.hip.x; probe.push = true"), "");
    server.frames(kTickRate);
    EXPECT_EQ(server.run("assert(probe.hip.x > probe.before + 0.2, tostring(probe.hip.x))"), "");

    ASSERT_EQ(server.run("probe.want = 'stand'"), "");
    server.frames(3);
    EXPECT_EQ(server.run("assert(probe.parts == 0, tostring(probe.parts))"), "");
    EXPECT_EQ(server.run("assert(probe.at.x > 0.2 and math.abs(probe.at.y) < 0.05, tostring(probe.at))"), "");
}
