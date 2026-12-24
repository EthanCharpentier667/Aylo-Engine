/*
** EPITECH PROJECT, 2026
** aylo
** File description:
** RagdollReplicationTests
*/

#include <gtest/gtest.h>

#include <chrono>
#include <cstddef>
#include <functional>
#include <glm/ext/quaternion_float.hpp>
#include <glm/ext/vector_float3.hpp>
#include <glm/geometric.hpp>
#include <iostream>
#include <optional>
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
#include "plugins/AssetDirectory.hpp"
#include "plugins/animation/AnimGraphAssets.hpp"
#include "plugins/animation/AnimationAssets.hpp"
#include "plugins/animation/AnimationPlugin.hpp"
#include "plugins/animation/Animator.hpp"
#include "plugins/physics/Collider3D.hpp"
#include "plugins/physics/PhysicsPlugin.hpp"
#include "plugins/physics/PhysicsSettings.hpp"
#include "plugins/ragdoll/Ragdoll.hpp"
#include "plugins/ragdoll/RagdollPlan.hpp"
#include "plugins/ragdoll/RagdollPlugin.hpp"
#include "plugins/transform/Transform.hpp"
#include "plugins/transform/TransformPlugin.hpp"

/// @file A server and a client over the loopback: the client draws the server's ragdoll (ANIM-16).
namespace {
using namespace std::chrono_literals;  // NOLINT(google-build-using-namespace): only the literals
using aylo::ecs::App;
using aylo::ecs::Entity;
using aylo::ecs::RunMode;
using aylo::plugins::animation::Animator;
using aylo::plugins::animation::AnimatorPose;
using aylo::plugins::ragdoll::Ragdoll;
using aylo::plugins::ragdoll::RagdollPose;
using aylo::plugins::transform::Transform3D;

constexpr std::uint8_t kTickRate = 50;

/// @brief One side: an App with the animation, the physics and the ragdolls, over its own assets folder.
struct Side {
    aylo::test::plugins::AssetsFolder assets;
    App app;

    explicit Side(RunMode mode) : app{mode} {
        assets.write("models/leg.glb", aylo::test::plugins::bytesOf(aylo::test::plugins::kLegGlb));
        assets.write("leg.animgraph", std::string_view{R"([state name="stand"]
[ragdoll]
body = { bone="Hip", radius=0.05, mass=8 }
body = { bone="Knee", radius=0.05, joint="hinge", min=-10, max=120 }
body = { bone="Foot", radius=0.04, mass=1, swing=30, twist=10 }
)"});
        app.insertResource(aylo::plugins::AssetDirectory{.path = assets.root()});
        app.addPlugin(aylo::ecs::TimePlugin::manual(20ms, aylo::ecs::FixedTimestep{kTickRate, 5}));
        app.addPlugin(aylo::plugins::transform::TransformPlugin{});
        app.addPlugin(aylo::plugins::animation::AnimationPlugin{});
        app.addPlugin(aylo::plugins::physics::PhysicsPlugin{
            aylo::plugins::physics::PhysicsSettings{.gravity3D = {0.0F, -9.81F, 0.0F},
                                                    .maxBodies = 32,
                                                    .maxBodyPairs = 128,
                                                    .maxContactConstraints = 128,
                                                    .tempAllocatorBytes = 4 * 1024 * 1024}});
        app.addPlugin(aylo::plugins::ragdoll::RagdollPlugin{});
    }

    [[nodiscard]] aylo::ecs::Components& components() { return app.getWorld().getComponents(); }

    /// @return An animator of the leg, its files asked for.
    Animator animator() {
        auto& resources = app.getWorld().getResources();
        return Animator{
            .skeleton = resources.getMut<aylo::plugins::animation::AnimationAssets>()->load("models/leg.glb"),
            .graph = resources.getMut<aylo::plugins::animation::AnimGraphAssets>()->load("leg.animgraph")};
    }

    /// @return The one entity with a Ragdoll, or a null one.
    [[nodiscard]] Entity character() {
        aylo::ecs::QueryState<const Ragdoll> ragdolls{components()};
        for (auto [entity, ragdoll] : ragdolls.iter(0)) {
            return entity;
        }
        return {};
    }

    /// @return Where the hip is drawn in the world, when there is a pose.
    [[nodiscard]] std::optional<glm::vec3> hip() {
        const Entity entity = character();
        const AnimatorPose* pose = components().get<AnimatorPose>(entity);
        const Transform3D* transform = components().get<Transform3D>(entity);
        if (pose == nullptr || transform == nullptr || pose->model.empty()) {
            return std::nullopt;
        }
        const auto place =
            aylo::plugins::ragdoll::placeOf(pose->model.at(pose->skeleton->skeleton.find("Hip").value()));
        return transform->position +
               (aylo::plugins::ragdoll::toQuaternion(transform->rotation) * (place.position * transform->scale));
    }
};

aylo::network::NetworkSettings networkSettings() {
    aylo::network::NetworkSettings settings;
    settings.port = 0;
    return settings;
}
}  // namespace

TEST(RagdollReplication, AClientDrawsTheServersRagdollAndItsWayBack) {
    Side server{RunMode::kServer};
    server.app.addPlugin(
        aylo::replication::server::ServerPlugin{networkSettings(), {.tickRate = kTickRate, .snapshotRate = kTickRate}});
    server.app.runFrame();  // Startup: opens the socket
    const auto port =
        server.app.getWorld().getResources().getMut<aylo::replication::server::ServerState>()->netServer().localPort();
    Side client{RunMode::kClient};
    client.app.addPlugin(aylo::replication::client::ClientPlugin{
        aylo::network::io::Address::resolve("127.0.0.1", port).value(), networkSettings()});
    static_cast<void>(server.app.getWorld().spawn(Transform3D{.position = {0.0F, -0.5F, 0.0F}},
                                                  aylo::plugins::physics::Collider3D{.size = {100.0F, 1.0F, 100.0F}}));
    const Entity leg = server.app.getWorld().spawn(Transform3D{}, server.animator(), Ragdoll{});

    const auto runUntil = [&](const std::function<bool()>& done) {
        const auto deadline = std::chrono::steady_clock::now() + 5s;
        while (std::chrono::steady_clock::now() < deadline) {
            server.app.runFrame();
            client.app.runFrame();
            // What a game does: the model of the character, and its transform, which here lags behind on purpose.
            const Entity seen = client.character();
            if (!seen.isNull() && client.components().get<Animator>(seen) == nullptr) {
                client.components().add(seen, client.animator());
                client.components().add(seen, Transform3D{.position = {0.5F, 0.0F, 0.0F}});
            }
            if (done()) {
                return true;
            }
            std::this_thread::sleep_for(1ms);
        }
        return false;
    };
    ASSERT_TRUE(runUntil([&] { return client.hip().has_value(); })) << "the client never got the character";

    *server.components().getMut<Ragdoll>(leg) = Ragdoll{.active = true, .velocity = {0.0F, 0.0F, 1.5F}};
    ASSERT_TRUE(runUntil([&] {
        const RagdollPose* pose = client.components().get<RagdollPose>(client.character());
        return pose != nullptr && !pose->rotations.empty();
    }));
    EXPECT_TRUE(runUntil([&] {
        const auto theirs = server.hip();
        const auto ours = client.hip();
        return theirs && ours && theirs->y < 0.5F && glm::distance(*theirs, *ours) < 0.02F;
    })) << "in the world, wherever the client's entity is";

    *server.components().getMut<Ragdoll>(leg) = Ragdoll{.active = false, .blend = 0.2F};
    EXPECT_TRUE(runUntil([&] {
        const auto ours = client.hip();
        return ours && glm::distance(*ours, glm::vec3{0.5F, 1.0F, 0.0F}) < 1e-3F;
    })) << "back on the client's own entity";

    const RagdollPose sent{.rotations = std::vector<glm::vec4>(12)};
    const aylo::ecs::ComponentInfo* info = server.components().getRegistry().find<RagdollPose>();
    ASSERT_NE(info, nullptr);
    const std::size_t bytes =
        aylo::replication::serialization::computeWireSize(info->type, std::as_bytes(std::span{&sent, 1}));
    std::cout << "[ ragdoll ] a RagdollPose of twelve bodies is " << bytes << " bytes\n";
    EXPECT_LE(bytes, 256U);
}
