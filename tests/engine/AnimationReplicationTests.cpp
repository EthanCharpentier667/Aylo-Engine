/*
** EPITECH PROJECT, 2026
** aylo
** File description:
** AnimationReplicationTests
*/

#include <gtest/gtest.h>

#include <algorithm>
#include <chrono>
#include <cstddef>
#include <functional>
#include <iostream>
#include <memory>
#include <span>
#include <string_view>
#include <thread>
#include <vector>

#include "SkinnedModels.hpp"
#include "TestModels.hpp"
#include "aylo/ecs/app/App.hpp"
#include "aylo/ecs/component/ComponentInfo.hpp"
#include "aylo/ecs/component/Components.hpp"
#include "aylo/ecs/entity/Entity.hpp"
#include "aylo/ecs/query/QueryState.hpp"
#include "aylo/ecs/schedule/RunMode.hpp"
#include "aylo/ecs/time/FixedTimestep.hpp"
#include "aylo/ecs/time/TimePlugin.hpp"
#include "aylo/network/NetworkSettings.hpp"
#include "aylo/network/io/Address.hpp"
#include "aylo/replication/client/ClientPlugin.hpp"
#include "aylo/replication/serialization/FieldSerializer.hpp"
#include "aylo/replication/server/ServerPlugin.hpp"
#include "aylo/replication/server/ServerState.hpp"
#include "core/asset/AssetId.hpp"
#include "plugins/AssetDirectory.hpp"
#include "plugins/animation/AnimGraphAssets.hpp"
#include "plugins/animation/AnimationAssets.hpp"
#include "plugins/animation/AnimationPlugin.hpp"
#include "plugins/animation/Animator.hpp"
#include "plugins/animation/AnimatorSync.hpp"
#include "plugins/animation/StateMachine.hpp"
#include "plugins/transform/TransformPlugin.hpp"

/// @file A server and two clients over the loopback: the clients' animators follow the server's (ANIM-10).
namespace {
using namespace std::chrono_literals;  // NOLINT(google-build-using-namespace): only the literals
using aylo::core::asset::AssetId;
using aylo::ecs::App;
using aylo::ecs::RunMode;
using aylo::plugins::animation::Animator;
using aylo::plugins::animation::AnimatorSync;

constexpr std::uint8_t kTickRate = 50;

constexpr std::string_view kGraph = R"([parameter name="speed" type=float]
[parameter name="shoot" type=trigger]
[state name="idle" clip="Bend"]
[state name="run" clip="Bend" speed=2]
[transition from="idle" to="run" fade=0.1]
when = { parameter="speed", above=1 }
[transition from="run" to="idle" fade=0.1]
when = { parameter="speed", below=1 }
[layer name="upper"]
mask = { subtree="Tip" }
[state name="aim"]
[state name="shoot" clip="Bend" loop=false]
[transition from="aim" to="shoot"]
when = { parameter="shoot" }
[transition from="shoot" to="aim" exit=1]
)";

/// @brief One side: an App with the animation plugin over its own assets folder.
struct Side {
    aylo::test::plugins::AssetsFolder assets;
    App app;

    explicit Side(RunMode mode) : app{mode} {
        assets.write("models/bar.glb", aylo::test::plugins::bytesOf(aylo::test::plugins::kSkinnedBarGlb));
        assets.write("hero.animgraph", kGraph);
        app.insertResource(aylo::plugins::AssetDirectory{.path = assets.root()});
        app.addPlugin(aylo::ecs::TimePlugin::manual(20ms, aylo::ecs::FixedTimestep{kTickRate, 5}));
        app.addPlugin(aylo::plugins::transform::TransformPlugin{});
        app.addPlugin(aylo::plugins::animation::AnimationPlugin{});
    }

    /// @return An animator of the hero, its files asked for.
    Animator hero() {
        auto& resources = app.getWorld().getResources();
        return Animator{
            .skeleton = resources.getMut<aylo::plugins::animation::AnimationAssets>()->load("models/bar.glb"),
            .graph = resources.getMut<aylo::plugins::animation::AnimGraphAssets>()->load("hero.animgraph")};
    }
};

aylo::network::NetworkSettings networkSettings() {
    aylo::network::NetworkSettings settings;
    settings.port = 0;
    return settings;
}

/// @brief On a client, gives each replicated entity with an AnimatorSync the animator a capsule would give it.
void giveAnimators(Side& client) {
    auto& components = client.app.getWorld().getComponents();
    aylo::ecs::QueryState<const AnimatorSync> synced{components};
    std::vector<aylo::ecs::Entity> bare;
    for (auto [entity, sync] : synced.iter(0)) {
        if (components.get<Animator>(entity) == nullptr) {
            bare.push_back(entity);
        }
    }
    for (const aylo::ecs::Entity entity : bare) {
        static_cast<void>(components.add(entity, client.hero()));
    }
}

/// @return The animator of the one animated entity of @p side, or null.
const Animator* animatorOf(Side& side) {
    aylo::ecs::QueryState<const Animator> animators{side.app.getWorld().getComponents()};
    for (auto [entity, animator] : animators.iter(0)) {
        return &animator;
    }
    return nullptr;
}

/// @return The state of each layer of @p animator: the base one's, then the others'.
std::vector<AssetId> statesOf(const Animator* animator) {
    if (animator == nullptr) {
        return {};
    }
    std::vector<AssetId> states{animator->state};
    states.insert(states.end(), animator->layerStates.begin(), animator->layerStates.end());
    return states;
}

AssetId id(std::string_view name) { return AssetId::fromPath(name); }
}  // namespace

TEST(AnimationReplication, TwoClientsShowTheServersStatesOnEveryLayer) {
    Side server{RunMode::kServer};
    server.app.addPlugin(
        aylo::replication::server::ServerPlugin{networkSettings(), {.tickRate = kTickRate, .snapshotRate = kTickRate}});
    server.app.runFrame();  // Startup: opens the socket
    const auto port =
        server.app.getWorld().getResources().getMut<aylo::replication::server::ServerState>()->netServer().localPort();
    std::vector<std::unique_ptr<Side>> clients;
    for (int count = 0; count < 2; ++count) {
        clients.push_back(std::make_unique<Side>(RunMode::kClient));
        clients.back()->app.addPlugin(aylo::replication::client::ClientPlugin{
            aylo::network::io::Address::resolve("127.0.0.1", port).value(), networkSettings()});
    }
    const aylo::ecs::Entity hero = server.app.getWorld().spawn(server.hero());
    auto& serverComponents = server.app.getWorld().getComponents();

    const auto runUntil = [&](const std::function<bool()>& done) {
        const auto deadline = std::chrono::steady_clock::now() + 3s;
        while (std::chrono::steady_clock::now() < deadline) {
            server.app.runFrame();
            for (const std::unique_ptr<Side>& client : clients) {
                client->app.runFrame();
                giveAnimators(*client);
            }
            if (done()) {
                return true;
            }
            std::this_thread::sleep_for(1ms);
        }
        return false;
    };
    const auto converged = [&](const std::vector<AssetId>& states) {
        return [&clients, &server, states] {
            if (statesOf(animatorOf(server)) != states) {
                return false;
            }
            for (const std::unique_ptr<Side>& client : clients) {
                if (statesOf(animatorOf(*client)) != states) {
                    return false;
                }
            }
            return true;
        };
    };

    ASSERT_TRUE(runUntil(converged({id("idle"), id("aim")}))) << "the clients never got the hero";

    // The server's script runs and shoots: a trigger the clients never see still takes them through its states.
    {
        auto animator = serverComponents.getMut<Animator>(hero);
        aylo::plugins::animation::setParameter(*animator, id("speed"), 3.0F);
        aylo::plugins::animation::setParameter(*animator, id("shoot"), 1.0F);
    }
    ASSERT_TRUE(runUntil(converged({id("run"), id("shoot")})));
    ASSERT_TRUE(runUntil(converged({id("run"), id("aim")}))) << "the shot ends on every side";
    for (const std::unique_ptr<Side>& client : clients) {
        const Animator* followed = animatorOf(*client);
        EXPECT_EQ(followed->parameterValues, serverComponents.get<Animator>(hero)->parameterValues);
        EXPECT_NEAR(followed->time, serverComponents.get<Animator>(hero)->time, 0.25F);
    }

    // Slow motion, and an arm slower still: on every side, from the server alone.
    {
        auto animator = serverComponents.getMut<Animator>(hero);
        animator->timeScale = 0.25F;
        aylo::plugins::animation::setLayerSpeed(*animator, id("upper"), 0.5F);
    }
    EXPECT_TRUE(runUntil([&clients] {
        return std::ranges::all_of(clients, [](const std::unique_ptr<Side>& client) {
            const Animator* followed = animatorOf(*client);
            return followed->timeScale == 0.25F && followed->layerSpeeds == std::vector<float>{0.5F} &&
                   followed->layerSpeedNames == std::vector<AssetId>{id("upper")};
        });
    }));

    // A few bytes a character: what a snapshot sends when it changed.
    const AnimatorSync* sync = serverComponents.get<AnimatorSync>(hero);
    ASSERT_NE(sync, nullptr);
    const aylo::ecs::ComponentInfo* info = serverComponents.getRegistry().find<AnimatorSync>();
    ASSERT_NE(info, nullptr);
    const std::size_t bytes =
        aylo::replication::serialization::computeWireSize(info->type, std::as_bytes(std::span{sync, 1}));
    std::cout << "[ animation ] an AnimatorSync of two layers, two parameters and a layer speed is " << bytes
              << " bytes\n";
    EXPECT_LE(bytes, 128U);
}
