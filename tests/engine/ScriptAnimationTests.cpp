/*
** EPITECH PROJECT, 2026
** aylo
** File description:
** ScriptAnimationTests
*/

#include <gtest/gtest.h>

#include <memory>
#include <string>
#include <string_view>
#include <utility>

#include "ScriptProbe.hpp"
#include "SkinnedModels.hpp"
#include "TestModels.hpp"
#include "aylo/ecs/app/App.hpp"
#include "aylo/ecs/schedule/RunMode.hpp"
#include "aylo/scripting/ScriptHost.hpp"
#include "plugins/AssetDirectory.hpp"
#include "plugins/animation/AnimationPlugin.hpp"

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
