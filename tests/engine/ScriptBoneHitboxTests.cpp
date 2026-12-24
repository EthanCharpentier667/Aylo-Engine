/*
** EPITECH PROJECT, 2026
** aylo
** File description:
** ScriptBoneHitboxTests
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
        const auto result = host->run("hitbox-test", source);
        return result ? std::string{} : std::string{result.error().message()};
    }
};
}  // namespace

TEST(ScriptBoneHitbox, ARaycastAtTheHeadOfAWalkingCharacterHitsTheHeadBone) {
    ServerScripts server;
    server.assets.write("walker.animgraph", std::string_view{R"([state name="walk" clip="Walk" rootMotion=true]
)"});
    ASSERT_EQ(server.run(R"(
        engine.ecs.component("game.Runner", { fields = {} })
        local walker = engine.assets.animations("models/walker.glb")
        local graph = engine.assets.animgraph("walker.animgraph")
        probe.hits = 0
        probe.wrong = 0
        probe.over = 0
        engine.ecs.system("game.Spawn", {
            phase = "Startup",
            run = function(ctx)
                local runner = ctx.commands:spawn({
                    ["game.Runner"] = {},
                    ["aylo.Transform3D"] = {},
                    ["aylo.Animator"] = { skeleton = walker, graph = graph },
                })
                -- The head: the bar's top bone, 1 m up, a ball around its joint.
                ctx.commands:spawn({
                    ["aylo.BoneHitbox"] = { animator = runner, bone = engine.assetId("Tip") },
                    ["aylo.Transform3D"] = {},
                    ["aylo.Collider3D"] = { shape = "sphere", radius = 0.25, layer = 4, mask = 0 },
                    ["aylo.RigidBody"] = { type = "kinematic" },
                })
            end,
        })
        engine.ecs.system("game.Shoot", {
            phase = "Update",
            query = { read = { "aylo.Transform3D" }, with = { "game.Runner" } },
            components = { read = { "aylo.BoneHitbox" } },
            calls = { "aylo.physics.raycast3D" },
            run = function(ctx)
                for runner, transform in ctx.query do
                    -- Across the runner's path, at its head's height, where it is now.
                    local z = transform.position.z
                    local hit = engine.physics.raycast3D(ctx, vector.create(-5, 1, z), vector.create(1, 0, 0), 10, { mask = 4 })
                    if hit then
                        local hitbox = ctx:get(hit.entity, "aylo.BoneHitbox")
                        if hitbox and hitbox.animator == runner and hitbox.bone == engine.assetId("Tip") then
                            probe.hits += 1
                        else
                            probe.wrong += 1
                        end
                    end
                    if engine.physics.raycast3D(ctx, vector.create(-5, 2, z), vector.create(1, 0, 0), 10) then
                        probe.over += 1
                    end
                    probe.z = z
                end
            end,
        })
    )"),
              "");

    for (int frame = 0; frame < 100; ++frame) {
        server.app.runFrame();
    }

    // It ran two metres and more, and the ray found its head on the way.
    EXPECT_EQ(server.run("assert(probe.z > 2, tostring(probe.z))"), "");
    EXPECT_EQ(server.run("assert(probe.hits > 90 and probe.wrong == 0, probe.hits .. ' ' .. probe.wrong)"), "");
    EXPECT_EQ(server.run("assert(probe.over == 0, tostring(probe.over))"), "");
}
