/*
** EPITECH PROJECT, 2026
** aylo
** File description:
** ServerStateTests
*/

#include <gtest/gtest.h>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <set>
#include <variant>
#include <vector>

#include "ServerFixtures.hpp"
#include "aylo/ecs/app/App.hpp"
#include "aylo/ecs/component/ComponentInfo.hpp"
#include "aylo/ecs/component/Components.hpp"
#include "aylo/ecs/entity/Entity.hpp"
#include "aylo/ecs/query/DynamicQuery.hpp"
#include "aylo/ecs/query/QueryBuilder.hpp"
#include "aylo/ecs/system/DynamicQueries.hpp"
#include "aylo/network/NetworkSettings.hpp"
#include "aylo/network/Types.hpp"
#include "aylo/network/bytes/ByteWriter.hpp"
#include "aylo/network/protocol/Constants.hpp"
#include "aylo/network/server/RoomMessages.hpp"
#include "aylo/replication/MessageType.hpp"
#include "aylo/replication/ReplicationPlugin.hpp"
#include "aylo/replication/ReplicationSettings.hpp"
#include "aylo/replication/component/PlayerInput.hpp"
#include "aylo/replication/event/ClientConnected.hpp"
#include "aylo/replication/event/ClientDisconnected.hpp"
#include "aylo/replication/exceptions/ReplicationExceptions.hpp"
#include "aylo/replication/input/InputKind.hpp"
#include "aylo/replication/input/InputLayout.hpp"
#include "aylo/replication/input/InputMessage.hpp"
#include "aylo/replication/query/ReplicatedQueries.hpp"
#include "aylo/replication/server/ServerState.hpp"
#include "aylo/replication/snapshot/Snapshot.hpp"

namespace {
namespace snapshot = aylo::replication::snapshot;
namespace network = aylo::network;
using aylo::ecs::App;
using aylo::ecs::DynamicQuery;
using aylo::ecs::Entity;
using aylo::ecs::Presence;
using aylo::ecs::ReplicationMode;
using aylo::replication::ReplicationPlugin;
using aylo::replication::ReplicationSettings;
using aylo::replication::component::PlayerInput;
using aylo::replication::event::ClientConnected;
using aylo::replication::event::ClientDisconnected;
using aylo::replication::exceptions::ReplicationException;
using aylo::replication::input::InputKind;
using aylo::replication::input::InputLayout;
using aylo::replication::input::InputMessage;
using aylo::replication::input::InputSample;
using aylo::replication::server::ServerNotification;
using aylo::replication::server::ServerState;
using aylo::test::server::Follow;
using aylo::test::server::Position;
using aylo::test::server::Secret;

constexpr network::ClientId kFirst = 1;
constexpr network::ClientId kSecond = 2;

/// @brief A world with the replication types and two replicated game components, and a server state over it.
class ServerStateTest : public ::testing::Test {
  protected:
    void SetUp() override {
        _app.addPlugin(ReplicationPlugin{});
        auto& components = _app.getWorld().getComponents();
        static_cast<void>(components.registerType<Position>(
            {.presence = Presence::kBoth, .replication = ReplicationMode::kEveryChange}));
        static_cast<void>(components.registerType<Follow>(
            {.presence = Presence::kBoth, .replication = ReplicationMode::kEveryChange}));
        static_cast<void>(components.registerType<Secret>());
        _layout.add("fire", InputKind::kButton);
        _layout.add("jump", InputKind::kButton);
        _layout.add("move", InputKind::kAxis);
    }

    /// @brief Makes the state under test over the world, and prepares it.
    void makeState(const ReplicationSettings& settings = {}) {
        _state = std::make_unique<ServerState>(network::NetworkSettings{}, settings, world());
        _state->prepare(_layout);
    }

    [[nodiscard]] aylo::ecs::World& world() { return _app.getWorld(); }

    /// @brief Makes the connection of a client known.
    void join(const network::ClientId client) {
        const std::optional<ServerNotification> notification =
            _state->handle(network::server::ClientJoined{client}, _layout);
        ASSERT_TRUE(notification);
    }

    /// @brief Gives the state an input message from a client.
    void sendInput(const network::ClientId client, const std::vector<InputSample>& inputs,
                   const std::uint32_t lastAppliedSnapshot = 0) {
        const network::Bytes payload = aylo::replication::input::encodeInput(
            {.lastAppliedSnapshot = lastAppliedSnapshot, .inputs = inputs}, _layout);
        static_cast<void>(_state->handle(
            network::server::ClientMessage{
                .client = client, .channel = network::Channel::kUnreliable, .payload = payload},
            _layout));
    }

    /// @brief Spawns a replicated entity and gives it an id.
    Entity spawnTracked(const float x) {
        const Entity entity = world().spawn(Position{.x = x, .y = -x});
        EXPECT_TRUE(_state->track(entity));
        return entity;
    }

    /// @brief Builds the snapshots of the tick with the queries of the replicated components.
    std::vector<network::server::SendMessage> build(const std::uint32_t tick) {
        _queries.clear();
        for (const aylo::ecs::QueryBuilder& builder : aylo::replication::query::makeReplicatedReads(world()).queries) {
            _queries.push_back(builder.build(world().getComponents()).value());
        }
        return _state->buildSnapshots(tick, aylo::ecs::DynamicQueries{_queries, world().getChangeTick()});
    }

    /// @brief Decodes the payload of a snapshot command.
    [[nodiscard]] snapshot::Snapshot decode(const network::server::SendMessage& command) {
        const std::vector<std::size_t> sizes = snapshot::computeComponentSizes(_state->manifest(), world());
        const std::optional<snapshot::Snapshot> decoded = snapshot::decode(command.payload, sizes);
        EXPECT_TRUE(decoded);
        return decoded.value_or(snapshot::Snapshot{});
    }

    /// @return The short id of a component of the manifest.
    [[nodiscard]] std::uint16_t shortId(const std::string_view name) {
        const auto id = world().getComponents().find(name);
        return _state->manifest().toShort(id.value()).value();
    }

    App _app;
    InputLayout _layout;
    std::unique_ptr<ServerState> _state;
    std::vector<DynamicQuery> _queries;
};

/// @return A sample with one button held.
InputSample makeSample(const std::uint32_t sequence, const std::uint32_t buttons) {
    InputSample sample;
    sample.sequence = sequence;
    sample.buttons = buttons;
    return sample;
}

/// @return The bytes of a Position on the wire.
network::Bytes positionBytes(const float x, const float y) {
    network::Bytes bytes(8);
    network::bytes::ByteWriter writer{bytes};
    writer.writeF32(x);
    writer.writeF32(y);
    return bytes;
}

/// @return The bytes of an entity field on the wire.
network::Bytes idBytes(const std::uint32_t networkId) {
    network::Bytes bytes(4);
    network::bytes::ByteWriter writer{bytes};
    writer.writeU32(networkId);
    return bytes;
}
}  // namespace

TEST_F(ServerStateTest, StartsWithoutClientsNorEntities) {
    makeState();
    EXPECT_EQ(_state->clientCount(), 0U);
    EXPECT_EQ(_state->entityCount(), 0U);
    EXPECT_EQ(_state->serverTick(), 0U);
    EXPECT_FALSE(_state->isStarted());
}

TEST_F(ServerStateTest, PrepareFreezesTheInputLayoutAndBuildsTheManifest) {
    makeState();
    EXPECT_TRUE(_layout.isFrozen());
    // aylo.Disabled, aylo.Parent, net.Owner, test.server.Follow and test.server.Position, by name.
    EXPECT_EQ(_state->manifest().components().size(), 5U);
    EXPECT_EQ(_state->manifest().actions().size(), 3U);
}

TEST_F(ServerStateTest, PrepareRefusesASnapshotRateThatDoesNotDivideTheTickRate) {
    _state = std::make_unique<ServerState>(network::NetworkSettings{},
                                           ReplicationSettings{.tickRate = 60, .snapshotRate = 7}, world());
    EXPECT_THROW(_state->prepare(_layout), ReplicationException);
}

TEST_F(ServerStateTest, PrepareRefusesARateOfZero) {
    _state = std::make_unique<ServerState>(network::NetworkSettings{},
                                           ReplicationSettings{.tickRate = 60, .snapshotRate = 0}, world());
    EXPECT_THROW(_state->prepare(_layout), ReplicationException);
    _state = std::make_unique<ServerState>(network::NetworkSettings{},
                                           ReplicationSettings{.tickRate = 0, .snapshotRate = 0}, world());
    EXPECT_THROW(_state->prepare(_layout), ReplicationException);
}

TEST_F(ServerStateTest, PrepareNamesAReplicatedComponentRegisteredAfterTheState) {
    _state = std::make_unique<ServerState>(network::NetworkSettings{}, ReplicationSettings{}, world());
    struct Late {
        float value{0.F};
    };
    (void)sizeof(Late);
    aylo::ecs::ComponentInfo info;
    info.type.name = "test.server.Late";
    info.type.size = sizeof(float);
    info.type.alignment = alignof(float);
    info.type.presence = Presence::kBoth;
    info.type.replication = ReplicationMode::kEveryChange;
    info.type.fields.push_back({.name = "value", .type = aylo::ecs::FieldType::kF32, .offset = 0, .count = 1});
    ASSERT_TRUE(world().getComponents().registerType(info));

    try {
        _state->prepare(_layout);
        FAIL() << "prepare() should refuse a component registered after the state";
    } catch (const ReplicationException& error) {
        EXPECT_NE(std::string{error.what()}.find("test.server.Late"), std::string::npos) << error.what();
    }
}

TEST_F(ServerStateTest, AClientJoiningIsAnnounced) {
    makeState();
    const std::optional<ServerNotification> notification =
        _state->handle(network::server::ClientJoined{kFirst}, _layout);
    ASSERT_TRUE(notification);
    const auto* connected = std::get_if<ClientConnected>(&*notification);
    ASSERT_NE(connected, nullptr);
    EXPECT_EQ(connected->client, kFirst);
    EXPECT_EQ(_state->clientCount(), 1U);
    EXPECT_TRUE(_state->hasClient(kFirst));
}

TEST_F(ServerStateTest, AClientLeavingIsAnnouncedWithItsReason) {
    makeState();
    join(kFirst);
    const std::optional<ServerNotification> notification = _state->handle(
        network::server::ClientLeft{.client = kFirst, .reason = network::DisconnectReason::kTimeout}, _layout);
    ASSERT_TRUE(notification);
    const auto* left = std::get_if<ClientDisconnected>(&*notification);
    ASSERT_NE(left, nullptr);
    EXPECT_EQ(left->client, kFirst);
    EXPECT_EQ(left->reason, static_cast<std::uint8_t>(network::DisconnectReason::kTimeout));
    EXPECT_EQ(_state->clientCount(), 0U);
}

TEST_F(ServerStateTest, AnUnknownClientLeavingIsNotAnnounced) {
    makeState();
    EXPECT_FALSE(_state->handle(
        network::server::ClientLeft{.client = 9, .reason = network::DisconnectReason::kGraceful}, _layout));
}

TEST_F(ServerStateTest, InputsReachTheBufferOfTheirClient) {
    makeState();
    join(kFirst);
    join(kSecond);
    sendInput(kFirst, {makeSample(1, 0b01)}, 40);
    sendInput(kSecond, {makeSample(5, 0b10)}, 50);

    PlayerInput first;
    PlayerInput second;
    _state->applyInput(kFirst, first);
    _state->applyInput(kSecond, second);

    EXPECT_EQ(first.buttons, 0b01U);
    EXPECT_EQ(first.sequence, 1U);
    EXPECT_EQ(second.buttons, 0b10U);
    EXPECT_EQ(second.sequence, 5U);
    EXPECT_EQ(_state->lastProcessedInput(kFirst), 1U);
    EXPECT_EQ(_state->lastProcessedInput(kSecond), 5U);
    EXPECT_EQ(_state->lastAppliedSnapshot(kFirst), 40U);
    EXPECT_EQ(_state->lastAppliedSnapshot(kSecond), 50U);
}

TEST_F(ServerStateTest, ApplyingAnInputKeepsThePreviousButtons) {
    makeState();
    join(kFirst);
    sendInput(kFirst, {makeSample(1, 0b01), makeSample(2, 0b10)});

    PlayerInput input;
    _state->applyInput(kFirst, input);
    EXPECT_EQ(input.previousButtons, 0U);
    EXPECT_EQ(input.buttons, 0b01U);
    _state->applyInput(kFirst, input);
    EXPECT_EQ(input.previousButtons, 0b01U);
    EXPECT_EQ(input.buttons, 0b10U);
}

TEST_F(ServerStateTest, TheLastInputIsRepeatedWhenNoneArrives) {
    makeState();
    join(kFirst);
    sendInput(kFirst, {makeSample(3, 0b11)});

    PlayerInput input;
    _state->applyInput(kFirst, input);
    _state->applyInput(kFirst, input);
    _state->applyInput(kFirst, input);

    EXPECT_EQ(input.buttons, 0b11U);
    EXPECT_EQ(input.previousButtons, 0b11U);
    EXPECT_EQ(input.sequence, 3U);
}

TEST_F(ServerStateTest, AnOwnerThatIsNotConnectedGetsTheNeutralInput) {
    makeState();
    PlayerInput input;
    input.buttons = 0b11;
    input.axes[0] = 0.5F;
    input.sequence = 8;

    _state->applyInput(kFirst, input);

    EXPECT_EQ(input.previousButtons, 0b11U);
    EXPECT_EQ(input.buttons, 0U);
    EXPECT_EQ(input.axes[0], 0.F);
    EXPECT_EQ(input.sequence, 0U);
}

TEST_F(ServerStateTest, AClientThatLeftGetsTheNeutralInput) {
    makeState();
    join(kFirst);
    sendInput(kFirst, {makeSample(1, 0b01)});
    PlayerInput input;
    _state->applyInput(kFirst, input);
    static_cast<void>(_state->handle(
        network::server::ClientLeft{.client = kFirst, .reason = network::DisconnectReason::kGraceful}, _layout));

    _state->applyInput(kFirst, input);

    EXPECT_EQ(input.buttons, 0U);
    EXPECT_EQ(input.previousButtons, 0b01U);
}

TEST_F(ServerStateTest, AnInputThatCannotBeDecodedIsDroppedAndCounted) {
    makeState();
    join(kFirst);
    static_cast<void>(_state->handle(
        network::server::ClientMessage{
            .client = kFirst, .channel = network::Channel::kUnreliable, .payload = {std::byte{0x31}, std::byte{0x00}}},
        _layout));

    EXPECT_EQ(_state->droppedInputCount(), 1U);
    PlayerInput input;
    _state->applyInput(kFirst, input);
    EXPECT_EQ(input.sequence, 0U);
}

TEST_F(ServerStateTest, OtherMessagesAreIgnoredAndCounted) {
    makeState();
    join(kFirst);
    EXPECT_FALSE(_state->handle(
        network::server::ClientMessage{
            .client = kFirst, .channel = network::Channel::kReliable, .payload = {std::byte{0x7F}, std::byte{0x01}}},
        _layout));
    EXPECT_FALSE(_state->handle(
        network::server::ClientMessage{.client = kFirst, .channel = network::Channel::kReliable, .payload = {}},
        _layout));
    EXPECT_EQ(_state->ignoredMessageCount(), 2U);
    EXPECT_EQ(_state->droppedInputCount(), 0U);
}

TEST_F(ServerStateTest, KeepsTheCustomPacketsOfAConnectedClientForTheGame) {
    makeState();
    join(kFirst);
    const network::Bytes message{std::byte{0x32}, std::byte{0x01}};

    EXPECT_FALSE(_state->handle(
        network::server::ClientMessage{.client = kFirst, .channel = network::Channel::kReliable, .payload = message},
        _layout));
    EXPECT_FALSE(_state->handle(
        network::server::ClientMessage{.client = 99, .channel = network::Channel::kReliable, .payload = message},
        _layout));  // not connected: ignored

    const auto packets = _state->takePackets();
    ASSERT_EQ(packets.size(), 1U);
    EXPECT_EQ(packets[0].client, kFirst);
    EXPECT_EQ(packets[0].payload, message);
    EXPECT_TRUE(_state->takePackets().empty());
    EXPECT_EQ(_state->ignoredMessageCount(), 1U);
}

TEST_F(ServerStateTest, DropsTheCustomPacketsOfAFloodAndCountsThem) {
    makeState();
    join(kFirst);
    const network::Bytes message{std::byte{0x32}, std::byte{0x01}};

    for (std::size_t sent = 0; sent < ServerState::kMaxPendingPackets + 5; ++sent) {
        static_cast<void>(_state->handle(
            network::server::ClientMessage{
                .client = kFirst, .channel = network::Channel::kReliable, .payload = message},
            _layout));
    }

    EXPECT_EQ(_state->takePackets().size(), ServerState::kMaxPendingPackets);
    EXPECT_EQ(_state->droppedPacketCount(), 5U);
}

TEST_F(ServerStateTest, AFloodingClientCannotTakeThePlaceOfAnotherClientsPackets) {
    makeState();
    join(kFirst);
    join(kSecond);
    const network::Bytes message{std::byte{0x32}, std::byte{0x01}};
    const auto send = [&](const network::ClientId client) {
        static_cast<void>(_state->handle(
            network::server::ClientMessage{
                .client = client, .channel = network::Channel::kReliable, .payload = message},
            _layout));
    };

    for (std::size_t sent = 0; sent < ServerState::kMaxPendingPackets * 4; ++sent) {
        send(kFirst);
    }
    send(kSecond);  // arrives after the flood

    const auto packets = _state->takePackets();
    EXPECT_EQ(std::ranges::count(packets, kFirst, &ServerState::RawPacket::client), ServerState::kMaxPendingPackets);
    EXPECT_EQ(std::ranges::count(packets, kSecond, &ServerState::RawPacket::client), 1);
    EXPECT_EQ(_state->droppedPacketCount(), ServerState::kMaxPendingPackets * 3);
    // The room is given back once the packets are taken.
    send(kFirst);
    EXPECT_EQ(_state->takePackets().size(), 1U);
}

TEST_F(ServerStateTest, CountsThePacketsTheSchemasRefused) {
    makeState();

    _state->noteDroppedPacket();
    _state->noteDroppedPacket();

    EXPECT_EQ(_state->droppedPacketCount(), 2U);
}

TEST_F(ServerStateTest, AnInputFromAnUnknownClientIsIgnoredAndCounted) {
    makeState();
    const network::Bytes payload =
        aylo::replication::input::encodeInput({.lastAppliedSnapshot = 0, .inputs = {makeSample(1, 1)}}, _layout);
    EXPECT_FALSE(_state->handle(
        network::server::ClientMessage{.client = 7, .channel = network::Channel::kUnreliable, .payload = payload},
        _layout));
    EXPECT_EQ(_state->ignoredMessageCount(), 1U);
    EXPECT_EQ(_state->lastProcessedInput(7), 0U);
}

TEST_F(ServerStateTest, TheLastAppliedSnapshotNeverGoesBack) {
    makeState();
    join(kFirst);
    sendInput(kFirst, {makeSample(1, 1)}, 30);
    sendInput(kFirst, {makeSample(2, 1)}, 20);
    EXPECT_EQ(_state->lastAppliedSnapshot(kFirst), 30U);
}

TEST_F(ServerStateTest, TracksEntitiesWithIncreasingIds) {
    makeState();
    const Entity first = world().spawn(Position{});
    const Entity second = world().spawn(Position{});

    EXPECT_EQ(_state->track(first), 1U);
    EXPECT_EQ(_state->track(second), 2U);
    EXPECT_EQ(_state->findNetworkId(first), 1U);
    EXPECT_EQ(_state->findEntity(2U), second);
    EXPECT_EQ(_state->entityCount(), 2U);
}

TEST_F(ServerStateTest, TrackingAnEntityTwiceGivesNothing) {
    makeState();
    const Entity entity = world().spawn(Position{});
    ASSERT_TRUE(_state->track(entity));
    EXPECT_FALSE(_state->track(entity));
    EXPECT_EQ(_state->entityCount(), 1U);
}

TEST_F(ServerStateTest, AnUntrackedEntityHasNoId) {
    makeState();
    EXPECT_FALSE(_state->findNetworkId(world().spawn(Position{})));
    EXPECT_FALSE(_state->findEntity(1U));
}

TEST_F(ServerStateTest, NetworkIdsAreNeverReused) {
    makeState();
    join(kFirst);
    const Entity first = spawnTracked(1.F);
    world().despawn(first);
    static_cast<void>(build(1));  // forgets the dead entity
    EXPECT_FALSE(_state->findEntity(1U));

    const Entity second = world().spawn(Position{});
    EXPECT_EQ(_state->track(second), 2U);
}

TEST_F(ServerStateTest, ASnapshotIsDueEveryTickRateOverSnapshotRateTicks) {
    makeState({.tickRate = 60, .snapshotRate = 20});
    EXPECT_FALSE(_state->isSnapshotDue(0));
    EXPECT_FALSE(_state->isSnapshotDue(1));
    EXPECT_FALSE(_state->isSnapshotDue(2));
    EXPECT_TRUE(_state->isSnapshotDue(3));

    static_cast<void>(build(3));
    EXPECT_EQ(_state->serverTick(), 3U);
    EXPECT_FALSE(_state->isSnapshotDue(3));
    EXPECT_FALSE(_state->isSnapshotDue(5));
    EXPECT_TRUE(_state->isSnapshotDue(6));
}

TEST_F(ServerStateTest, ASnapshotIsDueWhenAFrameJumpsOverTheMultiple) {
    makeState({.tickRate = 60, .snapshotRate = 20});
    static_cast<void>(build(3));
    EXPECT_TRUE(_state->isSnapshotDue(8));
}

TEST_F(ServerStateTest, ASnapshotIsDueEveryTickAtTheTickRate) {
    makeState({.tickRate = 60, .snapshotRate = 60});
    EXPECT_FALSE(_state->isSnapshotDue(0));
    EXPECT_TRUE(_state->isSnapshotDue(1));
}

TEST_F(ServerStateTest, BuildsNothingWithoutClients) {
    makeState();
    static_cast<void>(spawnTracked(1.F));
    EXPECT_TRUE(build(1).empty());
}

TEST_F(ServerStateTest, BuildsOneUnreliableSnapshotPerClient) {
    makeState();
    join(kSecond);
    join(kFirst);

    const auto commands = build(4);

    ASSERT_EQ(commands.size(), 2U);
    EXPECT_EQ(commands[0].client, kFirst);
    EXPECT_EQ(commands[1].client, kSecond);
    EXPECT_EQ(commands[0].channel, network::Channel::kUnreliable);
    EXPECT_EQ(commands[0].payload.front(), static_cast<std::byte>(aylo::replication::MessageType::kSnapshot));
}

TEST_F(ServerStateTest, TheSnapshotListsEveryTrackedEntityInIdOrder) {
    makeState();
    join(kFirst);
    const Entity first = spawnTracked(1.F);
    const Entity second = spawnTracked(2.F);
    static_cast<void>(first);
    static_cast<void>(second);

    const auto commands = build(9);

    ASSERT_EQ(commands.size(), 1U);
    const snapshot::Snapshot decoded = decode(commands.front());
    EXPECT_EQ(decoded.tick, 9U);
    EXPECT_EQ(decoded.flags, snapshot::kComplete);
    ASSERT_EQ(decoded.spawns.size(), 2U);
    EXPECT_EQ(decoded.spawns[0].networkId, 1U);
    EXPECT_EQ(decoded.spawns[1].networkId, 2U);
    EXPECT_EQ(decoded.spawns[0].capsule, snapshot::kNoCapsule);
    ASSERT_EQ(decoded.spawns[0].components.size(), 1U);
    EXPECT_EQ(decoded.spawns[0].components[0].shortId, shortId("test.server.Position"));
    EXPECT_EQ(decoded.spawns[0].components[0].bytes, positionBytes(1.F, -1.F));
    EXPECT_EQ(decoded.spawns[1].components[0].bytes, positionBytes(2.F, -2.F));
    EXPECT_TRUE(decoded.updates.empty());
    EXPECT_TRUE(decoded.removals.empty());
    EXPECT_TRUE(decoded.despawns.empty());
}

TEST_F(ServerStateTest, TheComponentsOfARecordFollowTheShortIds) {
    makeState();
    join(kFirst);
    const Entity target = spawnTracked(1.F);
    const Entity follower = world().spawn(Follow{.target = target}, Position{.x = 5.F, .y = 6.F});
    ASSERT_TRUE(_state->track(follower));

    const snapshot::Snapshot decoded = decode(build(1).front());

    ASSERT_EQ(decoded.spawns.size(), 2U);
    const snapshot::SpawnRecord& record = decoded.spawns[1];
    ASSERT_EQ(record.components.size(), 2U);
    EXPECT_EQ(record.components[0].shortId, shortId("test.server.Follow"));
    EXPECT_EQ(record.components[1].shortId, shortId("test.server.Position"));
    EXPECT_LT(record.components[0].shortId, record.components[1].shortId);
    EXPECT_EQ(record.components[1].bytes, positionBytes(5.F, 6.F));
}

TEST_F(ServerStateTest, EntityFieldsAreWrittenAsNetworkIds) {
    makeState();
    join(kFirst);
    const Entity target = spawnTracked(1.F);
    const Entity follower = world().spawn(Follow{.target = target});
    ASSERT_TRUE(_state->track(follower));

    const snapshot::Snapshot decoded = decode(build(1).front());

    ASSERT_EQ(decoded.spawns.size(), 2U);
    EXPECT_EQ(decoded.spawns[1].components[0].bytes, idBytes(*_state->findNetworkId(target)));
}

TEST_F(ServerStateTest, AnEntityFieldThatIsNotTrackedIsWrittenAsZero) {
    makeState();
    join(kFirst);
    const Entity stranger = world().spawn(Position{});
    const Entity follower = world().spawn(Follow{.target = stranger});
    ASSERT_TRUE(_state->track(follower));

    const snapshot::Snapshot decoded = decode(build(1).front());

    ASSERT_EQ(decoded.spawns.size(), 1U);
    EXPECT_EQ(decoded.spawns[0].components[0].bytes, idBytes(0));
}

TEST_F(ServerStateTest, EntitiesNotTrackedYetAreNotListed) {
    makeState();
    join(kFirst);
    static_cast<void>(world().spawn(Position{}));
    EXPECT_TRUE(decode(build(1).front()).spawns.empty());
}

TEST_F(ServerStateTest, ComponentsThatAreNotReplicatedAreNotListed) {
    makeState();
    join(kFirst);
    const Entity entity = world().spawn(Position{.x = 1.F, .y = -1.F}, Secret{.value = 3.F});
    ASSERT_TRUE(_state->track(entity));

    const snapshot::Snapshot decoded = decode(build(1).front());

    ASSERT_EQ(decoded.spawns.size(), 1U);
    EXPECT_EQ(decoded.spawns[0].components.size(), 1U);
}

TEST_F(ServerStateTest, EachSnapshotCarriesTheLastInputOfItsClient) {
    makeState();
    join(kFirst);
    join(kSecond);
    sendInput(kFirst, {makeSample(4, 1)});
    PlayerInput input;
    _state->applyInput(kFirst, input);

    const auto commands = build(1);

    ASSERT_EQ(commands.size(), 2U);
    EXPECT_EQ(decode(commands[0]).lastProcessedInput, 4U);
    EXPECT_EQ(decode(commands[1]).lastProcessedInput, 0U);
}

TEST_F(ServerStateTest, DeadEntitiesDisappearFromTheNextSnapshot) {
    makeState();
    join(kFirst);
    const Entity first = spawnTracked(1.F);
    const Entity second = spawnTracked(2.F);
    ASSERT_EQ(decode(build(1).front()).spawns.size(), 2U);

    world().despawn(first);
    const snapshot::Snapshot decoded = decode(build(2).front());

    ASSERT_EQ(decoded.spawns.size(), 1U);
    EXPECT_EQ(decoded.spawns[0].networkId, *_state->findNetworkId(second));
    EXPECT_EQ(_state->entityCount(), 1U);
    EXPECT_FALSE(_state->findNetworkId(first));
}

TEST_F(ServerStateTest, DeadEntitiesAreForgottenEvenWithoutClients) {
    makeState();
    const Entity entity = spawnTracked(1.F);
    world().despawn(entity);
    EXPECT_TRUE(build(1).empty());
    EXPECT_EQ(_state->entityCount(), 0U);
}

TEST_F(ServerStateTest, TheSnapshotIsCompleteWhenEverythingFits) {
    makeState();
    join(kFirst);
    for (int index = 0; index < 20; ++index) {
        static_cast<void>(spawnTracked(static_cast<float>(index)));
    }
    const snapshot::Snapshot decoded = decode(build(1).front());
    EXPECT_EQ(decoded.spawns.size(), 20U);
    EXPECT_EQ(decoded.flags, snapshot::kComplete);
    EXPECT_EQ(_state->incompleteSnapshotCount(), 0U);
}

TEST_F(ServerStateTest, ASnapshotAboveTheBudgetIsSplitIntoParts) {
    makeState();
    join(kFirst);
    constexpr std::size_t kEntities = 200;  // 200 records of 19 bytes do not fit in 1000
    for (std::size_t index = 0; index < kEntities; ++index) {
        static_cast<void>(spawnTracked(static_cast<float>(index)));
    }

    const auto commands = build(1);

    ASSERT_GT(commands.size(), 1U);
    EXPECT_EQ(_state->incompleteSnapshotCount(), 0U);
    std::uint32_t next = 1;
    for (std::size_t index = 0; index < commands.size(); ++index) {
        EXPECT_EQ(commands[index].client, kFirst);
        EXPECT_LE(commands[index].payload.size(), network::protocol::kMaxMessageSize);
        const snapshot::Snapshot part = decode(commands[index]);
        EXPECT_EQ(part.tick, 1U);
        EXPECT_EQ(part.flags, snapshot::kPart | snapshot::kComplete);
        EXPECT_EQ(part.part, index);
        EXPECT_EQ(part.partCount, commands.size());
        // Every entity comes once and whole, lowest ids first.
        for (const snapshot::SpawnRecord& record : part.spawns) {
            EXPECT_EQ(record.networkId, next++);
            EXPECT_EQ(record.components.size(), 1U);
        }
    }
    EXPECT_EQ(next, kEntities + 1);
}

TEST_F(ServerStateTest, EveryClientGetsEveryPart) {
    makeState();
    join(kSecond);
    join(kFirst);
    for (int index = 0; index < 200; ++index) {
        static_cast<void>(spawnTracked(static_cast<float>(index)));
    }

    const auto commands = build(1);

    ASSERT_EQ(commands.size() % 2, 0U);
    const std::size_t parts = commands.size() / 2;
    ASSERT_GT(parts, 1U);
    for (std::size_t index = 0; index < commands.size(); ++index) {
        EXPECT_EQ(commands[index].client, index < parts ? kFirst : kSecond);
        EXPECT_EQ(commands[index].channel, network::Channel::kUnreliable);
        EXPECT_EQ(decode(commands[index]).part, index % parts);
    }
}

TEST_F(ServerStateTest, ARecordTooBigForAMessageIsLeftOutAndTheSnapshotIsNotComplete) {
    using aylo::test::server::Cargo;
    static_cast<void>(world().getComponents().registerType<Cargo>(
        {.presence = Presence::kBoth, .replication = ReplicationMode::kEveryChange}));
    makeState();
    join(kFirst);
    const Entity small = spawnTracked(1.F);
    const Entity big = spawnTracked(2.F);
    world().getComponents().add(big, Cargo{.items = std::vector<std::uint32_t>(400, 1U)});  // 1600 bytes

    const auto commands = build(1);

    ASSERT_EQ(commands.size(), 1U);
    const snapshot::Snapshot decoded = decode(commands.front());
    EXPECT_EQ(decoded.flags, 0U);
    ASSERT_EQ(decoded.spawns.size(), 1U);
    EXPECT_EQ(decoded.spawns[0].networkId, *_state->findNetworkId(small));
    EXPECT_EQ(_state->incompleteSnapshotCount(), 1U);
}

TEST_F(ServerStateTest, SendsAComponentWithListsThatComesBackWhole) {
    using aylo::test::server::Cargo;
    static_cast<void>(world().getComponents().registerType<Cargo>(
        {.presence = Presence::kBoth, .replication = ReplicationMode::kEveryChange}));
    makeState();
    join(kFirst);
    const Entity crew = spawnTracked(1.F);
    const Entity ship = spawnTracked(2.F);
    world().getComponents().add(ship, Cargo{.items = {10, 20, 30}, .crew = {crew}, .weight = 4.F});

    const auto commands = build(3);

    ASSERT_EQ(commands.size(), 1U);
    const snapshot::Snapshot decoded = decode(commands.front());
    ASSERT_EQ(decoded.spawns.size(), 2U);
    const auto shortId = _state->manifest().toShort(world().getComponents().find("test.server.Cargo").value());
    ASSERT_TRUE(shortId);
    const auto& components = decoded.spawns[1].components;
    const auto value = std::ranges::find(components, *shortId, &snapshot::ComponentValue::shortId);
    ASSERT_NE(value, components.end());
    EXPECT_TRUE(value->lengthPrefixed);
    EXPECT_EQ(value->bytes.size(), 2U + 12U + 2U + 4U + 4U);
}

TEST_F(ServerStateTest, LeavesOutAValueTooBigForItsLength) {
    using aylo::test::server::Cargo;
    static_cast<void>(world().getComponents().registerType<Cargo>(
        {.presence = Presence::kBoth, .replication = ReplicationMode::kEveryChange}));
    makeState();
    join(kFirst);
    const Entity ship = spawnTracked(2.F);
    world().getComponents().add(ship, Cargo{.items = std::vector<std::uint32_t>(70000, 1U)});

    const auto commands = build(3);

    ASSERT_EQ(commands.size(), 1U);
    const snapshot::Snapshot decoded = decode(commands.front());
    ASSERT_EQ(decoded.spawns.size(), 1U);
    const auto shortId = _state->manifest().toShort(world().getComponents().find("test.server.Cargo").value());
    ASSERT_TRUE(shortId);
    EXPECT_EQ(std::ranges::find(decoded.spawns[0].components, *shortId, &snapshot::ComponentValue::shortId),
              decoded.spawns[0].components.end());
}

namespace {
/// @brief Deltas: a client that confirmed a snapshot gets what changed since it.
class ServerDeltaTest : public ServerStateTest {
  protected:
    /// @brief The client says it applied the snapshot of @p tick whole.
    void confirm(const network::ClientId client, const std::uint32_t tick) {
        sendInput(client, {makeSample(++_sequence, 0)}, tick);
    }

    /// @brief Moves @p entity along X.
    void moveTo(const Entity entity, const float x) { world().getComponents().getMut<Position>(entity)->x = x; }

    std::uint32_t _sequence{0};
};
}  // namespace

TEST_F(ServerDeltaTest, AConfirmedClientGetsOnlyWhatChanged) {
    makeState();
    join(kFirst);
    const Entity moved = spawnTracked(1.F);
    static_cast<void>(spawnTracked(2.F));
    ASSERT_EQ(decode(build(1).front()).flags, snapshot::kComplete);
    confirm(kFirst, 1);
    moveTo(moved, 7.F);

    const snapshot::Snapshot delta = decode(build(2).front());

    EXPECT_EQ(delta.tick, 2U);
    EXPECT_EQ(delta.flags, 0U);
    EXPECT_TRUE(delta.spawns.empty());
    ASSERT_EQ(delta.updates.size(), 1U);
    EXPECT_EQ(delta.updates[0].networkId, *_state->findNetworkId(moved));
    ASSERT_EQ(delta.updates[0].components.size(), 1U);
    EXPECT_EQ(delta.updates[0].components[0].bytes, positionBytes(7.F, -1.F));
    EXPECT_TRUE(delta.removals.empty());
    EXPECT_TRUE(delta.despawns.empty());
    EXPECT_EQ(_state->deltaSnapshotCount(), 1U);
}

TEST_F(ServerDeltaTest, NothingChangedGivesAnEmptyDelta) {
    makeState();
    join(kFirst);
    static_cast<void>(spawnTracked(1.F));
    static_cast<void>(build(1));
    confirm(kFirst, 1);

    const snapshot::Snapshot delta = decode(build(2).front());

    EXPECT_EQ(delta.flags, 0U);
    EXPECT_TRUE(delta.spawns.empty());
    EXPECT_TRUE(delta.updates.empty());
}

TEST_F(ServerDeltaTest, AnEntitySpawnedSinceTheBaseIsSentWhole) {
    makeState();
    join(kFirst);
    static_cast<void>(spawnTracked(1.F));
    static_cast<void>(build(1));
    confirm(kFirst, 1);
    const Entity added = world().spawn(Position{.x = 3.F, .y = 4.F}, Follow{});
    ASSERT_TRUE(_state->track(added));

    const snapshot::Snapshot delta = decode(build(2).front());

    ASSERT_EQ(delta.spawns.size(), 1U);
    EXPECT_EQ(delta.spawns[0].networkId, *_state->findNetworkId(added));
    EXPECT_EQ(delta.spawns[0].components.size(), 2U);
    EXPECT_TRUE(delta.updates.empty());
}

TEST_F(ServerDeltaTest, ARemovedComponentIsARemoval) {
    makeState();
    join(kFirst);
    const Entity entity = world().spawn(Position{}, Follow{});
    ASSERT_TRUE(_state->track(entity));
    static_cast<void>(build(1));
    confirm(kFirst, 1);
    ASSERT_TRUE(world().getComponents().remove<Follow>(entity));

    const snapshot::Snapshot delta = decode(build(2).front());

    ASSERT_EQ(delta.removals.size(), 1U);
    EXPECT_EQ(delta.removals[0].networkId, *_state->findNetworkId(entity));
    EXPECT_EQ(delta.removals[0].shortId, shortId("test.server.Follow"));
    EXPECT_TRUE(delta.updates.empty());
}

TEST_F(ServerDeltaTest, ADespawnedEntityIsADespawn) {
    makeState();
    join(kFirst);
    const Entity gone = spawnTracked(1.F);
    const std::uint32_t networkId = *_state->findNetworkId(gone);
    static_cast<void>(spawnTracked(2.F));
    static_cast<void>(build(1));
    confirm(kFirst, 1);
    world().despawn(gone);

    const snapshot::Snapshot delta = decode(build(2).front());

    EXPECT_EQ(delta.despawns, std::vector<std::uint32_t>{networkId});
    EXPECT_TRUE(delta.spawns.empty());
}

TEST_F(ServerDeltaTest, AValueThatChangedAndCameBackIsStillSent) {
    // The client may hold snapshot 2 already while its confirmation of 1 is on its way: it must get 1.F back.
    makeState();
    join(kFirst);
    const Entity entity = spawnTracked(1.F);
    static_cast<void>(build(1));
    confirm(kFirst, 1);
    moveTo(entity, 5.F);
    static_cast<void>(build(2));
    moveTo(entity, 1.F);

    const snapshot::Snapshot delta = decode(build(3).front());

    ASSERT_EQ(delta.updates.size(), 1U);
    EXPECT_EQ(delta.updates[0].components[0].bytes, positionBytes(1.F, -1.F));
}

TEST_F(ServerDeltaTest, AnEntitySpawnedAndDespawnedSinceTheBaseIsDespawned) {
    makeState();
    join(kFirst);
    static_cast<void>(build(1));
    confirm(kFirst, 1);
    const Entity brief = spawnTracked(1.F);
    const std::uint32_t networkId = *_state->findNetworkId(brief);
    static_cast<void>(build(2));
    world().despawn(brief);

    const snapshot::Snapshot delta = decode(build(3).front());

    EXPECT_EQ(delta.despawns, std::vector<std::uint32_t>{networkId});
}

TEST_F(ServerDeltaTest, AnUnknownBaseGetsACompleteSnapshot) {
    makeState();
    join(kFirst);
    static_cast<void>(spawnTracked(1.F));
    static_cast<void>(build(1));
    confirm(kFirst, 99);

    EXPECT_EQ(decode(build(2).front()).flags, snapshot::kComplete);
    EXPECT_EQ(_state->deltaSnapshotCount(), 0U);
}

TEST_F(ServerDeltaTest, ABaseOlderThanTheHistoryGetsACompleteSnapshot) {
    makeState();
    join(kFirst);
    static_cast<void>(spawnTracked(1.F));
    static_cast<void>(build(1));
    confirm(kFirst, 1);
    for (std::uint32_t tick = 2; tick <= ServerState::kSnapshotHistory + 1; ++tick) {
        static_cast<void>(build(tick));
    }

    EXPECT_EQ(decode(build(ServerState::kSnapshotHistory + 2).front()).flags, snapshot::kComplete);
}

TEST_F(ServerDeltaTest, ADeltaTooBigForAMessageIsSplitIntoParts) {
    makeState();
    join(kFirst);
    static_cast<void>(build(1));
    confirm(kFirst, 1);
    for (int index = 0; index < 200; ++index) {  // 200 spawns do not fit in one message
        static_cast<void>(spawnTracked(static_cast<float>(index)));
    }

    const auto commands = build(2);

    ASSERT_GT(commands.size(), 1U);
    std::size_t spawned = 0;
    for (const auto& command : commands) {
        const snapshot::Snapshot part = decode(command);
        EXPECT_EQ(part.flags, snapshot::kPart) << "a delta does not list the world";
        EXPECT_EQ(part.partCount, commands.size());
        spawned += part.spawns.size();
    }
    EXPECT_EQ(spawned, 200U);
    EXPECT_EQ(_state->deltaSnapshotCount(), 1U);
}

TEST_F(ServerDeltaTest, APartOfADeltaHoldsEveryKindOfRecord) {
    makeState();
    join(kFirst);
    std::vector<Entity> entities;
    for (int index = 0; index < 200; ++index) {
        entities.push_back(spawnTracked(static_cast<float>(index)));
        world().getComponents().add(entities.back(), Follow{});
    }
    static_cast<void>(build(1));
    confirm(kFirst, 1);
    for (std::size_t index = 0; index < 60; ++index) {
        static_cast<void>(spawnTracked(1.F));
        moveTo(entities.at(index), -1.F);
        static_cast<void>(world().getComponents().remove<Follow>(entities.at(60 + index)));
        world().despawn(entities.at(120 + index));
    }

    snapshot::Snapshot all;
    for (const auto& command : build(2)) {
        EXPECT_LE(command.payload.size(), network::protocol::kMaxMessageSize);
        const snapshot::Snapshot part = decode(command);
        all.spawns.insert(all.spawns.end(), part.spawns.begin(), part.spawns.end());
        all.updates.insert(all.updates.end(), part.updates.begin(), part.updates.end());
        all.removals.insert(all.removals.end(), part.removals.begin(), part.removals.end());
        all.despawns.insert(all.despawns.end(), part.despawns.begin(), part.despawns.end());
    }

    EXPECT_EQ(all.spawns.size(), 60U);
    EXPECT_EQ(all.updates.size(), 60U);
    EXPECT_EQ(all.removals.size(), 60U);
    EXPECT_EQ(all.despawns.size(), 60U);
}

namespace {
/// @brief A world of more parts than a tick sends.
class ServerTransferTest : public ServerDeltaTest {
  protected:
    void SetUp() override {
        ServerDeltaTest::SetUp();
        makeState();
        join(kFirst);
        for (int index = 0; index < 600; ++index) {
            _entities.push_back(spawnTracked(static_cast<float>(index)));
        }
    }

    std::vector<Entity> _entities;
};
}  // namespace

TEST_F(ServerTransferTest, AWorldTooBigForATickIsSentOverSeveral) {
    std::set<std::uint8_t> parts;
    std::set<std::uint32_t> listed;
    std::uint8_t count = 0;
    std::uint32_t tick = 0;
    do {
        moveTo(_entities.front(), static_cast<float>(tick));
        const auto commands = build(++tick);
        ASSERT_EQ(commands.size(), ServerState::kMaxPartsPerTick);
        for (const auto& command : commands) {
            const snapshot::Snapshot part = decode(command);
            EXPECT_EQ(part.tick, 1U) << "the world of the first tick, whatever changed since";
            EXPECT_EQ(part.flags, snapshot::kPart | snapshot::kComplete);
            count = part.partCount;
            parts.insert(part.part);
            for (const snapshot::SpawnRecord& record : part.spawns) {
                listed.insert(record.networkId);
            }
        }
    } while (parts.size() < count && tick < 10);

    EXPECT_GT(count, ServerState::kMaxPartsPerTick);
    EXPECT_EQ(parts.size(), count);
    EXPECT_EQ(listed.size(), _entities.size());
    EXPECT_EQ(_state->incompleteSnapshotCount(), 0U);

    // Not confirmed: some may be lost, they are sent again. Confirmed: what changed since that tick.
    EXPECT_EQ(decode(build(++tick).front()).tick, 1U);
    confirm(kFirst, 1);
    const auto after = build(++tick);
    ASSERT_EQ(after.size(), 1U);
    const snapshot::Snapshot delta = decode(after.front());
    EXPECT_EQ(delta.tick, tick);
    EXPECT_EQ(delta.updates.size(), 1U);
}

TEST_F(ServerTransferTest, ItsPartsCarryTheInputAppliedAtItsTick) {
    confirm(kFirst, 0);  // carries input 1
    PlayerInput input;
    _state->applyInput(kFirst, input);
    EXPECT_EQ(decode(build(1).front()).lastProcessedInput, 1U);
    confirm(kFirst, 0);  // and input 2, which the world of tick 1 does not have
    _state->applyInput(kFirst, input);
    EXPECT_EQ(decode(build(2).front()).lastProcessedInput, 1U);
}

TEST_F(ServerTransferTest, ItsTickIsRememberedLongerThanTheOthers) {
    constexpr std::uint32_t kLate = ServerState::kSnapshotHistory + 20;
    for (std::uint32_t tick = 1; tick <= kLate; ++tick) {
        static_cast<void>(build(tick));
    }
    confirm(kFirst, 1);
    for (std::uint32_t tick = kLate + 1; tick < kLate + 5; ++tick) {  // the next confirmation takes a while too
        const auto commands = build(tick);
        ASSERT_EQ(commands.size(), 1U);
        EXPECT_EQ(decode(commands.front()).flags, 0U);
    }
}

TEST_F(ServerTransferTest, OneThatIsNeverConfirmedStartsAgainFromTheWorldOfNow) {
    for (std::uint32_t tick = 1; tick <= ServerState::kTransferHistory; ++tick) {
        EXPECT_EQ(decode(build(tick).front()).tick, 1U);
    }
    EXPECT_EQ(decode(build(ServerState::kTransferHistory + 1).front()).tick, ServerState::kTransferHistory + 1);
}

TEST_F(ServerDeltaTest, EachClientGetsTheDeltaFromItsOwnBase) {
    makeState();
    join(kFirst);
    join(kSecond);
    const Entity entity = spawnTracked(1.F);
    static_cast<void>(build(1));
    confirm(kFirst, 1);
    moveTo(entity, 2.F);

    const auto commands = build(2);

    ASSERT_EQ(commands.size(), 2U);
    EXPECT_EQ(decode(commands[0]).flags, 0U);                   // the first confirmed: a delta
    EXPECT_EQ(decode(commands[1]).flags, snapshot::kComplete);  // the second did not: the world
}

TEST_F(ServerDeltaTest, ADeltaCarriesTheLastInputOfItsClient) {
    makeState();
    join(kFirst);
    static_cast<void>(build(1));
    confirm(kFirst, 1);  // carries input 1
    PlayerInput input;
    _state->applyInput(kFirst, input);

    EXPECT_EQ(decode(build(2).front()).lastProcessedInput, 1U);
}
