/*
** EPITECH PROJECT, 2026
** aylo
** File description:
** ScriptCapsuleTests
*/

#include <gtest/gtest.h>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include "ScriptProbe.hpp"
#include "aylo/ecs/app/App.hpp"
#include "aylo/ecs/app/PluginRegistry.hpp"
#include "aylo/ecs/component/ComponentTraits.hpp"
#include "aylo/ecs/component/Components.hpp"
#include "aylo/ecs/entity/Entity.hpp"
#include "aylo/ecs/query/Query.hpp"
#include "aylo/ecs/query/QueryState.hpp"
#include "aylo/scripting/ScriptHost.hpp"
#include "core/asset/AssetId.hpp"
#include "plugins/capsule/Capsule.hpp"
#include "plugins/capsule/CapsulePlugin.hpp"
#include "plugins/capsule/Capsules.hpp"
#include "plugins/capsule/LoadedCapsule.hpp"
#include "plugins/capsule/format/CapsuleText.hpp"

namespace aylo::test::script_capsule {
struct Health {
    std::int32_t value;
};
AYLO_ECS_COMPONENT(Health, "test.scriptcapsule.Health", value);

struct Armor {
    std::int32_t value{0};
    std::int32_t extra{0};
};
AYLO_ECS_COMPONENT(Armor, "test.scriptcapsule.Armor", value, extra);
}  // namespace aylo::test::script_capsule

namespace capsule = aylo::plugins::capsule;
namespace sc = aylo::test::script_capsule;

namespace {
/// @brief A standalone App with the capsule plugin, "actors/bydo.actor" (Health 3, a "Gun" child), "scenes/one.scene"
/// and "scenes/two.scene" (a bydo each), and a script host on it.
struct ScriptApp {
    aylo::ecs::App app;
    std::unique_ptr<aylo::scripting::ScriptHost> host;

    ScriptApp() {
        app.addPlugin(capsule::CapsulePlugin{});
        static_cast<void>(app.getWorld().getComponents().registerType<sc::Health>());
        static_cast<void>(app.getWorld().getComponents().registerType<sc::Armor>());
        auto& capsules = *app.getWorld().getResources().getMut<capsule::Capsules>();
        capsule::Capsule bydo{"actors/bydo.actor"};
        bydo.editNode(0).values.set(app.getWorld().getComponents(), sc::Health{.value = 3});
        bydo.editNode(0).values.set(app.getWorld().getComponents(), sc::Armor{.value = 1, .extra = 2});
        static_cast<void>(bydo.addNode("Gun", 0));
        capsules.define(std::move(bydo));
        for (const char* path : {"scenes/one.scene", "scenes/two.scene"}) {
            capsule::Capsule level{path};
            level.editNode(level.addNode("Bydo", 0)).instance = capsule::CapsuleRef{
                .id = capsule::CapsuleId::fromPath("actors/bydo.actor"), .path = "actors/bydo.actor"};
            capsules.define(std::move(level));
        }
        app.getPluginRegistry().addScriptForms("test.Probe", aylo::tests::kProbeForms);
        auto created = aylo::scripting::ScriptHost::create(app, {});
        EXPECT_TRUE(created) << (created ? "" : std::string{created.error().message()});
        host = std::move(*created);
    }

    /// @brief Runs a script and returns the message of its error, empty when it succeeded.
    [[nodiscard]] std::string run(const std::string& source) const {
        const auto result = host->run("capsule-test", source);
        return result ? std::string{} : std::string{result.error().message()};
    }
};
}  // namespace

TEST(ScriptCapsule, ASystemSpawnsLoadsAndReloadsCapsules) {
    ScriptApp script;
    ASSERT_EQ(script.run(R"(
        frame = 0
        engine.ecs.system("game.Levels", {
            phase = "Update",
            query = {},
            calls = { "aylo.capsule.spawn", "aylo.capsule.load", "aylo.capsule.reload" },
            run = function(ctx)
                frame += 1
                if frame == 1 then
                    bydo = ctx.call("aylo.capsule.spawn", { capsule = "actors/bydo.actor" })
                    ctx.commands:add(bydo, "test.scriptcapsule.Health", { value = 10 })   -- over the capsule's
                    probe.first = ctx.call("aylo.capsule.load", { capsule = "scenes/one.scene" })
                elseif frame == 2 then
                    probe.second = ctx.call("aylo.capsule.load", { capsule = "scenes/two.scene" })
                elseif frame == 3 then
                    probe.reloaded = ctx.call("aylo.capsule.reload", { root = bydo })
                end
            end,
        })
    )"),
              "");
    aylo::ecs::World& world = script.app.getWorld();
    script.app.runFrame();
    EXPECT_EQ(world.getEntityCount(), 5U);  // the bydo and its gun, the first level, its bydo and gun
    script.app.runFrame();
    EXPECT_EQ(world.getEntityCount(), 5U);  // the first level replaced by the second
    script.app.runFrame();
    EXPECT_EQ(script.run("assert(probe.reloaded == true)"), "");

    const auto* loaded = world.getResources().get<capsule::LoadedCapsule>();
    ASSERT_NE(loaded, nullptr);
    EXPECT_EQ(loaded->capsule, aylo::core::asset::AssetId::fromPath("scenes/two.scene"));
    EXPECT_EQ(script.run("assert(probe.first ~= probe.second)"), "");
}

TEST(ScriptCapsule, AnOverrideAddedAfterTheSpawnReplacesTheCapsulesValue) {
    ScriptApp script;
    ASSERT_EQ(script.run(R"(
        engine.ecs.system("game.Spawn", {
            phase = "Update",
            query = {},
            calls = { "aylo.capsule.spawn" },
            run = function(ctx)
                if bydo then return end
                bydo = ctx.call("aylo.capsule.spawn", { capsule = "actors/bydo.actor" })
                ctx.commands:add(bydo, "test.scriptcapsule.Health", { value = 10 })
            end,
        })
    )"),
              "");
    script.app.runFrame();
    aylo::ecs::World& world = script.app.getWorld();
    std::vector<std::int32_t> health;
    const aylo::ecs::QueryState<const sc::Health> state{world.getComponents()};
    aylo::ecs::Query<const sc::Health> query{state, 0};
    for (auto [entity, value] : query) {
        health.push_back(value.value);
    }
    EXPECT_EQ(health, (std::vector<std::int32_t>{10}));  // the bydo's root, its Health replaced by the script
    EXPECT_EQ(world.getEntityCount(), 2U);
}

TEST(ScriptCapsule, ACallOnAnUnknownCapsuleFailsNamingIt) {
    ScriptApp script;
    const std::string error = script.run(R"(engine.call("aylo.capsule.spawn", { capsule = "actors/nothing.actor" }))");
    EXPECT_TRUE(error.contains("aylo.capsule.spawn")) << error;
    EXPECT_TRUE(error.contains("No capsule has the id")) << error;
}

TEST(ScriptCapsule, TheFormsSpawnLoadAndReloadInOneCallEach) {
    ScriptApp script;
    ASSERT_EQ(script.run(R"(
        frame = 0
        engine.ecs.system("game.Levels", {
            phase = "Update",
            query = {},
            calls = { "aylo.capsule.spawn", "aylo.capsule.load", "aylo.capsule.reload" },
            run = function(ctx)
                frame += 1
                if frame == 1 then
                    probe.bydo = engine.capsule.spawn(ctx, "actors/bydo.actor", {
                        ["test.scriptcapsule.Armor"] = { extra = 9 },   -- the capsule's value stays
                    })
                    probe.level = engine.capsule.load(ctx, "scenes/one.scene")
                elseif frame == 2 then
                    probe.reloaded = engine.capsule.reload(ctx, probe.bydo)
                    probe.notARoot = engine.capsule.reload(ctx, ctx.commands:spawn())
                end
            end,
        })
    )"),
              "");
    aylo::ecs::World& world = script.app.getWorld();
    script.app.runFrame();
    EXPECT_EQ(world.getEntityCount(), 5U);  // the bydo and its gun, the level, its bydo and gun
    std::vector<std::pair<std::int32_t, std::int32_t>> armors;
    const aylo::ecs::QueryState<const sc::Armor> state{world.getComponents()};
    aylo::ecs::Query<const sc::Armor> query{state, 0};
    for (auto [entity, armor] : query) {
        armors.emplace_back(armor.value, armor.extra);
    }
    std::ranges::sort(armors);
    EXPECT_EQ(armors,
              (std::vector<std::pair<std::int32_t, std::int32_t>>{{1, 2}, {1, 9}}));  // level's bydo, patched one
    EXPECT_EQ(world.getResources().get<capsule::LoadedCapsule>()->capsule,
              aylo::core::asset::AssetId::fromPath("scenes/one.scene"));
    EXPECT_EQ(script.run("assert(probe.level ~= nil and probe.bydo ~= nil)"), "");

    script.app.runFrame();
    EXPECT_EQ(script.run("assert(probe.reloaded == true and probe.notARoot == false)"), "");
}

TEST(ScriptCapsule, TheFormsCheckWhatTheyAreGiven) {
    ScriptApp script;
    ASSERT_EQ(script.run(R"(
        probe.errors = {}
        local function try(...)
            local done, message = pcall(...)
            table.insert(probe.errors, done and "" or tostring(message))
        end
        engine.ecs.system("game.Mistakes", {
            phase = "Update",
            query = {},
            calls = { "aylo.capsule.spawn" },
            run = function(ctx)
                if #probe.errors > 0 then return end
                try(engine.capsule.spawn, "actors/bydo.actor")
                try(engine.capsule.spawn, ctx, 42)
                try(engine.capsule.spawn, ctx, "actors/bydo.actor", { ["test.scriptcapsule.Armor"] = 3 })
                try(engine.capsule.spawn, ctx, "actors/nothing.actor")
                try(engine.capsule.load, ctx, "scenes/nothing.scene") -- not in `calls`: found, then refused
                try(engine.capsule.spawn, ctx, "actors/bydo.actor", { ["test.scriptcapsule.Armor"] = { extar = 1 } })
                try(engine.capsule.spawn, ctx, "actors/bydo.actor", {}, "more")
            end,
        })
    )"),
              "");
    script.app.runFrame();
    const std::vector<std::string> expected{
        "engine.capsule.spawn: expected the system's ctx (or a Behaviour's self) first",
        "engine.capsule.spawn: expected the capsule's path second",
        "engine.capsule.spawn: overrides: 'test.scriptcapsule.Armor' must be a table of fields",
        "engine.capsule.spawn: ",  // the call's own error follows
        "engine.capsule.load: ",
        "engine.capsule.spawn: overrides: ",
        "engine.capsule.spawn: expected at most 3 argument(s), got 4",
    };
    for (std::size_t index = 0; index < expected.size(); ++index) {
        const std::string lua = "local text = probe.errors[" + std::to_string(index + 1) +
                                "]; assert(string.find(text, \"" + expected[index] + "\", 1, true), text)";
        EXPECT_EQ(script.run(lua), "") << expected[index];
    }
    EXPECT_EQ(script.run(R"(assert(string.find(probe.errors[4], "No capsule has the id", 1, true), probe.errors[4]))"),
              "");
    EXPECT_EQ(script.run(R"(assert(string.find(probe.errors[6], "extar", 1, true), probe.errors[6]))"), "");
}

TEST(ScriptCapsule, ABehaviourSpawnsACapsuleWithItsSelf) {
    ScriptApp script;
    ASSERT_EQ(script.run(R"(
        local Spawner = engine.behaviour("game.Spawner", { fields = { spawned = "bool" } })
        function Spawner:onStart()
            engine.capsule.spawn(self, "actors/bydo.actor", { ["test.scriptcapsule.Armor"] = { extra = 7 } })
            self.spawned = true
        end
        engine.ecs.system("game.Begin", {
            phase = "Update",
            run = function(ctx)
                if not probe.begun then
                    probe.begun = true
                    ctx.commands:spawn({ ["game.Spawner"] = {} })
                end
            end,
        })
    )"),
              "");
    testing::internal::CaptureStderr();
    script.app.runFrame();  // the spawner
    script.app.runFrame();  // its onStart spawns the bydo
    EXPECT_EQ(testing::internal::GetCapturedStderr(), "");
    std::vector<std::int32_t> extras;
    const aylo::ecs::QueryState<const sc::Armor> state{script.app.getWorld().getComponents()};
    aylo::ecs::Query<const sc::Armor> query{state, 0};
    for (auto [entity, armor] : query) {
        extras.push_back(armor.extra);
    }
    EXPECT_EQ(extras, std::vector<std::int32_t>{7});
}

TEST(ScriptCapsule, ABehavioursEntityFieldGetsTheNodeItsCapsuleNames) {
    ScriptApp script;
    ASSERT_EQ(script.run(R"(
        local Door = engine.behaviour("game.Door", { fields = { switch = "entity" } })
        function Door:onStart()
            probe.switch = self.switch
        end
        engine.ecs.component("game.Switch", { fields = {} })
    )"),
              "");
    // A capsule file naming the Switch node, which comes after the root.
    auto& capsules = *script.app.getWorld().getResources().getMut<capsule::Capsules>();
    capsules.define(capsule::format::readCapsule("actors/door.actor", R"([capsule format=1]
[node path="."]
game.Door = { switch = "Frame/Switch" }
[node path="Frame"]
[node path="Frame/Switch"]
game.Switch = {})",
                                                 script.app.getWorld().getComponents(), capsules));
    ASSERT_EQ(script.run(R"(
        engine.ecs.system("game.Open", {
            phase = "Update",
            query = { with = { "game.Switch" } },
            calls = { "aylo.capsule.spawn" },
            run = function(ctx)
                if not probe.spawned then
                    probe.spawned = true
                    ctx.call("aylo.capsule.spawn", { capsule = "actors/door.actor" })
                end
                for entity in ctx.query do
                    probe.named = entity
                end
            end,
        })
    )"),
              "");
    script.app.runFrame();  // the door is spawned
    script.app.runFrame();  // its onStart reads its switch
    script.app.runFrame();
    EXPECT_EQ(script.run("assert(probe.named ~= nil and probe.switch == probe.named, tostring(probe.switch))"), "");
}

TEST(ScriptCapsule, ACapsuleGivesTheListsOfAScriptComponent) {
    ScriptApp script;
    ASSERT_EQ(script.run(R"(
        engine.ecs.component("game.Patrol", { fields = { waypoints = { "vec2" }, doors = { "entity" } } })
    )"),
              "");
    auto& capsules = *script.app.getWorld().getResources().getMut<capsule::Capsules>();
    const std::string text = R"([node path="."]
game.Patrol = { waypoints = [(1, 2), (3, 4)], doors = ["Door"] }

[node path="Door"]
)";
    capsule::Capsule guard =
        capsule::format::readCapsule("actors/guard.actor", text, script.app.getWorld().getComponents(), capsules);
    const std::string written = capsule::format::writeCapsule(guard, script.app.getWorld().getComponents(), capsules);
    capsules.define(std::move(guard));
    ASSERT_EQ(script.run(R"(
        engine.ecs.system("game.SpawnGuard", {
            phase = "Startup",
            calls = { "aylo.capsule.spawn" },
            run = function(ctx) ctx.call("aylo.capsule.spawn", { capsule = "actors/guard.actor" }) end,
        })
        engine.ecs.system("game.ReadGuard", {
            phase = "Update",
            query = { read = { "game.Patrol" } },
            run = function(ctx)
                for entity, patrol in ctx.query do
                    probe.second = patrol.waypoints[2]
                    probe.door = patrol.doors[1]
                    probe.guard = entity
                end
            end,
        })
    )"),
              "");

    script.app.runFrame();

    EXPECT_EQ(script.run("assert(probe.second.x == 3 and probe.second.y == 4)"), "");
    EXPECT_EQ(script.run("assert(probe.door ~= nil and probe.door ~= probe.guard)"), "");
    EXPECT_TRUE(written.contains("waypoints = [(1, 2), (3, 4)]")) << written;
    EXPECT_TRUE(written.contains(R"(doors = ["Door"])")) << written;
}
