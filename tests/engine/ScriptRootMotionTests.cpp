/*
** EPITECH PROJECT, 2026
** aylo
** File description:
** ScriptRootMotionTests
*/

#include <gtest/gtest.h>

#include <chrono>
#include <memory>
#include <string>
#include <string_view>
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
/// forms of the plugin libraries, and an assets folder holding the walking model.
struct ServerScripts {
    aylo::engine::plugin::PluginLoader loader;
    aylo::test::plugins::AssetsFolder assets;
    aylo::ecs::App app{aylo::ecs::RunMode::kServer};
    std::unique_ptr<aylo::scripting::ScriptHost> host;

    ServerScripts() {
        assets.write("models/walker.glb", aylo::test::plugins::bytesOf(aylo::test::plugins::kRootWalkGlb));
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
        const auto result = host->run("root-motion-test", source);
        return result ? std::string{} : std::string{result.error().message()};
    }
};
}  // namespace

TEST(ScriptRootMotion, AnAttackMovesTheCharacterForwardAndStopsAtAWall) {
    ServerScripts server;
    server.assets.write("walker.animgraph", std::string_view{R"([state name="attack" clip="Walk" rootMotion=true]
)"});
    ASSERT_EQ(server.run(R"(
        engine.ecs.component("game.Fighter", { fields = {} })
        local walker = engine.assets.animations("models/walker.glb")
        local graph = engine.assets.animgraph("walker.animgraph")
        probe.walked = 0
        engine.ecs.system("game.Spawn", {
            phase = "Startup",
            run = function(ctx)
                ctx.commands:spawn({
                    ["aylo.Transform3D"] = { position = vector.create(0, -0.5, 0) },
                    ["aylo.Collider3D"] = { shape = "box", size = vector.create(20, 1, 20) },
                })
                ctx.commands:spawn({
                    ["aylo.Transform3D"] = { position = vector.create(0, 2, 4) },
                    ["aylo.Collider3D"] = { shape = "box", size = vector.create(20, 4, 1) },
                })
                ctx.commands:spawn({
                    ["game.Fighter"] = {},
                    ["aylo.Transform3D"] = { position = vector.create(0, 1, 0) },
                    ["aylo.Collider3D"] = { shape = "capsule", radius = 0.3, halfHeight = 0.6 },
                    ["aylo.RigidBody"] = { type = "kinematic" },
                    ["aylo.Animator"] = { skeleton = walker, graph = graph, applyRootMotion = false },
                })
            end,
        })
        engine.ecs.system("game.Lunge", {
            phase = "Update",
            query = { read = { "aylo.RootMotion" }, write = { "aylo.Transform3D" }, with = { "game.Fighter" } },
            calls = { "aylo.physics.moveAndSlide3D" },
            run = function(ctx)
                for entity, motion, transform in ctx.query do
                    probe.walked += motion.translation.z
                    local quat = engine.math.quat
                    local delta = quat.rotate(transform.rotation, motion.translation)
                    local moved = engine.physics.moveAndSlide3D(ctx, entity, transform.position, delta)
                    transform.position = moved.position
                    transform.rotation = quat.normalize(quat.multiply(transform.rotation, quat.fromEuler(0, motion.yaw, 0)))
                    probe.z = transform.position.z
                end
            end,
        })
    )"),
              "");

    // Three seconds of a walk of 2 m a second, looping: 6 m asked for, the wall's face at z = 3.5.
    for (int frame = 0; frame < 150; ++frame) {
        server.app.runFrame();
    }

    EXPECT_EQ(server.run("assert(probe.walked > 5, tostring(probe.walked))"), "");
    // Stopped a skin and the capsule's radius before the face.
    EXPECT_EQ(server.run("assert(math.abs(probe.z - 3.18) < 0.05, tostring(probe.z))"), "");
}
