/*
** EPITECH PROJECT, 2026
** aylo
** File description:
** ClientStateTests
*/

#include <gtest/gtest.h>

#include <chrono>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <optional>
#include <utility>
#include <vector>

#include "ServerFixtures.hpp"
#include "aylo/ecs/change/Tick.hpp"
#include "aylo/ecs/command/Commands.hpp"
#include "aylo/ecs/component/Components.hpp"
#include "aylo/ecs/entity/Entity.hpp"
#include "aylo/ecs/hierarchy/Children.hpp"
#include "aylo/ecs/hierarchy/Parent.hpp"
#include "aylo/ecs/type/String.hpp"
#include "aylo/ecs/world/World.hpp"
#include "aylo/network/NetworkSettings.hpp"
#include "aylo/network/Types.hpp"
#include "aylo/network/bytes/ByteWriter.hpp"
#include "aylo/network/client/ClientEvent.hpp"
#include "aylo/network/io/Address.hpp"
#include "aylo/replication/MessageType.hpp"
#include "aylo/replication/ReplicationSettings.hpp"
#include "aylo/replication/client/ClientCalls.hpp"
#include "aylo/replication/client/ClientState.hpp"
#include "aylo/replication/component/NetworkId.hpp"
#include "aylo/replication/component/Owner.hpp"
#include "aylo/replication/component/PlayerInput.hpp"
#include "aylo/replication/input/InputKind.hpp"
#include "aylo/replication/input/InputLayout.hpp"
#include "aylo/replication/input/InputMessage.hpp"
#include "aylo/replication/manifest/Manifest.hpp"
#include "aylo/replication/snapshot/Snapshot.hpp"

namespace {
namespace snapshot = aylo::replication::snapshot;
namespace network = aylo::network;
using aylo::ecs::Commands;
using aylo::ecs::Entity;
using aylo::ecs::Presence;
using aylo::ecs::ReplicationMode;
using aylo::ecs::World;
using aylo::replication::MessageType;
using aylo::replication::ReplicationSettings;
using aylo::replication::client::ClientState;
using aylo::replication::client::ConnectionStatus;
using aylo::replication::client::ManifestStatus;
using aylo::replication::component::NetworkId;
using aylo::replication::component::Owner;
using aylo::replication::component::PlayerInput;
using aylo::replication::input::InputKind;
using aylo::replication::input::InputLayout;
using aylo::replication::manifest::Manifest;
using aylo::test::server::Follow;
using aylo::test::server::Position;

/// @brief A component with a string, which takes a different number of bytes on the wire for each value.
struct Named {
    aylo::ecs::String name;
    std::uint8_t level{0};
};
AYLO_ECS_COMPONENT(Named, "test.client.Named", name, level);

/// @brief A component the client shows blended between snapshots.
struct Glide {
    float x{0.F};
};
AYLO_ECS_COMPONENT(Glide, "test.client.Glide", x);

constexpr ReplicationSettings kServerSettings{.tickRate = 30, .snapshotRate = 15, .reconnectionGraceSeconds = 7};

/// @brief Registers the components both sides of the tests have.
void registerComponents(World& world, const bool withFollow = true) {
    auto& components = world.getComponents();
    static_cast<void>(
        components.registerType<NetworkId>({.presence = Presence::kBoth, .replication = ReplicationMode::kNone}));
    static_cast<void>(
        components.registerType<Owner>({.presence = Presence::kBoth, .replication = ReplicationMode::kEveryChange}));
    static_cast<void>(
        components.registerType<Position>({.presence = Presence::kBoth, .replication = ReplicationMode::kEveryChange}));
    static_cast<void>(components.registerType<aylo::ecs::Parent>(
        {.presence = Presence::kBoth, .replication = ReplicationMode::kEveryChange}));
    static_cast<void>(components.registerType<aylo::test::server::Cargo>(
        {.presence = Presence::kBoth, .replication = ReplicationMode::kEveryChange}));
    if (withFollow) {
        static_cast<void>(components.registerType<Follow>(
            {.presence = Presence::kBoth, .replication = ReplicationMode::kEveryChange}));
    }
    static_cast<void>(components.registerType<Glide>(
        {.presence = Presence::kBoth, .replication = ReplicationMode::kEveryChange, .interpolated = true}));
}

/// @return The layout both sides share.
InputLayout makeLayout() {
    InputLayout layout;
    layout.add("fire", InputKind::kButton);
    layout.add("move", InputKind::kAxis);
    return layout;
}

/// @return The event of a message of the server.
network::client::ClientEvent serverMessage(network::Bytes payload) {
    return network::client::ServerMessage{.channel = network::Channel::kUnreliable, .payload = std::move(payload)};
}

/// @return The wire bytes of a Position.
network::Bytes positionBytes(const float x, const float y) {
    network::Bytes bytes(2 * sizeof(float));
    network::bytes::ByteWriter writer{bytes};
    writer.writeF32(x);
    writer.writeF32(y);
    return bytes;
}

/// @return The wire bytes of a u32 (a Follow, an Owner).
network::Bytes u32Bytes(const std::uint32_t value) {
    network::Bytes bytes(sizeof(std::uint32_t));
    network::bytes::ByteWriter writer{bytes};
    writer.writeU32(value);
    return bytes;
}

/// @brief A client state in a world that has the components of the server, fed with events by hand: no App, no socket.
class ClientStateTest : public ::testing::Test {
  protected:
    ClientStateTest()
        : _address{network::io::Address::resolve("127.0.0.1", 9).value()},
          _state{_address, network::NetworkSettings{}, _world} {
        registerComponents(_world);
        _layout = makeLayout();
        _positionId = _world.getComponents().find("test.server.Position").value();
        _followId = _world.getComponents().find("test.server.Follow").value();
        _ownerId = _world.getComponents().find("net.Owner").value();
        _parentId = _world.getComponents().find("aylo.Parent").value();
        _cargoId = _world.getComponents().find("test.server.Cargo").value();
    }

    /// @brief Gives the state the manifest of the world.
    void accept() {
        _layout.freeze();
        const Manifest manifest = Manifest::build(_world, _layout);
        for (network::Bytes& message : manifest.encode(kServerSettings)) {
            _state.handle(serverMessage(std::move(message)), _layout, _commands);
        }
    }

    /// @return The short id of a component of the manifest.
    [[nodiscard]] std::uint16_t shortId(const aylo::ecs::ComponentId id) const {
        return Manifest::build(_world, _layout).toShort(id).value();
    }

    [[nodiscard]] snapshot::ComponentValue position(const float x, const float y) const {
        return {.shortId = shortId(_positionId), .bytes = positionBytes(x, y)};
    }

    [[nodiscard]] snapshot::ComponentValue follow(const std::uint32_t target) const {
        return {.shortId = shortId(_followId), .bytes = u32Bytes(target)};
    }

    /// @return A Cargo on the wire: its items, the NetworkIds of its crew and its weight.
    [[nodiscard]] snapshot::ComponentValue cargo(const std::vector<std::uint32_t>& items,
                                                 const std::vector<std::uint32_t>& crew, const float weight) const {
        network::Bytes bytes(sizeof(std::uint16_t) * 2 + (items.size() + crew.size() + 1) * sizeof(std::uint32_t));
        network::bytes::ByteWriter writer{bytes};
        writer.writeU16(static_cast<std::uint16_t>(items.size()));
        for (const std::uint32_t item : items) {
            writer.writeU32(item);
        }
        writer.writeU16(static_cast<std::uint16_t>(crew.size()));
        for (const std::uint32_t member : crew) {
            writer.writeU32(member);
        }
        writer.writeF32(weight);
        return {.shortId = shortId(_cargoId), .bytes = std::move(bytes), .lengthPrefixed = true};
    }

    [[nodiscard]] snapshot::ComponentValue parent(const std::uint32_t target) const {
        return {.shortId = shortId(_parentId), .bytes = u32Bytes(target)};
    }

    /// @return The children of an entity, empty if it has none.
    [[nodiscard]] std::vector<Entity> childrenOf(const Entity entity) const {
        const aylo::ecs::Children* children = _world.getComponents().get<aylo::ecs::Children>(entity);
        return children != nullptr ? children->entities : std::vector<Entity>{};
    }

    [[nodiscard]] snapshot::ComponentValue owner(const std::uint32_t client) const {
        return {.shortId = shortId(_ownerId), .bytes = u32Bytes(client)};
    }

    /// @brief Applies a snapshot given as a structure, then flushes the commands.
    bool apply(const snapshot::Snapshot& body) {
        const bool applied = _state.applySnapshot(snapshot::encode(body).value(), _commands);
        _commands.flush();
        return applied;
    }

    /// @return The Position of an entity, if it has one.
    [[nodiscard]] const Position* positionOf(const Entity entity) const {
        return _world.getComponents().get<Position>(entity);
    }

    /// @return The number of entities with a NetworkId.
    [[nodiscard]] std::size_t countTracked() const {
        std::size_t count = 0;
        for (std::uint32_t id = 1; id <= 20; ++id) {
            count += _state.find(id) == Entity{} ? 0 : 1;
        }
        return count;
    }

    World _world;
    InputLayout _layout;
    network::io::Address _address;
    Commands _commands{_world};
    ClientState _state;
    aylo::ecs::ComponentId _positionId{};
    aylo::ecs::ComponentId _followId{};
    aylo::ecs::ComponentId _ownerId{};
    aylo::ecs::ComponentId _parentId{};
    aylo::ecs::ComponentId _cargoId{};
};
}  // namespace

TEST_F(ClientStateTest, StartsWaitingForTheManifest) {
    EXPECT_EQ(_state.manifestStatus(), ManifestStatus::kWaiting);
    EXPECT_EQ(_state.connectionStatus(), ConnectionStatus::kIdle);
    EXPECT_TRUE(_state.mismatch().empty());
    EXPECT_EQ(_state.find(1), Entity{});
    EXPECT_FALSE(_state.localPlayer());
}

TEST_F(ClientStateTest, AcceptsTheManifestOfTheSameWorld) {
    accept();
    EXPECT_EQ(_state.manifestStatus(), ManifestStatus::kAccepted);
    EXPECT_TRUE(_state.mismatch().empty());
    EXPECT_EQ(_state.serverSettings(), kServerSettings);
    EXPECT_TRUE(_layout.isFrozen());
}

TEST_F(ClientStateTest, RefusesTheManifestOfAnotherWorld) {
    World other;
    registerComponents(other, false);
    InputLayout layout = makeLayout();
    layout.freeze();
    for (network::Bytes& message : Manifest::build(other, layout).encode(kServerSettings)) {
        _state.handle(serverMessage(std::move(message)), _layout, _commands);
    }
    EXPECT_EQ(_state.manifestStatus(), ManifestStatus::kMismatch);
    EXPECT_NE(_state.mismatch().find("test.server.Follow"), std::string_view::npos);
}

TEST_F(ClientStateTest, DropsAMalformedManifestMessage) {
    _state.handle(serverMessage({static_cast<std::byte>(MessageType::kManifestComponent)}), _layout, _commands);
    _state.handle(serverMessage({}), _layout, _commands);
    _state.handle(serverMessage({static_cast<std::byte>(0x7F)}), _layout, _commands);
    EXPECT_EQ(_state.droppedCount(), 3U);
    EXPECT_EQ(_state.manifestStatus(), ManifestStatus::kWaiting);
}

TEST_F(ClientStateTest, DropsSnapshotsBeforeTheManifestIsAccepted) {
    EXPECT_FALSE(apply({.tick = 1, .spawns = {{.networkId = 1, .components = {position(1.F, 2.F)}}}}));
    EXPECT_EQ(_state.find(1), Entity{});
    EXPECT_EQ(_state.staleCount(), 1U);
    EXPECT_EQ(_state.lastAppliedTick(), 0U);
}

TEST_F(ClientStateTest, IgnoresInputsBeforeTheManifestIsAccepted) {
    _state.setInput(PlayerInput{.buttons = 1});
    EXPECT_FALSE(_state.nextInputMessage(_layout));
}

TEST_F(ClientStateTest, AppliesASnapshotToAnEmptyWorld) {
    accept();
    ASSERT_TRUE(apply({.tick = 4,
                       .lastProcessedInput = 9,
                       .spawns = {{.networkId = 1, .components = {position(1.F, 2.F)}},
                                  {.networkId = 5, .components = {position(3.F, 4.F)}}}}));
    const Entity first = _state.find(1);
    const Entity second = _state.find(5);
    ASSERT_NE(first, Entity{});
    ASSERT_NE(second, Entity{});
    EXPECT_NE(first, second);
    ASSERT_NE(positionOf(first), nullptr);
    EXPECT_FLOAT_EQ(positionOf(first)->y, 2.F);
    EXPECT_FLOAT_EQ(positionOf(second)->x, 3.F);
    EXPECT_EQ(_world.getComponents().get<NetworkId>(second)->value, 5U);
    EXPECT_EQ(_state.lastAppliedTick(), 4U);
    EXPECT_EQ(_state.lastProcessedInput(), 9U);
}

TEST_F(ClientStateTest, AppliesAComponentWithAString) {
    static_cast<void>(_world.getComponents().registerType<Named>(
        {.presence = Presence::kBoth, .replication = ReplicationMode::kEveryChange}));
    accept();
    const std::uint16_t namedShort = shortId(_world.getComponents().find("test.client.Named").value());
    const network::Bytes ana{std::byte{3}, std::byte{'A'}, std::byte{'n'}, std::byte{'a'}, std::byte{7}};
    const network::Bytes nobody{std::byte{0}, std::byte{2}};

    ASSERT_TRUE(apply(
        {.tick = 1,
         .spawns = {
             {.networkId = 1, .components = {{.shortId = namedShort, .bytes = ana, .lengthPrefixed = true}}},
             {.networkId = 2,
              .components = {{.shortId = namedShort, .bytes = nobody, .lengthPrefixed = true}, position(5.F, 6.F)}}}}));

    const Named* first = _world.getComponents().get<Named>(_state.find(1));
    const Named* second = _world.getComponents().get<Named>(_state.find(2));
    ASSERT_NE(first, nullptr);
    ASSERT_NE(second, nullptr);
    EXPECT_EQ(first->name.view(), "Ana");
    EXPECT_EQ(first->level, 7);
    EXPECT_TRUE(second->name.empty());
    EXPECT_EQ(second->level, 2);
    EXPECT_FLOAT_EQ(positionOf(_state.find(2))->x, 5.F);
}

TEST_F(ClientStateTest, DropsASnapshotWhoseStringIsCutShort) {
    static_cast<void>(_world.getComponents().registerType<Named>(
        {.presence = Presence::kBoth, .replication = ReplicationMode::kEveryChange}));
    accept();
    const std::uint16_t namedShort = shortId(_world.getComponents().find("test.client.Named").value());
    // The string announces 9 bytes and the value holds 3.
    const network::Bytes broken{std::byte{9}, std::byte{'A'}, std::byte{'n'}};

    EXPECT_FALSE(
        apply({.tick = 1,
               .spawns = {{.networkId = 1,
                           .components = {{.shortId = namedShort, .bytes = broken, .lengthPrefixed = true}}}}}));
    EXPECT_EQ(_state.find(1), Entity{});
}

TEST_F(ClientStateTest, DropsASnapshotThatIsNotNewer) {
    accept();
    ASSERT_TRUE(apply({.tick = 5, .spawns = {{.networkId = 1, .components = {position(1.F, 1.F)}}}}));
    EXPECT_FALSE(apply({.tick = 5, .updates = {{.networkId = 1, .components = {position(9.F, 9.F)}}}}));
    EXPECT_FALSE(apply({.tick = 3, .updates = {{.networkId = 1, .components = {position(9.F, 9.F)}}}}));
    EXPECT_FLOAT_EQ(positionOf(_state.find(1))->x, 1.F);
    EXPECT_EQ(_state.lastAppliedTick(), 5U);
    EXPECT_EQ(_state.staleCount(), 2U);
}

TEST_F(ClientStateTest, LetsTwoEntitiesOfTheSameSnapshotReferToEachOther) {
    accept();
    ASSERT_TRUE(
        apply({.tick = 1,
               .spawns = {{.networkId = 1, .components = {follow(2)}}, {.networkId = 2, .components = {follow(1)}}}}));
    const Entity first = _state.find(1);
    const Entity second = _state.find(2);
    ASSERT_NE(first, Entity{});
    ASSERT_NE(second, Entity{});
    EXPECT_EQ(_world.getComponents().get<Follow>(first)->target, second);
    EXPECT_EQ(_world.getComponents().get<Follow>(second)->target, first);
}

TEST_F(ClientStateTest, LinksAChildListedBeforeItsParent) {
    accept();
    ASSERT_TRUE(apply(
        {.tick = 1, .spawns = {{.networkId = 1, .components = {parent(2)}}, {.networkId = 2, .components = {}}}}));
    EXPECT_EQ(_world.getComponents().get<aylo::ecs::Parent>(_state.find(1))->entity, _state.find(2));
    EXPECT_EQ(childrenOf(_state.find(2)), std::vector<Entity>{_state.find(1)});
}

TEST_F(ClientStateTest, LinksAChildOnceASnapshotBringsItsParent) {
    accept();
    ASSERT_TRUE(apply({.tick = 1, .spawns = {{.networkId = 1, .components = {parent(2)}}}}));
    EXPECT_FALSE(_world.getComponents().has<aylo::ecs::Parent>(_state.find(1)));
    ASSERT_TRUE(apply({.tick = 2,
                       .spawns = {{.networkId = 2, .components = {}}},
                       .updates = {{.networkId = 1, .components = {parent(2)}}}}));
    EXPECT_EQ(childrenOf(_state.find(2)), std::vector<Entity>{_state.find(1)});
}

TEST_F(ClientStateTest, KeepsTheOrderOfChildrenWhenSnapshotsRepeatTheirParent) {
    accept();
    ASSERT_TRUE(apply({.tick = 1,
                       .spawns = {{.networkId = 1, .components = {}},
                                  {.networkId = 2, .components = {parent(1)}},
                                  {.networkId = 3, .components = {parent(1)}}}}));
    const std::vector<Entity> expected{_state.find(2), _state.find(3)};
    ASSERT_TRUE(
        apply({.tick = 2,
               .updates = {{.networkId = 3, .components = {parent(1)}}, {.networkId = 2, .components = {parent(1)}}}}));
    EXPECT_EQ(childrenOf(_state.find(1)), expected);
}

TEST_F(ClientStateTest, MovesAChildToTheParentASnapshotGivesIt) {
    accept();
    ASSERT_TRUE(apply({.tick = 1,
                       .spawns = {{.networkId = 1, .components = {}},
                                  {.networkId = 2, .components = {}},
                                  {.networkId = 3, .components = {parent(1)}}}}));
    ASSERT_TRUE(apply({.tick = 2, .updates = {{.networkId = 3, .components = {parent(2)}}}}));
    EXPECT_TRUE(childrenOf(_state.find(1)).empty());
    EXPECT_EQ(childrenOf(_state.find(2)), std::vector<Entity>{_state.find(3)});
}

TEST_F(ClientStateTest, DetachesAChildWhoseParentIsRemoved) {
    accept();
    ASSERT_TRUE(apply(
        {.tick = 1, .spawns = {{.networkId = 1, .components = {}}, {.networkId = 2, .components = {parent(1)}}}}));
    ASSERT_TRUE(apply({.tick = 2, .removals = {{.networkId = 2, .shortId = shortId(_parentId)}}}));
    EXPECT_FALSE(_world.getComponents().has<aylo::ecs::Parent>(_state.find(2)));
    EXPECT_TRUE(childrenOf(_state.find(1)).empty());
}

TEST_F(ClientStateTest, DespawnsAChildWithItsParentWhateverTheOrderOfDespawns) {
    accept();
    ASSERT_TRUE(apply({.tick = 1,
                       .spawns = {{.networkId = 1, .components = {}},
                                  {.networkId = 2, .components = {parent(1)}},
                                  {.networkId = 3, .components = {parent(1)}}}}));
    const Entity child = _state.find(2);
    const Entity other = _state.find(3);
    ASSERT_TRUE(apply({.tick = 2, .despawns = {1, 2}}));
    EXPECT_FALSE(_world.isAlive(child));
    EXPECT_FALSE(_world.isAlive(other));
}

TEST_F(ClientStateTest, RespawnsAChildAfterACascadeTheServerDidNotSend) {
    accept();
    ASSERT_TRUE(apply(
        {.tick = 1, .spawns = {{.networkId = 1, .components = {}}, {.networkId = 2, .components = {parent(1)}}}}));
    ASSERT_TRUE(apply({.tick = 2, .despawns = {1}}));
    ASSERT_TRUE(apply({.tick = 3, .spawns = {{.networkId = 2, .components = {}}}}));
    EXPECT_TRUE(_world.isAlive(_state.find(2)));
}

TEST_F(ClientStateTest, AppliesAComponentWithLists) {
    accept();
    ASSERT_TRUE(apply({.tick = 1,
                       .spawns = {{.networkId = 1, .components = {cargo({4, 5}, {2, 77}, 1.5F)}},
                                  {.networkId = 2, .components = {}}}}));
    const auto* received = _world.getComponents().get<aylo::test::server::Cargo>(_state.find(1));
    ASSERT_NE(received, nullptr);
    EXPECT_EQ(received->items, (std::vector<std::uint32_t>{4, 5}));
    EXPECT_EQ(received->crew, std::vector<Entity>{_state.find(2)});  // 77 is not known here
    EXPECT_FLOAT_EQ(received->weight, 1.5F);
}

TEST_F(ClientStateTest, ReplacesAListThatChanged) {
    accept();
    ASSERT_TRUE(apply({.tick = 1, .spawns = {{.networkId = 1, .components = {cargo({1, 2, 3}, {}, 0.F)}}}}));
    ASSERT_TRUE(apply({.tick = 2, .updates = {{.networkId = 1, .components = {cargo({9}, {}, 2.F)}}}}));
    const auto* received = _world.getComponents().get<aylo::test::server::Cargo>(_state.find(1));
    ASSERT_NE(received, nullptr);
    EXPECT_EQ(received->items, std::vector<std::uint32_t>{9});
    EXPECT_FLOAT_EQ(received->weight, 2.F);
}

TEST_F(ClientStateTest, DropsASnapshotWithABadListAndAppliesNothing) {
    accept();
    snapshot::ComponentValue lying = cargo({1}, {}, 0.F);
    lying.bytes.at(0) = std::byte{0xFF};  // announces more values than the bytes hold
    lying.bytes.at(1) = std::byte{0xFF};
    EXPECT_FALSE(apply({.tick = 1, .spawns = {{.networkId = 1, .components = {std::move(lying)}}}}));
    EXPECT_EQ(_state.find(1), Entity{});
}

TEST_F(ClientStateTest, ReadsAnUnknownReferenceAsTheNullEntity) {
    accept();
    ASSERT_TRUE(apply({.tick = 1, .spawns = {{.networkId = 1, .components = {follow(77)}}}}));
    EXPECT_EQ(_world.getComponents().get<Follow>(_state.find(1))->target, Entity{});
}

TEST_F(ClientStateTest, OverwritesComponentsOfKnownEntitiesAndAddsMissingOnes) {
    accept();
    ASSERT_TRUE(apply({.tick = 1, .spawns = {{.networkId = 1, .components = {position(1.F, 1.F)}}}}));
    ASSERT_TRUE(apply({.tick = 2,
                       .updates = {{.networkId = 1, .components = {position(7.F, 8.F), follow(1)}},
                                   {.networkId = 99, .components = {position(1.F, 1.F)}}}}));
    const Entity entity = _state.find(1);
    EXPECT_FLOAT_EQ(positionOf(entity)->x, 7.F);
    EXPECT_EQ(_world.getComponents().get<Follow>(entity)->target, entity);
    EXPECT_EQ(_state.find(99), Entity{});
}

TEST_F(ClientStateTest, RespawnsAnEntityTheClientDestroyed) {
    accept();
    ASSERT_TRUE(apply({.tick = 1, .spawns = {{.networkId = 1, .components = {position(1.F, 1.F)}}}}));
    const Entity first = _state.find(1);
    ASSERT_TRUE(_world.despawn(first));
    ASSERT_TRUE(apply({.tick = 2, .spawns = {{.networkId = 1, .components = {position(2.F, 2.F)}}}}));
    EXPECT_NE(_state.find(1), first);
    EXPECT_FLOAT_EQ(positionOf(_state.find(1))->x, 2.F);
}

TEST_F(ClientStateTest, RemovesComponentsAndDespawnsEntities) {
    accept();
    ASSERT_TRUE(apply({.tick = 1,
                       .spawns = {{.networkId = 1, .components = {position(1.F, 1.F), follow(2)}},
                                  {.networkId = 2, .components = {position(2.F, 2.F)}}}}));
    const Entity first = _state.find(1);
    const Entity second = _state.find(2);
    ASSERT_TRUE(apply({.tick = 2,
                       .removals = {{.networkId = 1, .shortId = shortId(_followId)},
                                    {.networkId = 42, .shortId = shortId(_followId)}},
                       .despawns = {2, 43}}));
    EXPECT_TRUE(_world.getComponents().has<Position>(first));
    EXPECT_FALSE(_world.getComponents().has<Follow>(first));
    EXPECT_FALSE(_world.isAlive(second));
    EXPECT_EQ(_state.find(2), Entity{});
    EXPECT_EQ(_state.find(1), first);
}

TEST_F(ClientStateTest, ACompleteSnapshotRemovesWhatItDoesNotList) {
    accept();
    ASSERT_TRUE(apply({.tick = 1,
                       .spawns = {{.networkId = 1, .components = {position(1.F, 1.F), follow(1)}},
                                  {.networkId = 2, .components = {position(2.F, 2.F)}}}}));
    const Entity first = _state.find(1);
    const Entity second = _state.find(2);
    ASSERT_TRUE(apply(
        {.tick = 2, .flags = snapshot::kComplete, .spawns = {{.networkId = 1, .components = {position(3.F, 3.F)}}}}));
    EXPECT_FALSE(_world.isAlive(second));
    EXPECT_EQ(_state.find(2), Entity{});
    EXPECT_TRUE(_world.getComponents().has<Position>(first));
    EXPECT_FALSE(_world.getComponents().has<Follow>(first));
    EXPECT_FLOAT_EQ(positionOf(first)->x, 3.F);
}

TEST_F(ClientStateTest, AnIncompleteSnapshotKeepsWhatItDoesNotList) {
    accept();
    ASSERT_TRUE(apply({.tick = 1,
                       .spawns = {{.networkId = 1, .components = {position(1.F, 1.F), follow(1)}},
                                  {.networkId = 2, .components = {position(2.F, 2.F)}}}}));
    ASSERT_TRUE(apply({.tick = 2, .spawns = {{.networkId = 1, .components = {position(3.F, 3.F)}}}}));
    EXPECT_NE(_state.find(2), Entity{});
    EXPECT_TRUE(_world.getComponents().has<Follow>(_state.find(1)));
}

namespace {
/// @return A part of a complete snapshot of `tick`.
snapshot::Snapshot partOf(const std::uint32_t tick, const std::uint8_t part, const std::uint8_t count,
                          std::vector<snapshot::SpawnRecord> spawns) {
    return {.tick = tick,
            .flags = snapshot::kPart | snapshot::kComplete,
            .part = part,
            .partCount = count,
            .spawns = std::move(spawns)};
}
}  // namespace

TEST_F(ClientStateTest, ThePartsOfACompleteSnapshotRemoveWhatNoneListsOnceAllAreIn) {
    accept();
    ASSERT_TRUE(apply({.tick = 1,
                       .spawns = {{.networkId = 1, .components = {position(1.F, 1.F)}},
                                  {.networkId = 2, .components = {position(2.F, 2.F)}},
                                  {.networkId = 3, .components = {position(3.F, 3.F), follow(1)}}}}));
    const Entity second = _state.find(2);
    const Entity third = _state.find(3);

    ASSERT_TRUE(apply(partOf(2, 0, 2, {{.networkId = 1, .components = {position(5.F, 5.F)}}})));
    EXPECT_TRUE(_world.isAlive(second));  // the other part may list it
    EXPECT_TRUE(_world.isAlive(third));
    EXPECT_FLOAT_EQ(positionOf(_state.find(1))->x, 5.F);

    ASSERT_TRUE(apply(partOf(2, 1, 2, {{.networkId = 3, .components = {position(6.F, 6.F)}}})));
    EXPECT_FALSE(_world.isAlive(second));
    EXPECT_EQ(_state.find(2), Entity{});
    EXPECT_TRUE(_world.isAlive(third));
    EXPECT_FLOAT_EQ(positionOf(third)->x, 6.F);
    EXPECT_FALSE(_world.getComponents().has<Follow>(third));  // its record lists all its components
    EXPECT_EQ(_state.lastAppliedTick(), 2U);
}

TEST_F(ClientStateTest, PartsApplyInAnyOrderAndEachOnce) {
    accept();
    ASSERT_TRUE(apply(partOf(4, 1, 2, {{.networkId = 2, .components = {position(2.F, 2.F)}}})));
    ASSERT_TRUE(apply(partOf(4, 0, 2, {{.networkId = 1, .components = {position(1.F, 1.F)}}})));
    EXPECT_NE(_state.find(1), Entity{});
    EXPECT_NE(_state.find(2), Entity{});

    EXPECT_FALSE(apply(partOf(4, 1, 2, {{.networkId = 2, .components = {position(9.F, 9.F)}}})));
    EXPECT_FALSE(apply(partOf(4, 0, 3, {{.networkId = 2, .components = {position(9.F, 9.F)}}})));
    EXPECT_FALSE(apply({.tick = 4, .spawns = {{.networkId = 2, .components = {position(9.F, 9.F)}}}}));
    EXPECT_FLOAT_EQ(positionOf(_state.find(2))->x, 2.F);
    EXPECT_EQ(_state.staleCount(), 3U);
}

TEST_F(ClientStateTest, ALostPartRemovesNothingAndALatePartIsStale) {
    accept();
    ASSERT_TRUE(apply({.tick = 1,
                       .spawns = {{.networkId = 1, .components = {position(1.F, 1.F)}},
                                  {.networkId = 2, .components = {position(2.F, 2.F)}}}}));
    ASSERT_TRUE(apply(partOf(2, 0, 2, {{.networkId = 1, .components = {position(3.F, 3.F)}}})));
    ASSERT_TRUE(apply(partOf(3, 0, 2, {{.networkId = 1, .components = {position(4.F, 4.F)}}})));
    EXPECT_NE(_state.find(2), Entity{});  // part 1 of tick 2 never came: nothing is removed

    EXPECT_FALSE(apply(partOf(2, 1, 2, {{.networkId = 2, .components = {position(9.F, 9.F)}}})));
    ASSERT_TRUE(apply(partOf(3, 1, 2, {{.networkId = 2, .components = {position(5.F, 5.F)}}})));
    EXPECT_FLOAT_EQ(positionOf(_state.find(2))->x, 5.F);
    EXPECT_FLOAT_EQ(positionOf(_state.find(1))->x, 4.F);
}

TEST_F(ClientStateTest, ThePartsOfAnIncompleteSnapshotRemoveNothing) {
    accept();
    ASSERT_TRUE(apply({.tick = 1,
                       .spawns = {{.networkId = 1, .components = {position(1.F, 1.F), follow(1)}},
                                  {.networkId = 2, .components = {position(2.F, 2.F)}}}}));
    ASSERT_TRUE(apply({.tick = 2,
                       .flags = snapshot::kPart,
                       .part = 0,
                       .partCount = 2,
                       .spawns = {{.networkId = 1, .components = {position(3.F, 3.F)}}}}));
    ASSERT_TRUE(apply({.tick = 2, .flags = snapshot::kPart, .part = 1, .partCount = 2}));
    EXPECT_NE(_state.find(2), Entity{});
    EXPECT_TRUE(_world.getComponents().has<Follow>(_state.find(1)));
}

TEST_F(ClientStateTest, AReferenceToAnEntityOfALaterPartIsSetOnceAllAreIn) {
    accept();
    ASSERT_TRUE(apply(
        partOf(2, 0, 3, {{.networkId = 1, .components = {position(1.F, 1.F), cargo({}, {2, 3}, 4.F), follow(3)}}})));
    ASSERT_TRUE(apply(partOf(2, 2, 3, {{.networkId = 3, .components = {position(3.F, 3.F)}}})));
    EXPECT_EQ(_world.getComponents().get<Follow>(_state.find(1))->target, Entity{});
    ASSERT_TRUE(apply(partOf(2, 1, 3, {{.networkId = 2, .components = {position(2.F, 2.F)}}})));
    EXPECT_EQ(_world.getComponents().get<Follow>(_state.find(1))->target, _state.find(3));
    const auto* cargoOf = _world.getComponents().get<aylo::test::server::Cargo>(_state.find(1));
    EXPECT_EQ(cargoOf->crew, (std::vector<Entity>{_state.find(2), _state.find(3)}));
}

TEST_F(ClientStateTest, APartConfirmsAnInputOnlyWithThePlayerOrOnceAllAreIn) {
    accept();
    _state.handle(network::client::ConnectionAccepted{.client = 7}, _layout, _commands);
    ASSERT_TRUE(apply({.tick = 1,
                       .lastProcessedInput = 1,
                       .spawns = {{.networkId = 1, .components = {position(0.F, 0.F)}},
                                  {.networkId = 2, .components = {owner(7)}}}}));
    const auto part = [&](const std::uint32_t tick, const std::uint8_t index, const std::uint32_t input,
                          std::vector<snapshot::SpawnRecord> spawns) {
        snapshot::Snapshot body = partOf(tick, index, 2, std::move(spawns));
        body.lastProcessedInput = input;
        return apply(body);
    };
    ASSERT_TRUE(part(2, 0, 5, {{.networkId = 1, .components = {position(1.F, 0.F)}}}));
    EXPECT_EQ(_state.lastProcessedInput(), 1U) << "the player still is where input 1 left it";
    ASSERT_TRUE(part(2, 1, 5, {{.networkId = 2, .components = {owner(7)}}}));
    EXPECT_EQ(_state.lastProcessedInput(), 5U);
    ASSERT_TRUE(part(3, 1, 6, {{.networkId = 2, .components = {owner(7)}}}));
    EXPECT_EQ(_state.lastProcessedInput(), 6U) << "the player's own part is enough";
}

TEST_F(ClientStateTest, AMalformedSnapshotAtAnyTruncationChangesNothing) {
    accept();
    ASSERT_TRUE(apply({.tick = 1, .spawns = {{.networkId = 1, .components = {position(1.F, 1.F)}}}}));
    const network::Bytes whole = snapshot::encode({.tick = 2,
                                                   .flags = snapshot::kComplete,
                                                   .spawns = {{.networkId = 1, .components = {position(5.F, 5.F)}},
                                                              {.networkId = 2, .components = {follow(1)}}},
                                                   .updates = {{.networkId = 1, .components = {follow(2)}}},
                                                   .removals = {{.networkId = 1, .shortId = shortId(_followId)}},
                                                   .despawns = {7}})
                                     .value();
    for (std::size_t length = 0; length < whole.size(); ++length) {
        const network::Bytes truncated{whole.begin(), whole.begin() + static_cast<std::ptrdiff_t>(length)};
        EXPECT_FALSE(_state.applySnapshot(truncated, _commands)) << "length " << length;
        EXPECT_EQ(_commands.getCount(), 0U) << "length " << length;
    }
    EXPECT_EQ(_state.lastAppliedTick(), 1U);
    EXPECT_EQ(_state.find(2), Entity{});
    EXPECT_FLOAT_EQ(positionOf(_state.find(1))->x, 1.F);
}

TEST_F(ClientStateTest, ASnapshotWithAnInvalidValueChangesNothing) {
    accept();
    ASSERT_TRUE(apply({.tick = 1, .spawns = {{.networkId = 1, .components = {position(1.F, 1.F)}}}}));
    const float nan = std::numeric_limits<float>::quiet_NaN();
    EXPECT_FALSE(
        _state.applySnapshot(snapshot::encode({.tick = 2,
                                               .spawns = {{.networkId = 2, .components = {position(1.F, 1.F)}}},
                                               .updates = {{.networkId = 1, .components = {position(nan, 0.F)}}}})
                                 .value(),
                             _commands));
    EXPECT_EQ(_commands.getCount(), 0U);
    EXPECT_EQ(_state.find(2), Entity{});
    EXPECT_EQ(_state.lastAppliedTick(), 1U);
    EXPECT_FALSE(_state.applySnapshot({}, _commands));
    EXPECT_FALSE(_state.applySnapshot(network::Bytes{static_cast<std::byte>(MessageType::kSnapshot)}, _commands));
}

TEST_F(ClientStateTest, SendsTheLastThreeInputsAndTheLastAppliedTick) {
    accept();
    ASSERT_TRUE(apply({.tick = 12}));
    PlayerInput input{.buttons = 1};
    input.axes[0] = 0.5F;
    _state.setInput(input);
    std::vector<std::uint32_t> sequences;
    for (int frame = 1; frame <= 4; ++frame) {
        ASSERT_TRUE(_state.sampleInput());  // a fixed tick numbers it
        const auto message = aylo::replication::input::decodeInput(_state.nextInputMessage(_layout).value(), _layout);
        ASSERT_TRUE(message);
        EXPECT_EQ(message->lastAppliedSnapshot, 12U);
        sequences.clear();
        for (const auto& sample : message->inputs) {
            sequences.push_back(sample.sequence);
            EXPECT_EQ(sample.buttons, 1U);
            EXPECT_NEAR(sample.axes[0], 0.5F, 0.001F);
        }
        const std::size_t expected = frame < 3 ? static_cast<std::size_t>(frame) : 3;
        ASSERT_EQ(sequences.size(), expected);
        EXPECT_EQ(sequences.back(), static_cast<std::uint32_t>(frame));
        EXPECT_EQ(sequences.front(), static_cast<std::uint32_t>(frame) - static_cast<std::uint32_t>(expected) + 1);
    }
}

TEST_F(ClientStateTest, SendsTheNeutralInputWhenTheGameGaveNone) {
    accept();
    ASSERT_TRUE(_state.sampleInput());
    const auto message = aylo::replication::input::decodeInput(_state.nextInputMessage(_layout).value(), _layout);
    ASSERT_TRUE(message);
    ASSERT_EQ(message->inputs.size(), 1U);
    EXPECT_EQ(message->inputs.front().buttons, 0U);
}

TEST_F(ClientStateTest, SendsAnInputOnlyOnceAFixedTickNumberedIt) {
    accept();
    EXPECT_FALSE(_state.nextInputMessage(_layout));  // a frame with no fixed tick: nothing new to send
    ASSERT_TRUE(_state.sampleInput());
    ASSERT_TRUE(_state.sampleInput());  // two ticks in one frame: one message carries both
    const auto message = aylo::replication::input::decodeInput(_state.nextInputMessage(_layout).value(), _layout);
    ASSERT_TRUE(message);
    ASSERT_EQ(message->inputs.size(), 2U);
    EXPECT_EQ(message->inputs.back().sequence, 2U);
    EXPECT_FALSE(_state.nextInputMessage(_layout));
}

TEST_F(ClientStateTest, NumbersAnAxisAsTheServerWillReadIt) {
    accept();
    PlayerInput input;
    input.axes[0] = 0.5F;
    _state.setInput(input);
    const auto sample = _state.sampleInput();
    ASSERT_TRUE(sample);
    const auto message = aylo::replication::input::decodeInput(_state.nextInputMessage(_layout).value(), _layout);
    ASSERT_TRUE(message);
    EXPECT_EQ(sample->axes[0], message->inputs.back().axes[0]);  // predicted with exactly what the server applies
}

TEST_F(ClientStateTest, FindsTheLocalPlayerByItsOwner) {
    accept();
    _state.handle(network::client::ConnectionAccepted{.client = 7}, _layout, _commands);
    EXPECT_EQ(_state.connectionStatus(), ConnectionStatus::kConnected);
    EXPECT_EQ(_state.clientId(), 7U);
    ASSERT_TRUE(apply({.tick = 1,
                       .spawns = {{.networkId = 1, .components = {owner(3)}},
                                  {.networkId = 2, .components = {owner(7)}},
                                  {.networkId = 3, .components = {position(0.F, 0.F)}}}}));
    EXPECT_EQ(_state.localPlayer(), _state.find(2));
    ASSERT_TRUE(apply({.tick = 2, .despawns = {2}}));
    EXPECT_FALSE(_state.localPlayer());
}

TEST_F(ClientStateTest, RecordsTheEndOfTheConnection) {
    _state.handle(network::client::Disconnected{.reason = network::DisconnectReason::kKicked}, _layout, _commands);
    EXPECT_EQ(_state.connectionStatus(), ConnectionStatus::kDisconnected);
    EXPECT_EQ(_state.disconnectReason(), network::DisconnectReason::kKicked);
    _state.handle(network::client::ConnectFailed{.reason = network::RejectReason::kServerFull}, _layout, _commands);
    EXPECT_EQ(_state.connectionStatus(), ConnectionStatus::kFailed);
    EXPECT_EQ(_state.rejectReason(), network::RejectReason::kServerFull);
    _state.handle(network::client::ConnectFailed{.reason = std::nullopt}, _layout, _commands);
    EXPECT_FALSE(_state.rejectReason());
}

namespace {
/// @return When the entity's value of a component was last written.
aylo::ecs::Tick changedTick(const World& world, const Entity entity, const aylo::ecs::ComponentId id) {
    return world.getComponents().getTicks(entity, id).value().changed;
}
}  // namespace

TEST_F(ClientStateTest, AValueTheEntityHoldsIsNotWrittenAgain) {
    accept();
    const snapshot::Snapshot first{
        .tick = 1,
        .flags = snapshot::kComplete,
        .spawns = {{.networkId = 1, .components = {position(1.F, 2.F), cargo({4, 5}, {2}, 3.F)}},
                   {.networkId = 2, .components = {follow(1)}}}};
    ASSERT_TRUE(apply(first));
    const Entity one = _state.find(1);
    const Entity two = _state.find(2);
    const aylo::ecs::Tick positionTick = changedTick(_world, one, _positionId);
    const aylo::ecs::Tick cargoTick = changedTick(_world, one, _cargoId);
    const aylo::ecs::Tick followTick = changedTick(_world, two, _followId);
    static_cast<void>(_world.advanceChangeTick());

    snapshot::Snapshot same = first;
    same.tick = 2;
    ASSERT_TRUE(apply(same));
    EXPECT_EQ(changedTick(_world, one, _positionId), positionTick);  // plain values, lists and entity fields alike
    EXPECT_EQ(changedTick(_world, one, _cargoId), cargoTick);
    EXPECT_EQ(changedTick(_world, two, _followId), followTick);

    snapshot::Snapshot moved = first;
    moved.tick = 3;
    moved.spawns.at(0).components.at(0) = position(7.F, 2.F);
    ASSERT_TRUE(apply(moved));
    EXPECT_NE(changedTick(_world, one, _positionId), positionTick);
    EXPECT_FLOAT_EQ(positionOf(one)->x, 7.F);
    EXPECT_EQ(changedTick(_world, one, _cargoId), cargoTick);
}

TEST_F(ClientStateTest, SnapshotsAppliedInOneFrameEndWithTheLastValue) {
    accept();
    ASSERT_TRUE(apply({.tick = 1, .spawns = {{.networkId = 1, .components = {position(1.F, 1.F)}}}}));
    const Entity entity = _state.find(1);

    // Moved away and back before the commands run: the second value is the world's, but not what the first wrote.
    ASSERT_TRUE(_state.applySnapshot(
        snapshot::encode({.tick = 2, .updates = {{.networkId = 1, .components = {position(5.F, 5.F)}}}}).value(),
        _commands));
    ASSERT_TRUE(_state.applySnapshot(
        snapshot::encode({.tick = 3, .updates = {{.networkId = 1, .components = {position(1.F, 1.F)}}}}).value(),
        _commands));
    _commands.flush();
    EXPECT_FLOAT_EQ(positionOf(entity)->x, 1.F);

    // Removed then sent again in the same frame: the entity keeps it.
    ASSERT_TRUE(_state.applySnapshot(
        snapshot::encode({.tick = 4, .removals = {{.networkId = 1, .shortId = shortId(_positionId)}}}).value(),
        _commands));
    ASSERT_TRUE(_state.applySnapshot(
        snapshot::encode({.tick = 5, .updates = {{.networkId = 1, .components = {position(1.F, 1.F)}}}}).value(),
        _commands));
    _commands.flush();
    ASSERT_NE(positionOf(entity), nullptr);
    EXPECT_FLOAT_EQ(positionOf(entity)->x, 1.F);
}

TEST_F(ClientStateTest, OnlyASnapshotAppliedWholeIsTheBaseOfDeltas) {
    accept();
    EXPECT_EQ(_state.lastWholeTick(), 0U);
    ASSERT_TRUE(apply({.tick = 1, .spawns = {{.networkId = 1, .components = {position(1.F, 1.F)}}}}));
    EXPECT_EQ(_state.lastWholeTick(), 1U);

    ASSERT_TRUE(apply(partOf(2, 0, 2, {{.networkId = 1, .components = {position(3.F, 3.F)}}})));
    EXPECT_EQ(_state.lastAppliedTick(), 2U);
    EXPECT_EQ(_state.lastWholeTick(), 1U);  // part 1 of tick 2 is missing: the server must not count on tick 2
    ASSERT_TRUE(apply(partOf(2, 1, 2, {{.networkId = 2, .components = {position(4.F, 4.F)}}})));
    EXPECT_EQ(_state.lastWholeTick(), 2U);
}

TEST_F(ClientStateTest, AnInterpolatedComponentGlidesBetweenSnapshots) {
    // 30 ticks and 15 snapshots a second, each snapshot arriving on time: the display runs 2 x 2 = 4 ticks behind.
    network::TimePoint now{};
    _state.setTimeSource([&now] { return now; });
    const auto at = [&now](const std::uint32_t tick) {
        now = network::TimePoint{std::chrono::duration_cast<network::TimePoint::duration>(
            std::chrono::duration<double>{static_cast<double>(tick) / 30.0})};
    };
    accept();
    const auto glide = [this](const float x) {
        network::Bytes bytes(sizeof(float));
        network::bytes::ByteWriter writer{bytes};
        writer.writeF32(x);
        return snapshot::ComponentValue{.shortId = shortId(_world.getComponents().find("test.client.Glide").value()),
                                        .bytes = std::move(bytes)};
    };
    const auto shownX = [this] { return _world.getComponents().get<Glide>(_state.find(1))->x; };

    at(60);
    ASSERT_TRUE(apply({.tick = 60, .spawns = {{.networkId = 1, .components = {glide(0.F)}}}}));
    EXPECT_FLOAT_EQ(shownX(), 0.F);  // a new component is there at once
    at(64);
    ASSERT_TRUE(apply({.tick = 64, .updates = {{.networkId = 1, .components = {glide(8.F)}}}}));
    EXPECT_FLOAT_EQ(shownX(), 0.F);  // a later value waits for the display

    _state.interpolate(0.0, _commands);  // the display starts at 64 - 4 = 60
    _commands.flush();
    EXPECT_FLOAT_EQ(shownX(), 0.F);
    at(66);
    ASSERT_TRUE(apply({.tick = 66, .updates = {{.networkId = 1, .components = {glide(8.F)}}}}));
    _state.interpolate(2.0 / 30.0, _commands);  // two ticks later: 62, halfway from 60 to 64
    _commands.flush();
    EXPECT_FLOAT_EQ(shownX(), 4.F);
    EXPECT_EQ(_state.interpolator().keys().size(), 1U);

    ASSERT_TRUE(apply({.tick = 68, .despawns = {1}}));
    EXPECT_TRUE(_state.interpolator().keys().empty());
}

TEST_F(ClientStateTest, TheLocalPlayerIsShownAsItComesNotInterpolated) {
    // Shown in the past, it would delay every input of the player by the interpolation delay, prediction or not.
    accept();
    _state.handle(network::client::ConnectionAccepted{.client = 7}, _layout, _commands);
    const auto glide = [this](const float x) {
        network::Bytes bytes(sizeof(float));
        network::bytes::ByteWriter writer{bytes};
        writer.writeF32(x);
        return snapshot::ComponentValue{.shortId = shortId(_world.getComponents().find("test.client.Glide").value()),
                                        .bytes = std::move(bytes)};
    };
    const auto shownX = [this](const std::uint32_t networkId) {
        return _world.getComponents().get<Glide>(_state.find(networkId))->x;
    };

    ASSERT_TRUE(apply({.tick = 60,
                       .spawns = {{.networkId = 1, .components = {owner(7), glide(0.F)}},
                                  {.networkId = 2, .components = {owner(3), glide(0.F)}}}}));
    ASSERT_TRUE(apply(
        {.tick = 64,
         .updates = {{.networkId = 1, .components = {glide(8.F)}}, {.networkId = 2, .components = {glide(8.F)}}}}));
    _state.interpolate(0.0, _commands);
    _commands.flush();
    EXPECT_FLOAT_EQ(shownX(1), 8.F);  // this client's: the newest value
    EXPECT_FLOAT_EQ(shownX(2), 0.F);  // another client's: in the past
    EXPECT_EQ(_state.interpolator().keys().size(), 1U);
}

TEST_F(ClientStateTest, NamesWhereTheConnectionStandsForScripts) {
    using aylo::replication::client::reasonOf;
    using aylo::replication::client::statusName;
    EXPECT_EQ(statusName(_state.connectionStatus()), "idle");
    EXPECT_EQ(reasonOf(_state), "");

    _state.handle(network::client::ConnectFailed{}, _layout, _commands);  // no answer in time
    EXPECT_EQ(statusName(_state.connectionStatus()), "disconnected");
    EXPECT_EQ(reasonOf(_state), "timeout");
    _state.handle(network::client::ConnectFailed{.reason = network::RejectReason::kServerFull}, _layout, _commands);
    EXPECT_EQ(reasonOf(_state), "serverFull");

    _state.handle(network::client::ConnectionAccepted{.client = 3}, _layout, _commands);
    EXPECT_EQ(statusName(_state.connectionStatus()), "connected");
    _state.handle(network::client::Disconnected{.reason = network::DisconnectReason::kKicked}, _layout, _commands);
    EXPECT_EQ(statusName(_state.connectionStatus()), "disconnected");
    EXPECT_EQ(reasonOf(_state), "kicked");
}

TEST_F(ClientStateTest, AManifestMismatchIsTheReason) {
    World other;
    registerComponents(other, false);
    InputLayout layout = makeLayout();
    layout.freeze();
    for (network::Bytes& message : Manifest::build(other, layout).encode(kServerSettings)) {
        _state.handle(serverMessage(std::move(message)), _layout, _commands);
    }
    EXPECT_EQ(aylo::replication::client::reasonOf(_state), "manifestMismatch");
}
