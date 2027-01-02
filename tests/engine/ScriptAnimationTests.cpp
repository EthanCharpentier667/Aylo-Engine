/*
** EPITECH PROJECT, 2026
** aylo
** File description:
** ScriptAnimationTests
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
#include "aylo/ecs/query/QueryState.hpp"
#include "aylo/ecs/schedule/RunMode.hpp"
#include "aylo/ecs/time/TimePlugin.hpp"
#include "aylo/scripting/ScriptHost.hpp"
#include "core/asset/AssetId.hpp"
#include "plugins/AssetDirectory.hpp"
#include "plugins/animation/AnimationPlugin.hpp"
#include "plugins/animation/Animator.hpp"
#include "plugins/transform/TransformPlugin.hpp"

namespace {
/// @brief A server App with the AnimationPlugin and no renderer, a script host on it, and an assets folder holding the
/// skinned bar (glTF and FBX) and a file that is not a model.
struct ServerScripts {
    aylo::test::plugins::AssetsFolder assets;
    aylo::ecs::App app{aylo::ecs::RunMode::kServer};
    std::unique_ptr<aylo::scripting::ScriptHost> host;

    ServerScripts() {
        assets.write("models/bar.glb", aylo::test::plugins::bytesOf(aylo::test::plugins::kSkinnedBarGlb));
        assets.write("models/bend.fbx", aylo::test::plugins::bytesOf(aylo::test::plugins::kBendOnlyFbx));
        assets.write("models/broken.glb", std::string_view{"not a model"});
        app.insertResource(aylo::plugins::AssetDirectory{.path = assets.root()});
        app.getPluginRegistry().addScriptForms("test.Probe", aylo::tests::kProbeForms);
        app.addPlugin(aylo::plugins::transform::TransformPlugin{});
        app.addPlugin(aylo::plugins::animation::AnimationPlugin{});
        auto created = aylo::scripting::ScriptHost::create(app, {.isServer = true});
        EXPECT_TRUE(created) << (created ? "" : std::string{created.error().message()});
        host = std::move(*created);
    }

    /// @brief Runs a script and returns the message of its error, empty when it succeeded.
    [[nodiscard]] std::string run(const std::string& source) const {
        const auto result = host->run("animation-test", source);
        return result ? std::string{} : std::string{result.error().message()};
    }
};
}  // namespace

TEST(ScriptAnimation, AServerScriptListsTheClipsOfAModel) {
    ServerScripts server;
    ASSERT_EQ(server.run(R"(
        local bar = engine.assets.animations("models/bar.glb")
        assert(bar == engine.assetId("models/bar.glb"))
        local bend = engine.assets.animations("models/bend.fbx")
        engine.ecs.system("test.ListClips", {
            phase = "Startup",
            side = "server",
            calls = { "aylo.animation.clips" },
            run = function(ctx)
                probe.glb = engine.animation.clips(ctx, bar)
                probe.fbx = engine.animation.clips(ctx, bend)
            end,
        })
    )"),
              "");
    server.app.runFrame();
    EXPECT_EQ(server.run(R"(
        assert(#probe.glb == 1 and probe.glb[1] == "Bend", tostring(probe.glb[1]))
        assert(#probe.fbx == 1 and string.find(probe.fbx[1], "Bend") ~= nil, tostring(probe.fbx[1]))
    )"),
              "");
}

TEST(ScriptAnimation, AFileThatCannotBeReadFailsTheCallNamingIt) {
    ServerScripts server;
    ASSERT_EQ(server.run(R"(
        local broken = engine.assets.animations("models/broken.glb")
        engine.ecs.system("test.ListBroken", {
            phase = "Startup",
            run = function(ctx)
                local ok, message = pcall(engine.animation.clips, ctx, broken)
                probe.ok = ok
                probe.message = message
            end,
        })
    )"),
              "");
    server.app.runFrame();
    EXPECT_EQ(server.run(R"(
        assert(probe.ok == false)
        assert(string.find(probe.message, "engine.animation.clips: ", 1, true) == 1, probe.message)
        assert(string.find(probe.message, "models/broken.glb", 1, true) ~= nil, probe.message)
    )"),
              "");
}

TEST(ScriptAnimation, TheFormsNameTheirMistakes) {
    ServerScripts server;
    EXPECT_NE(
        server.run("engine.assets.animations(42)").find("engine.assets.animations: expected the file's path first"),
        std::string::npos);
    EXPECT_NE(server.run("engine.animation.clips(nil, nil)").find("engine.animation.clips: expected the system's ctx"),
              std::string::npos);
}

TEST(ScriptAnimation, AScriptPlaysCrossfadesAndStopsAnAnimator) {
    ServerScripts server;
    ASSERT_EQ(server.run(R"(
        local bar = engine.assets.animations("models/bar.glb")
        local bend = engine.assets.animations("models/bend.fbx")
        probe.frame = 0
        engine.ecs.system("test.Spawn", {
            phase = "Startup",
            side = "server",
            run = function(ctx)
                local animator = { skeleton = bar }
                engine.animation.play(animator, "Bend", { speed = 0.5 })
                ctx.commands:spawn({ ["aylo.Animator"] = animator })
            end,
        })
        engine.ecs.system("test.Drive", {
            phase = "Update",
            query = { write = { "aylo.Animator" } },
            run = function(ctx)
                probe.frame += 1
                for _, animator in ctx.query do
                    if probe.frame == 1 then
                        probe.playsBend = animator.clip == engine.assetId("Bend") and animator.speed == 0.5
                        -- The clip already playing goes on: no restart, no fade.
                        engine.animation.play(animator, "Bend")
                        probe.noFade = animator.fadeDuration == 0
                    elseif probe.frame == 2 then
                        local clip = engine.animation.clips(ctx, bend)[1]
                        engine.animation.crossfade(animator, clip, 0.25, { animations = bend, loop = false })
                        probe.fadesFromBend = animator.fromClip == engine.assetId("Bend") and animator.animations == bend
                        -- The clip faded out keeps the speed and the loop it had, whatever the options say.
                        probe.keepsBend = animator.fromSpeed == 0.5 and animator.fromLoop == true
                        probe.fades = animator.fadeDuration == 0.25 and animator.time == 0 and animator.loop == false
                    elseif probe.frame == 3 then
                        engine.animation.stop(animator)
                        probe.stopped = animator.playing == false
                        engine.animation.resume(animator)
                        probe.resumed = animator.playing == true
                    end
                end
            end,
            calls = { "aylo.animation.clips" },
        })
    )"),
              "");
    for (int frame = 0; frame < 4; ++frame) {
        server.app.runFrame();
    }
    EXPECT_EQ(server.run(R"(
        assert(probe.playsBend, "plays Bend")
        assert(probe.noFade, "no fade")
        assert(probe.fadesFromBend, "fades from Bend")
        assert(probe.keepsBend, "keeps Bend's speed and loop")
        assert(probe.fades, "fades")
        assert(probe.stopped and probe.resumed, "stop and resume")
    )"),
              "");
}

TEST(ScriptAnimation, AScriptHearsThatAClipEnded) {
    ServerScripts server;
    ASSERT_EQ(server.run(R"(
        local bar = engine.assets.animations("models/bar.glb")
        probe.finished = 0
        engine.ecs.system("test.Spawn", {
            phase = "Startup",
            run = function(ctx)
                local animator = { skeleton = bar }
                engine.animation.play(animator, "Bend", { loop = false })
                animator.time = 100 -- past its end
                ctx.commands:spawn({ ["aylo.Animator"] = animator })
            end,
        })
        engine.ecs.system("test.Hear", {
            phase = "Update",
            events = { read = { "aylo.AnimatorFinished" } },
            run = function(ctx)
                for event in ctx.events.read("aylo.AnimatorFinished") do
                    probe.finished += 1
                    probe.isBend = event.clip == engine.assetId("Bend")
                end
            end,
        })
    )"),
              "");
    for (int frame = 0; frame < 4; ++frame) {
        server.app.runFrame();
    }
    EXPECT_EQ(server.run(R"(
        assert(probe.finished == 1, tostring(probe.finished))
        assert(probe.isBend)
    )"),
              "");
}

TEST(ScriptAnimation, ThePlayFormsNameTheirMistakes) {
    ServerScripts server;
    EXPECT_NE(
        server.run(R"(engine.animation.play(42, "Bend"))").find("engine.animation.play: expected an aylo.Animator"),
        std::string::npos);
    EXPECT_NE(server.run(R"(engine.animation.play({}, 42))").find("engine.animation.play: expected the clip's name"),
              std::string::npos);
    EXPECT_NE(server.run(R"(engine.animation.play({}, "Bend", { louder = true }))").find("unexpected 'louder'"),
              std::string::npos);
    EXPECT_NE(server.run(R"(engine.animation.crossfade({}, "Bend", -1))").find("expected the fade's duration third"),
              std::string::npos);
}

TEST(ScriptAnimation, AGraphTakesACharacterThroughItsStatesFromParametersOnly) {
    ServerScripts server;
    server.app.addPlugin(aylo::ecs::TimePlugin::manual(std::chrono::milliseconds{100}));
    server.assets.write("hero.animgraph", std::string_view{R"([animgraph fade=0.1]
[parameter name="speed" type=float]
[parameter name="grounded" type=bool]
[parameter name="attack" type=trigger]

[state name="idle"]
[state name="walk" clip="Bend"]
[state name="run" clip="Bend" speed=2]
[state name="attack" clip="Armature|Bend" animations="models/bend.fbx" loop=false]

[transition from="idle" to="walk"]
when = { parameter="speed", above=0.1 }
[transition from="walk" to="run"]
when = { parameter="speed", atLeast=5 }
when = { parameter="grounded", equals=true }
[transition from="*" to="attack"]
when = { parameter="attack" }
[transition from="attack" to="idle" exit=1]
)"});
    ASSERT_EQ(server.run(R"(
        local bar = engine.assets.animations("models/bar.glb")
        local hero = engine.assets.animgraph("hero.animgraph")
        assert(hero == engine.assetId("hero.animgraph"))
        local names = { "idle", "walk", "run", "attack" }
        probe.frame = 0
        probe.states = {}
        engine.ecs.system("test.Spawn", {
            phase = "Startup",
            run = function(ctx)
                ctx.commands:spawn({ ["aylo.Animator"] = { skeleton = bar, graph = hero } })
            end,
        })
        engine.ecs.system("test.Drive", {
            phase = "Update",
            query = { write = { "aylo.Animator" } },
            run = function(ctx)
                probe.frame += 1
                for _, animator in ctx.query do
                    for _, name in names do
                        if animator.state == engine.assetId(name)
                            and probe.states[#probe.states] ~= name then
                            table.insert(probe.states, name)
                        end
                    end
                    if probe.frame == 3 then
                        engine.animation.set(animator, "speed", 1)
                    elseif probe.frame == 5 then
                        engine.animation.set(animator, "speed", 5)
                        engine.animation.set(animator, "grounded", true)
                        probe.speed = engine.animation.get(animator, "speed")
                        probe.unset = engine.animation.get(animator, "attack")
                    elseif probe.frame == 7 then
                        engine.animation.trigger(animator, "attack")
                        engine.animation.set(animator, "speed", 0)
                    end
                end
            end,
        })
    )"),
              "");
    for (int frame = 0; frame < 40; ++frame) {
        server.app.runFrame();
    }
    EXPECT_EQ(server.run(R"(
        assert(probe.speed == 5 and probe.unset == nil)
        local seen = table.concat(probe.states, " ")
        assert(seen == "idle walk run attack idle", seen)
    )"),
              "");
}

TEST(ScriptAnimation, PlayOverridesTheGraphUntilResume) {
    ServerScripts server;
    server.assets.write("hero.animgraph", std::string_view{"[state name=\"idle\"]\n"});
    ASSERT_EQ(server.run(R"(
        local bar = engine.assets.animations("models/bar.glb")
        local hero = engine.assets.animgraph("hero.animgraph")
        probe.frame = 0
        engine.ecs.system("test.Spawn", {
            phase = "Startup",
            run = function(ctx)
                ctx.commands:spawn({ ["aylo.Animator"] = { skeleton = bar, graph = hero } })
            end,
        })
        engine.ecs.system("test.Drive", {
            phase = "Update",
            query = { write = { "aylo.Animator" } },
            run = function(ctx)
                probe.frame += 1
                for _, animator in ctx.query do
                    if probe.frame == 2 then
                        engine.animation.play(animator, "Bend")
                        probe.direct = animator.direct
                    elseif probe.frame == 3 then
                        probe.kept = animator.clip == engine.assetId("Bend")
                        engine.animation.resume(animator)
                        probe.resumed = animator.direct == false and animator.playing
                    elseif probe.frame == 4 then
                        probe.back = animator.clip ~= engine.assetId("Bend") and animator.state == engine.assetId("idle")
                    end
                end
            end,
        })
    )"),
              "");
    for (int frame = 0; frame < 5; ++frame) {
        server.app.runFrame();
    }
    EXPECT_EQ(server.run(R"(
        assert(probe.direct, "play makes it direct")
        assert(probe.kept, "the graph waits")
        assert(probe.resumed, "resume")
        assert(probe.back, "back to the graph")
    )"),
              "");
}

TEST(ScriptAnimation, TheParameterFormsNameTheirMistakes) {
    ServerScripts server;
    EXPECT_NE(server.run("engine.animation.set({}, 3, 1)").find("engine.animation.set: expected the parameter's name"),
              std::string::npos);
    EXPECT_NE(server.run("engine.animation.set({}, 'speed', 'fast')")
                  .find("engine.animation.set: expected the value third: a number or a boolean"),
              std::string::npos);
    EXPECT_NE(server.run("engine.animation.trigger(nil, 'attack')")
                  .find("engine.animation.trigger: expected an aylo.Animator"),
              std::string::npos);
    EXPECT_NE(server.run("engine.assets.animgraph(1)").find("engine.assets.animgraph: expected the file's path first"),
              std::string::npos);
    EXPECT_EQ(server.run(R"(
        local animator = {}
        engine.animation.set(animator, "grounded", true)
        engine.animation.trigger(animator, "attack")
        engine.animation.set(animator, "grounded", false)
        assert(#animator.parameterNames == 2 and animator.parameterNames[1] == engine.assetId("grounded"))
        assert(animator.parameterValues[1] == 0 and animator.parameterValues[2] == 1)
        assert(engine.animation.get(animator, "attack") == 1)
    )"),
              "");
}

TEST(ScriptAnimation, ABlendStateFollowsASpeedFromZeroToFiveInOneCycle) {
    ServerScripts server;
    server.app.addPlugin(aylo::ecs::TimePlugin::manual(std::chrono::milliseconds{50}));
    server.assets.write("move.animgraph", std::string_view{R"([parameter name="speed" type=float]
[state name="move" x="speed"]
motion = { clip="Bend", x=0 }
motion = { clip="Armature|Bend", x=1.5, animations="models/bend.fbx" }
motion = { clip="Bend", x=5 }
)"});
    ASSERT_EQ(server.run(R"(
        local bar = engine.assets.animations("models/bar.glb")
        local graph = engine.assets.animgraph("move.animgraph")
        probe.frame = 0
        probe.ok = true
        probe.last = nil
        engine.ecs.system("test.Spawn", {
            phase = "Startup",
            run = function(ctx)
                ctx.commands:spawn({ ["aylo.Animator"] = { skeleton = bar, graph = graph } })
            end,
        })
        engine.ecs.system("test.Speed", {
            phase = "Update",
            query = { write = { "aylo.Animator" } },
            run = function(ctx)
                probe.frame += 1
                for _, animator in ctx.query do
                    if probe.frame > 2 then
                        -- Always the one state, its time the part of one cycle that never jumps back at a threshold.
                        local inMove = animator.state == engine.assetId("move")
                        local inCycle = animator.time >= 0 and animator.time < 1
                        local onward = probe.last == nil or animator.time > probe.last or animator.time < 0.1
                        if not (inMove and inCycle and onward) and probe.why == nil then
                            probe.why = string.format("frame %d: move %s, time %f, last %s", probe.frame,
                                tostring(inMove), animator.time, tostring(probe.last))
                        end
                        probe.ok = probe.ok and inMove and inCycle and onward
                        probe.last = animator.time
                    end
                    engine.animation.set(animator, "speed", math.min(5, probe.frame * 0.25))
                end
            end,
        })
    )"),
              "");
    for (int frame = 0; frame < 24; ++frame) {
        server.app.runFrame();
    }
    EXPECT_EQ(server.run(R"(
        assert(probe.ok, probe.why)
        assert(probe.last ~= nil and probe.frame >= 20)
    )"),
              "");
}

TEST(ScriptAnimation, AScriptAttachesASwordToABoneAndTurnsTheBone) {
    ServerScripts server;
    ASSERT_EQ(server.run(R"(
        local bar = engine.assets.animations("models/bar.glb")
        probe.frame = 0
        engine.ecs.system("test.Spawn", {
            phase = "Startup",
            run = function(ctx)
                probe.hero = ctx.commands:spawn({
                    ["aylo.Transform3D"] = { position = vector.create(5, 0, 0) },
                    ["aylo.Animator"] = { skeleton = bar, exposedBones = { engine.assetId("Tip") } },
                })
                probe.sword = ctx.commands:spawn({ ["aylo.Transform3D"] = {} })
            end,
        })
        engine.ecs.system("test.Attach", {
            phase = "Update",
            calls = { "aylo.animation.bone" },
            run = function(ctx)
                probe.frame += 1
                local tip = engine.animation.bone(ctx, probe.hero, "Tip")
                if tip ~= nil and probe.tip == nil then
                    probe.tip = tip
                    ctx.commands:setParent(probe.sword, tip)
                end
                probe.none = engine.animation.bone(ctx, probe.hero, "Root")
            end,
        })
        engine.ecs.system("test.Turn", {
            phase = "Update",
            after = { "test.Attach" },
            query = { write = { "aylo.Bone" } },
            run = function(ctx)
                for _, bone in ctx.query do
                    if bone.name == engine.assetId("Tip") and probe.frame >= 4 then
                        bone.rotation = engine.math.quat.fromEuler(0, 0, math.rad(60))
                        bone.weight = 1
                    end
                end
            end,
        })
        engine.ecs.system("test.Look", {
            phase = "PreUpdate",
            query = { read = { "aylo.GlobalTransform3D", "aylo.Transform3D" } },
            run = function(ctx)
                for entity, global, transform in ctx.query do
                    if entity == probe.sword then
                        probe.swordAt = global.position
                    elseif entity == probe.tip then
                        probe.tipAt = global.position
                        probe.tipTurn = transform.rotation
                    end
                end
            end,
        })
    )"),
              "");
    for (int frame = 0; frame < 7; ++frame) {
        server.app.runFrame();
    }
    EXPECT_EQ(server.run(R"(
        assert(probe.tip ~= nil, "the bone has an entity")
        assert(probe.none == nil, "a bone not exposed has none")
        assert(vector.magnitude(probe.swordAt - probe.tipAt) < 1e-4, "the sword is on the bone")
        assert(probe.tipAt.x > 4, "in the hero's axes")
        local wanted = engine.math.quat.fromEuler(0, 0, math.rad(60))
        local turn = probe.tipTurn
        local dot = turn.x * wanted.x + turn.y * wanted.y + turn.z * wanted.z + turn.w * wanted.w
        assert(math.abs(math.abs(dot) - 1) < 1e-4, "the bone turned as the script said")
    )"),
              "");
}

TEST(ScriptAnimation, TheBoneFormNamesItsMistakes) {
    ServerScripts server;
    ASSERT_EQ(server.run(R"(
        engine.ecs.system("test.Wrong", {
            phase = "Startup",
            calls = { "aylo.animation.bone" },
            run = function(ctx)
                probe.noEntity = select(2, pcall(engine.animation.bone, ctx, "hero", "Tip"))
                probe.noName = select(2, pcall(engine.animation.bone, ctx, ctx.commands:spawn({}), ""))
            end,
        })
    )"),
              "");
    server.app.runFrame();
    EXPECT_EQ(server.run(R"(
        assert(string.find(probe.noEntity, "engine.animation.bone: expected the animated entity second", 1, true), probe.noEntity)
        assert(string.find(probe.noName, "engine.animation.bone: expected the bone's name third", 1, true), probe.noName)
    )"),
              "");
}

TEST(ScriptAnimation, AnUpperBodyLayerShootsOverTheLegsAndReturns) {
    ServerScripts server;
    server.app.addPlugin(aylo::ecs::TimePlugin::manual(std::chrono::milliseconds{100}));
    server.assets.write("hero.animgraph", std::string_view{R"([parameter name="shoot" type=trigger]
[state name="run" clip="Bend"]
[layer name="upper"]
mask = { subtree="Tip" }
[state name="aim"]
[state name="shoot" clip="Bend" loop=false]
[transition from="aim" to="shoot" fade=0.1]
when = { parameter="shoot" }
[transition from="shoot" to="aim" exit=1 fade=0.1]
)"});
    ASSERT_EQ(server.run(R"(
        local bar = engine.assets.animations("models/bar.glb")
        local graph = engine.assets.animgraph("hero.animgraph")
        probe.frame = 0
        probe.seen = {}
        engine.ecs.system("test.Spawn", {
            phase = "Startup",
            run = function(ctx)
                ctx.commands:spawn({ ["aylo.Animator"] = { skeleton = bar, graph = graph } })
            end,
        })
        engine.ecs.system("test.Shoot", {
            phase = "Update",
            query = { write = { "aylo.Animator" } },
            run = function(ctx)
                probe.frame += 1
                for _, animator in ctx.query do
                    if probe.frame == 3 then
                        engine.animation.trigger(animator, "shoot")
                        engine.animation.setLayerWeight(animator, "upper", 0.8)
                    end
                    local layer = animator.layerStates and animator.layerStates[1]
                    if layer == engine.assetId("shoot") then
                        probe.seen.shoot = true
                    elseif layer == engine.assetId("aim") and probe.seen.shoot then
                        probe.seen.back = true
                    end
                    probe.legs = animator.state == engine.assetId("run")
                    probe.weight = engine.animation.layerWeight(animator, "upper")
                end
            end,
        })
    )"),
              "");
    for (int frame = 0; frame < 30; ++frame) {
        server.app.runFrame();
    }
    EXPECT_EQ(server.run(R"(
        assert(probe.seen.shoot, "the upper layer never shot")
        assert(probe.seen.back, "the upper layer never went back to aiming")
        assert(probe.legs, "the legs left their state")
        assert(math.abs(probe.weight - 0.8) < 1e-6, tostring(probe.weight))
    )"),
              "");
}

TEST(ScriptAnimation, TheLayerFormsNameTheirMistakes) {
    ServerScripts server;
    EXPECT_NE(server.run("engine.animation.setLayerWeight({}, 3, 1)")
                  .find("engine.animation.setLayerWeight: expected the layer's name second"),
              std::string::npos);
    EXPECT_NE(server.run("engine.animation.setLayerWeight({}, 'upper', 2)")
                  .find("engine.animation.setLayerWeight: expected the weight third: a number from 0 to 1"),
              std::string::npos);
    EXPECT_NE(server.run("engine.animation.layerWeight(nil, 'upper')")
                  .find("engine.animation.layerWeight: expected an aylo.Animator"),
              std::string::npos);
    EXPECT_EQ(server.run(R"(
        local animator = {}
        assert(engine.animation.layerWeight(animator, "upper") == nil)
        engine.animation.setLayerWeight(animator, "upper", 0.5)
        engine.animation.setLayerWeight(animator, "breath", 1)
        engine.animation.setLayerWeight(animator, "upper", 0)
        assert(#animator.layerNames == 2 and animator.layerNames[1] == engine.assetId("upper"))
        assert(animator.layerWeights[1] == 0 and engine.animation.layerWeight(animator, "breath") == 1)
    )"),
              "");
}

TEST(ScriptAnimation, AScriptSlowsALayerAndFreezesTheWholeCharacter) {
    ServerScripts server;
    server.app.addPlugin(aylo::ecs::TimePlugin::manual(std::chrono::milliseconds{10}));
    server.assets.write("hero.animgraph", std::string_view{R"([state name="run" clip="Bend"]
[layer name="upper"]
mask = { subtree="Tip" }
[state name="aim" clip="Bend"]
)"});
    ASSERT_EQ(server.run(R"(
        local bar = engine.assets.animations("models/bar.glb")
        local graph = engine.assets.animgraph("hero.animgraph")
        probe.frame = 0
        engine.ecs.system("test.Spawn", {
            phase = "Startup",
            run = function(ctx)
                local animator = { skeleton = bar, graph = graph }
                engine.animation.setLayerSpeed(animator, "upper", 0.5)
                ctx.commands:spawn({ ["aylo.Animator"] = animator })
            end,
        })
        engine.ecs.system("test.Freeze", {
            phase = "Update",
            query = { write = { "aylo.Animator" } },
            run = function(ctx)
                probe.frame += 1
                for _, animator in ctx.query do
                    if probe.frame == 20 then
                        probe.legs, probe.arms = animator.time, animator.layerTimes[1]
                        probe.speed = engine.animation.layerSpeed(animator, "upper")
                        animator.timeScale = 0
                    end
                    probe.lastLegs, probe.lastArms = animator.time, animator.layerTimes and animator.layerTimes[1]
                end
            end,
        })
    )"),
              "");
    for (int frame = 0; frame < 30; ++frame) {
        server.app.runFrame();
    }
    EXPECT_EQ(server.run(R"(
        assert(probe.speed == 0.5, tostring(probe.speed))
        assert(probe.legs > 0.1, tostring(probe.legs))
        assert(math.abs(probe.arms - probe.legs / 2) < 1e-4, probe.arms .. " for " .. probe.legs)
        assert(probe.lastLegs == probe.legs and probe.lastArms == probe.arms, "it moved while frozen")
    )"),
              "");
}

TEST(ScriptAnimation, TheLayerSpeedFormsNameTheirMistakes) {
    ServerScripts server;
    EXPECT_NE(server.run("engine.animation.setLayerSpeed({}, '', 1)")
                  .find("engine.animation.setLayerSpeed: expected the layer's name second"),
              std::string::npos);
    for (const char* call :
         {"engine.animation.setLayerSpeed({}, 'upper')", "engine.animation.setLayerSpeed({}, 'upper', 0 / 0)",
          "engine.animation.setLayerSpeed({}, 'upper', math.huge)"}) {
        EXPECT_NE(server.run(call).find("engine.animation.setLayerSpeed: expected the speed third: a number"),
                  std::string::npos)
            << call;
    }
    EXPECT_NE(server.run("engine.animation.layerSpeed(nil, 'upper')")
                  .find("engine.animation.layerSpeed: expected an aylo.Animator"),
              std::string::npos);
    EXPECT_EQ(server.run(R"(
        local animator = {}
        assert(engine.animation.layerSpeed(animator, "upper") == 1)
        engine.animation.setLayerSpeed(animator, "upper", 0.5)
        engine.animation.setLayerSpeed(animator, "base", -1)
        engine.animation.setLayerSpeed(animator, "upper", 2)
        assert(#animator.layerSpeedNames == 2 and animator.layerSpeedNames[1] == engine.assetId("upper"))
        assert(animator.layerSpeeds[1] == 2 and engine.animation.layerSpeed(animator, "base") == -1)
        assert(animator.layerNames == nil, "a speed gives the layer no weight")
    )"),
              "");
}

TEST(ScriptAnimation, AScriptChangesTheFileAGraphPlays) {
    ServerScripts server;
    server.app.addPlugin(aylo::ecs::TimePlugin::manual(std::chrono::milliseconds{50}));
    server.assets.write("models/other.glb", aylo::test::plugins::bytesOf(aylo::test::plugins::kSkinnedBarGlb));
    server.assets.write("hero.animgraph", std::string_view{"[state name=\"bend\" clip=\"Bend\"]\n"});
    ASSERT_EQ(server.run(R"(
        local bar = engine.assets.animations("models/bar.glb")
        local other = engine.assets.animations("models/other.glb")
        local graph = engine.assets.animgraph("hero.animgraph")
        probe.frame = 0
        engine.ecs.system("test.Spawn", {
            phase = "Startup",
            run = function(ctx)
                local animator = { skeleton = bar, graph = graph }
                engine.animation.replaceAnimations(animator, bar, other)
                ctx.commands:spawn({ ["aylo.Animator"] = animator })
            end,
        })
        engine.ecs.system("test.PutAway", {
            phase = "Update",
            query = { write = { "aylo.Animator" } },
            run = function(ctx)
                probe.frame += 1
                for _, animator in ctx.query do
                    if probe.frame == 5 then
                        engine.animation.replaceAnimations(animator, bar, nil)
                    end
                end
            end,
        })
    )"),
              "");
    const auto played = [&server] {
        aylo::ecs::QueryState<const aylo::plugins::animation::AnimatorPose> poses{
            server.app.getWorld().getComponents()};
        for (auto [entity, pose] : poses.iter(0)) {
            return pose.clips.empty() ? aylo::core::asset::AssetId{} : pose.clips.front()->animations;
        }
        return aylo::core::asset::AssetId{};
    };
    for (int frame = 0; frame < 3; ++frame) {
        server.app.runFrame();
    }
    EXPECT_EQ(played(), aylo::core::asset::AssetId::fromPath("models/other.glb"));
    for (int frame = 0; frame < 4; ++frame) {
        server.app.runFrame();
    }
    EXPECT_EQ(played(), aylo::core::asset::AssetId::fromPath("models/bar.glb"));
}

TEST(ScriptAnimation, ReplacingAnimationsKeepsOneFilePerFileAndNamesItsMistakes) {
    ServerScripts server;
    EXPECT_EQ(server.run(R"(
        local rifle, pistol, knife = engine.assetId("rifle.glb"), engine.assetId("pistol.glb"), engine.assetId("knife.glb")
        local hands = engine.assetId("hands.glb")
        local replace = engine.animation.replaceAnimations
        local animator = {}
        replace(animator, rifle, pistol)
        replace(animator, hands, knife)
        replace(animator, rifle, knife)
        assert(#animator.replacedAnimations == 2 and #animator.replacementAnimations == 2)
        assert(animator.replacedAnimations[2] == rifle and animator.replacementAnimations[2] == knife)
        assert(animator.replacedAnimations[1] == hands and animator.replacementAnimations[1] == knife)
        replace(animator, hands)
        replace(animator, rifle, rifle)
        assert(#animator.replacedAnimations == 0 and #animator.replacementAnimations == 0)
    )"),
              "");
    EXPECT_NE(server.run("engine.animation.replaceAnimations(nil, engine.assetId('a'))")
                  .find("engine.animation.replaceAnimations: expected an aylo.Animator"),
              std::string::npos);
    EXPECT_NE(server.run("engine.animation.replaceAnimations({}, 'rifle.glb')")
                  .find("engine.animation.replaceAnimations: expected the file to replace second"),
              std::string::npos);
    EXPECT_NE(server.run("engine.animation.replaceAnimations({}, engine.assetId('a'), 'pistol.glb')")
                  .find("engine.animation.replaceAnimations: expected the file that replaces it third"),
              std::string::npos);
}

TEST(ScriptAnimation, AServerSyncsTheAnimatorsItReplicatesOnly) {
    ServerScripts server;
    server.app.addPlugin(aylo::ecs::TimePlugin::manual(std::chrono::milliseconds{50}));
    ASSERT_EQ(server.run(R"(
        local bar = engine.assets.animations("models/bar.glb")
        engine.ecs.system("test.Spawn", {
            phase = "Startup",
            run = function(ctx)
                ctx.commands:spawn({ ["aylo.Animator"] = { skeleton = bar, clip = engine.assetId("Bend") } })
                ctx.commands:spawn({ ["aylo.Animator"] = { skeleton = bar, replicate = false } })
            end,
        })
        engine.ecs.system("test.Read", {
            phase = "Update",
            query = { read = { "aylo.Animator", "aylo.AnimatorSync" } },
            run = function(ctx)
                probe.synced = 0
                for _, animator, sync in ctx.query do
                    probe.synced += 1
                    probe.clip = sync.clip == engine.assetId("Bend")
                    probe.replicate = animator.replicate
                end
            end,
        })
    )"),
              "");
    for (int frame = 0; frame < 5; ++frame) {
        server.app.runFrame();
    }
    EXPECT_EQ(server.run(R"(
        assert(probe.synced == 1, tostring(probe.synced))
        assert(probe.clip and probe.replicate)
    )"),
              "");
}

TEST(ScriptAnimation, AServerHearsTheMarkersOfItsSideInOrder) {
    ServerScripts server;
    server.app.addPlugin(aylo::ecs::TimePlugin::manual(std::chrono::milliseconds{50}));
    server.assets.write("hero.animgraph", std::string_view{R"([state name="attack" clip="Bend"]
[clip name="Bend"]
marker = { name="footstep", at=0.1, side="client" }
interval = { name="hit", from=0.2, to=0.6, side="server" }
marker = { name="whoosh", at=0.4 }
)"});
    ASSERT_EQ(server.run(R"(
        local bar = engine.assets.animations("models/bar.glb")
        local graph = engine.assets.animgraph("hero.animgraph")
        probe.heard = {}
        engine.ecs.system("test.Spawn", {
            phase = "Startup",
            run = function(ctx)
                ctx.commands:spawn({ ["aylo.Animator"] = { skeleton = bar, graph = graph } })
            end,
        })
        engine.ecs.system("test.Hear", {
            phase = "Update",
            events = { read = { "aylo.AnimationMarker" } },
            run = function(ctx)
                for event in ctx.events.read("aylo.AnimationMarker") do
                    if #probe.heard < 4 and event.clip == engine.assetId("Bend") then
                        table.insert(probe.heard, event.name .. ":" .. event.phase)
                    end
                end
            end,
        })
    )"),
              "");
    for (int frame = 0; frame < 60; ++frame) {
        server.app.runFrame();
    }
    EXPECT_EQ(server.run(R"(
        local heard = table.concat(probe.heard, ",")
        assert(heard == "hit:begin,whoosh:instant,hit:end,hit:begin", heard)
    )"),
              "");
}
