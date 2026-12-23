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
