/*
** EPITECH PROJECT, 2026
** aylo
** File description:
** AnimationAssetsTests
*/

#include <gtest/gtest.h>

#include <string>
#include <string_view>

#include "SkinnedModels.hpp"
#include "TestModels.hpp"
#include "aylo/ecs/app/App.hpp"
#include "aylo/model/Clip.hpp"
#include "core/asset/AssetId.hpp"
#include "core/asset/exceptions/AssetExceptions.hpp"
#include "plugins/AssetDirectory.hpp"
#include "plugins/animation/AnimationAssets.hpp"
#include "plugins/animation/AnimationCalls.hpp"
#include "plugins/animation/AnimationPlugin.hpp"
#include "plugins/transform/TransformPlugin.hpp"

namespace {
using aylo::plugins::animation::AnimationAssets;
using aylo::plugins::animation::AnimationState;
using aylo::test::plugins::AssetsFolder;

/// @brief An App of @p mode with the AnimationPlugin on an assets folder holding the skinned bar and a broken file.
class AnimationApp {
  public:
    explicit AnimationApp(aylo::ecs::RunMode mode) : app{mode} {
        _assets.write("models/bar.glb", aylo::test::plugins::bytesOf(aylo::test::plugins::kSkinnedBarGlb));
        _assets.write("models/broken.glb", std::string_view{"not a glb"});
        app.insertResource(aylo::plugins::AssetDirectory{.path = _assets.root()});
        app.addPlugin(aylo::plugins::transform::TransformPlugin{});
        app.addPlugin(aylo::plugins::animation::AnimationPlugin{});
    }

    [[nodiscard]] AnimationAssets& assets() { return *app.getWorld().getResources().getMut<AnimationAssets>(); }

    aylo::ecs::App app;  ///< The App with the plugin.

  private:
    AssetsFolder _assets;
};
}  // namespace

TEST(AnimationPlugin, NeedsTheTransformsAndRegistersItsCalls) {
    AnimationApp server{aylo::ecs::RunMode::kServer};
    const auto dependencies = aylo::plugins::animation::AnimationPlugin{}.getDependencies();
    ASSERT_EQ(dependencies.size(), 1U);
    EXPECT_EQ(dependencies.front(), aylo::plugins::transform::TransformPlugin::kName);
    EXPECT_NE(server.app.getWorld().getCalls().findByName(aylo::plugins::animation::kLoadAnimationsCall), nullptr);
    EXPECT_NE(server.app.getWorld().getCalls().findByName(aylo::plugins::animation::kClipsCall), nullptr);
    EXPECT_NE(server.app.getWorld().getCalls().findByName(aylo::plugins::animation::kBoneCall), nullptr);
}

TEST(AnimationPlugin, TheServerReadsTheFilesItIsAskedForWithoutARenderer) {
    AnimationApp server{aylo::ecs::RunMode::kServer};
    const aylo::core::asset::AssetId bar = server.assets().load("models/bar.glb");
    EXPECT_EQ(bar, aylo::core::asset::AssetId::fromPath("models/bar.glb"));
    EXPECT_EQ(server.assets().load("models/./bar.glb"), bar);
    EXPECT_EQ(server.assets().get(bar)->state, AnimationState::kQueued);

    server.app.runFrame();

    const AnimationAssets::Entry* entry = server.assets().get(bar);
    ASSERT_EQ(entry->state, AnimationState::kLoaded);
    ASSERT_EQ(entry->animations->clips.size(), 1U);
    EXPECT_EQ(entry->animations->clips.front().name, "Bend");
    EXPECT_TRUE(entry->animations->skeleton.find("Tip"));
}

TEST(AnimationPlugin, ReadsAFileOnFirstUseBeforeItsSystemRuns) {
    AnimationApp client{aylo::ecs::RunMode::kClient};
    const aylo::core::asset::AssetId bar = client.assets().load("models/bar.glb");
    const AnimationAssets::Entry* entry = client.assets().read(bar);
    ASSERT_NE(entry, nullptr);
    EXPECT_EQ(entry->state, AnimationState::kLoaded);
    EXPECT_EQ(client.assets().read(aylo::core::asset::AssetId::fromPath("models/never.glb")), nullptr);
}

TEST(AnimationPlugin, AFileThatCannotBeReadFailsNamingIt) {
    AnimationApp server{aylo::ecs::RunMode::kServer};
    const aylo::core::asset::AssetId broken = server.assets().load("models/broken.glb");
    const aylo::core::asset::AssetId missing = server.assets().load("models/missing.fbx");

    EXPECT_EQ(server.assets().readQueued().size(), 2U);

    for (const aylo::core::asset::AssetId id : {broken, missing}) {
        const AnimationAssets::Entry* entry = server.assets().get(id);
        EXPECT_EQ(entry->state, AnimationState::kFailed);
        EXPECT_EQ(entry->error.rfind("Animations '" + entry->path + "': ", 0), 0U) << entry->error;
    }
    EXPECT_TRUE(server.assets().readQueued().empty());  // a failed file is not read again
}
