/*
** EPITECH PROJECT, 2026
** aylo
** File description:
** ServerState
*/

#pragma once

#include <cstddef>
#include <cstdint>
#include <deque>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <variant>
#include <vector>

#include "aylo/ecs/component/ComponentInfo.hpp"
#include "aylo/ecs/entity/Entity.hpp"
#include "aylo/ecs/resource/ResourceTraits.hpp"
#include "aylo/ecs/state/States.hpp"
#include "aylo/ecs/system/DynamicQueries.hpp"
#include "aylo/network/NetworkSettings.hpp"
#include "aylo/network/Types.hpp"
#include "aylo/network/admin/AdminServer.hpp"
#include "aylo/network/admin/AdminSettings.hpp"
#include "aylo/network/protocol/Constants.hpp"
#include "aylo/network/server/NetServer.hpp"
#include "aylo/network/server/RoomMessages.hpp"
#include "aylo/replication/Export.hpp"
#include "aylo/replication/ReplicationSettings.hpp"
#include "aylo/replication/admin/WorldAdmin.hpp"
#include "aylo/replication/component/PlayerInput.hpp"
#include "aylo/replication/event/ClientConnected.hpp"
#include "aylo/replication/event/ClientDisconnected.hpp"
#include "aylo/replication/input/InputBuffer.hpp"
#include "aylo/replication/input/InputLayout.hpp"
#include "aylo/replication/manifest/Manifest.hpp"
#include "aylo/replication/packet/PacketSchema.hpp"
#include "aylo/replication/snapshot/Snapshot.hpp"

namespace aylo::ecs {
class Commands;
class Schedules;
class World;
}  // namespace aylo::ecs

namespace aylo::replication::server {
/// @brief What a network event asks the game to be told: a client joined, or left for good.
using ServerNotification = std::variant<event::ClientConnected, event::ClientDisconnected>;

/// @brief What the server's systems share: the transport, the clients, and the tables that tell which entity has
/// which NetworkId.
///
/// @details The protocol logic is here and not in the systems, which only pass it the events, the queries and the
/// time: every method but start(), receive() and sendSnapshots() needs no socket, so they are tested without an App. It
/// is an ECS resource, named "net.ServerState". It keeps a pointer to the world it was made for, which must outlive it.
class AYLO_REPLICATION_API ServerState {
  public:
    static constexpr std::size_t kMaxPendingPackets =
        32;  ///< The most custom packets kept per client between two takePackets().
    /// @brief How many snapshots the server remembers to build deltas from: about one second at 60 Hz. A client whose
    /// last confirmed snapshot is older gets a complete snapshot.
    static constexpr std::size_t kSnapshotHistory = 64;
    /// @brief How many snapshots the server remembers while a client receives a world over several ticks: the tick of
    /// that world must still be known once the client confirms it.
    static constexpr std::size_t kTransferHistory = 256;
    /// @brief The most messages of snapshots a client is sent in a tick. The transport drops what does not fit in
    /// network::protocol::kMaxDatagramsPerFlush datagrams: some are left for the reliable messages.
    static constexpr std::size_t kMaxPartsPerTick = 6;
    static_assert(kMaxPartsPerTick < network::protocol::kMaxDatagramsPerFlush);

    /// @brief Gives the time of the transport.
    using TimeSource = std::function<network::TimePoint()>;

    /// @param network The transport settings.
    /// @param settings The replication settings. Must be valid when start() is called.
    /// @param world The world the server replicates; it must outlive the state. The components the snapshot reads are
    /// the ones registered now.
    ServerState(const network::NetworkSettings& network, const ReplicationSettings& settings, const ecs::World& world);
    ~ServerState();
    ServerState(const ServerState& other) = delete;
    ServerState& operator=(const ServerState& other) = delete;
    ServerState(ServerState&& other) noexcept = default;
    ServerState& operator=(ServerState&& other) noexcept = default;

    /// @return The server tick of the last snapshot built, 0 before any (also the reference of isSnapshotDue()).
    [[nodiscard]] std::uint32_t serverTick() const noexcept;

    /// @return The number of connected clients.
    [[nodiscard]] std::size_t clientCount() const noexcept;

    /// @return The number of entities with a NetworkId.
    [[nodiscard]] std::size_t entityCount() const noexcept;

    /// @return Whether start() succeeded.
    [[nodiscard]] bool isStarted() const noexcept;

    /// @return The transport, to read its statistics. Only after start().
    [[nodiscard]] network::server::NetServer& netServer() noexcept;

    /// @brief Turns the admin channel on: start() opens it. Does nothing once started, or for an empty token.
    void setAdmin(network::admin::AdminSettings settings);

    /// @return The local port of the admin channel, 0 when it is off. Only after start().
    [[nodiscard]] std::uint16_t adminPort() const;

    /// @return The admin channel, to give it an extension handler; null when it is off. Only after start().
    [[nodiscard]] network::admin::AdminServer* adminServer() noexcept;

    /// @brief Gives the schedules that the admin channel's pause, resume and step requests act on. Call it before
    /// start(); without them those requests are refused.
    void setSchedules(ecs::Schedules* schedules) noexcept;

    /// @brief Gives the commands that the admin channel's world changes (set a value, spawn, despawn) are recorded in,
    /// for the length of a receive(); null takes them back. Without commands those requests are refused.
    void bindCommands(ecs::Commands* commands) noexcept;

    /// @return The manifest sent to the clients. Only after start().
    [[nodiscard]] const manifest::Manifest& manifest() const noexcept;

    /// @return How many inputs were dropped because they could not be decoded.
    [[nodiscard]] std::size_t droppedInputCount() const noexcept;

    /// @return How many messages were ignored: of another type, or from a client that is not connected.
    [[nodiscard]] std::size_t ignoredMessageCount() const noexcept;

    /// @return How many snapshots did not list every entity: a record too big for a message of its own, or more than
    /// snapshot::kMaxParts parts.
    [[nodiscard]] std::size_t incompleteSnapshotCount() const noexcept;

    /// @return How many delta snapshots were sent: what changed since the snapshot a client confirmed, instead of the
    /// complete world.
    [[nodiscard]] std::size_t deltaSnapshotCount() const noexcept;

    /// @return Whether the client is connected.
    [[nodiscard]] bool hasClient(network::ClientId client) const noexcept;

    /// @return The tick of the last snapshot the client says it applied, 0 if none or if the client is unknown.
    [[nodiscard]] std::uint32_t lastAppliedSnapshot(network::ClientId client) const noexcept;

    /// @return The sequence of the last input of the client the server applied, 0 if none or if it is unknown.
    [[nodiscard]] std::uint32_t lastProcessedInput(network::ClientId client) const noexcept;

    /// @return The server clock, in seconds: the time since the first call of this method or of a client's ping, on the
    /// clock of the transport. It is what clients estimate with `aylo.net.serverTime`.
    [[nodiscard]] double serverTime();

    /// @return The smoothed round-trip time to the client, in seconds, or nothing if the client is unknown or not
    /// connected. Only after start().
    [[nodiscard]] std::optional<double> rtt(network::ClientId client) const;

    /// @return The NetworkId of the entity, or nothing if it is not tracked.
    [[nodiscard]] std::optional<std::uint32_t> findNetworkId(ecs::Entity entity) const noexcept;

    /// @return The entity with this NetworkId, or nothing if none is tracked.
    [[nodiscard]] std::optional<ecs::Entity> findEntity(std::uint32_t networkId) const noexcept;

    /// @brief Replaces the source of the transport time (the default is network::Clock::now()), so that a test drives
    /// it with the clock of the App.
    void setTimeSource(TimeSource source);

    /// @brief Checks the settings and the replicated components, freezes the input actions and builds the manifest:
    /// what start() does before it needs a socket.
    /// @param inputs The game's input actions; frozen.
    /// @throws exceptions::ReplicationException When the snapshot rate does not divide the tick rate, or a replicated
    /// component was registered after the state was made.
    /// @throws exceptions::ManifestException When the manifest cannot be built.
    void prepare(input::InputLayout& inputs);

    /// @brief Prepares, opens the socket and gives the manifest to the clients that will join.
    /// @param inputs The game's input actions; frozen.
    /// @throws exceptions::ReplicationException See prepare().
    /// @throws exceptions::ManifestException See prepare().
    /// @throws network::exceptions::SocketException When the port cannot be bound.
    void start(input::InputLayout& inputs);

    /// @brief Receives what arrived, and handles every event.
    /// @param inputs The game's input actions.
    /// @return What the game has to be told, in order.
    [[nodiscard]] std::vector<ServerNotification> receive(const input::InputLayout& inputs,
                                                          const packet::PacketRegistry* packets = nullptr);

    /// @brief Handles one event of the transport: a client joins, leaves, or sends an input.
    /// @param serverEvent The event.
    /// @param inputs The game's input actions, to decode inputs.
    /// @return What the game has to be told, if anything.
    [[nodiscard]] std::optional<ServerNotification> handle(const network::server::ServerEvent& serverEvent,
                                                           const input::InputLayout& inputs);

    /// @brief A custom packet message of a client, not decoded yet.
    struct RawPacket {
        network::ClientId client{};  ///< Who sent it.
        network::Channel channel{};  ///< The channel it came on: it must be the one its schema declares.
        network::Bytes payload;      ///< The message, type byte included.
    };

    /// @brief Takes the custom packets that arrived since the last call, oldest first. At most kMaxPendingPackets per
    /// client are kept between two calls: the rest are dropped and counted, so a client that floods cannot take the
    /// place of another one's commands.
    [[nodiscard]] std::vector<RawPacket> takePackets();

    /// @brief Sends a custom packet message.
    /// @param client The client, or 0 for every connected client.
    /// @param channel How to send it.
    /// @param payload The message (packet::encodePacket()).
    /// @return Whether at least one client queued it: false if @p client is unknown, none is ready, or the transport
    /// refused it for every recipient (its reliable queue is full).
    bool sendPacket(network::ClientId client, network::Channel channel, network::Bytes payload);

    /// @brief Counts a custom packet that the schemas refused (the plugin decodes after takePackets()), and a protocol
    /// error of @p client (0: none), which too many of disconnect (network::server::ServerCore::reportError()).
    void noteDroppedPacket(network::ClientId client = 0);

    /// @return How many custom packets were dropped: too many from one client in a frame, or refused by the schemas.
    [[nodiscard]] std::size_t droppedPacketCount() const noexcept;

    /// @brief Writes the next input of a client in the PlayerInput of its entity: the neutral input when the client is
    /// not connected.
    /// @param client The owner of the entity.
    /// @param input The entity's PlayerInput.
    void applyInput(network::ClientId client, component::PlayerInput& input);

    /// @brief Gives an entity the next NetworkId, if it has none.
    /// @param entity An alive entity that has a replicated component.
    /// @return The new NetworkId (from 1, increasing, never reused), or nothing if the entity is tracked already.
    [[nodiscard]] std::optional<std::uint32_t> track(ecs::Entity entity);

    /// @param tick The current server tick (ecs::Time::tick).
    /// @return Whether a snapshot is due: at least `tickRate / snapshotRate` ticks passed since the last one.
    [[nodiscard]] bool isSnapshotDue(std::uint32_t tick) const noexcept;

    /// @brief Forgets the entities that are not alive, then writes one snapshot per connected client: a delta from the
    /// last snapshot the client confirmed when the server still remembers it (kSnapshotHistory), else the complete
    /// world. One that does not fit in one message is split into parts (snapshot::kPart), all sent in the same tick, at
    /// most kMaxPartsPerTick. A delta that needs more gives the complete world instead, and a world that needs more is
    /// sent over several ticks: the client gets the parts of this tick's world, again and again, until it confirms it.
    /// @param tick The server tick the snapshots carry.
    /// @param replicated The queries of the replicated components, one per component in the order of
    /// query::listReplicatedComponents().
    /// @return One command per connected client and part sent now, by client id; empty when nobody is connected.
    [[nodiscard]] std::vector<network::server::SendMessage> buildSnapshots(std::uint32_t tick,
                                                                           const ecs::DynamicQueries& replicated);

    /// @brief Builds the snapshots, hands them to the transport and sends them now.
    void sendSnapshots(std::uint32_t tick, const ecs::DynamicQueries& replicated);

    /// @brief Sends each ready client, reliably, the value of every state machine the server owns that it has not been
    /// sent yet: a change, or all of them to a client that just joined. A client the transport refuses (not ready yet)
    /// is sent them again at the next call.
    void sendStates(const ecs::States& states);

  private:
    /// @brief The messages of a snapshot, shared by the clients they are sent to.
    using EncodedParts = std::shared_ptr<const std::vector<network::Bytes>>;

    /// @brief A complete world too big for one tick, on its way to a client.
    struct Transfer {
        std::uint32_t tick{0};  ///< The tick of the world, 0 for none. Kept until it confirms a newer one.
        std::uint32_t lastProcessedInput{0};  ///< The last input of the client applied at that tick.
        EncodedParts parts;                   ///< Its messages; null once the client confirmed it.
        std::size_t next{0};                  ///< The part to send next.
    };

    /// @brief What the server keeps of a connected client.
    struct ClientRecord {
        input::InputBuffer inputs;                               ///< Its inputs, waiting for their tick.
        std::uint32_t lastAppliedSnapshot{0};                    ///< The tick of the last snapshot it says it applied.
        std::size_t pendingPackets{0};                           ///< Its custom packets waiting for takePackets().
        std::map<std::string, std::string, std::less<>> states;  ///< The last value of each machine it was sent.
        Transfer transfer;                                       ///< The world it is being sent over several ticks.
    };

    /// @brief The entities listed in a snapshot, and what changed since the snapshot before.
    struct SnapshotFrame {
        std::uint32_t tick{0};                      ///< The server tick of the snapshot.
        std::vector<std::uint32_t> listed;          ///< The NetworkIds of its entities, in increasing order.
        std::unordered_set<std::uint64_t> changed;  ///< deltaKey() of the components changed, added or removed.
        std::vector<std::uint32_t> gone;            ///< The NetworkIds of the entities listed before and not now.
    };

    /// @return The key of a component of an entity in SnapshotFrame::changed.
    [[nodiscard]] static std::uint64_t deltaKey(std::uint32_t networkId, std::uint16_t shortId) noexcept;

    /// @brief Remembers the snapshot of the tick, with what changed since the last one, and forgets the oldest.
    void rememberFrame(std::uint32_t tick, std::map<std::uint32_t, snapshot::SpawnRecord> records);

    /// @return What changed since the snapshot @p base, which the client applied whole, as messages; none: the server
    /// does not remember it, or the delta does not fit in kMaxPartsPerTick messages.
    [[nodiscard]] std::optional<std::vector<network::Bytes>> buildDelta(std::uint32_t base) const;

    /// @brief Adds the next parts of the world @p client is being sent over several ticks to @p commands.
    /// @return Whether it is being sent one: false once it confirmed it, or when it took too long.
    bool continueTransfer(network::ClientId client, ClientRecord& record,
                          std::vector<network::server::SendMessage>& commands) const;

    /// @brief Adds this tick's snapshot of @p client to @p commands.
    /// @param world The complete world of this tick.
    void appendSnapshot(network::ClientId client, const EncodedParts& world,
                        std::vector<network::server::SendMessage>& commands);

    /// @brief Counts a protocol error of @p client with the transport, which disconnects a client that makes too many.
    /// Nothing before start().
    void noteError(network::ClientId client);

    /// @brief Counts and reports a snapshot that did not list every entity.
    void reportIncomplete(std::size_t sent, std::size_t total);

    /// @brief Forgets the tracked entities that are no longer alive.
    void forgetDeadEntities();

    network::NetworkSettings _network;                             ///< The transport settings.
    ReplicationSettings _settings;                                 ///< The replication settings.
    const ecs::World* _world;                                      ///< The world replicated.
    std::vector<ecs::ComponentId> _replicated;                     ///< The components the queries were built from.
    TimeSource _time;                                              ///< The transport time.
    std::optional<network::TimePoint> _epoch;                      ///< The zero of serverTime(), set on first use.
    std::unique_ptr<network::server::NetServer> _server;           ///< Created by start() (a NetServer cannot move).
    std::optional<network::admin::AdminSettings> _adminSettings;   ///< Set by setAdmin().
    std::unique_ptr<network::admin::AdminServer> _admin;           ///< Created by start() when the settings ask.
    std::unique_ptr<admin::WorldAdmin> _worldAdmin;                ///< Answers the world requests of the channel.
    ecs::Schedules* _schedules{nullptr};                           ///< For the pause requests; may be null.
    manifest::Manifest _manifest;                                  ///< What the clients are told to expect.
    std::unordered_map<network::ClientId, ClientRecord> _clients;  ///< The connected clients.
    std::map<std::uint32_t, ecs::Entity> _entities;                ///< By NetworkId, in id order for snapshots.
    std::unordered_map<ecs::Entity, std::uint32_t> _ids;           ///< The NetworkId of each tracked entity.
    std::uint32_t _nextNetworkId{1};                               ///< The id the next tracked entity gets.
    std::uint32_t _serverTick{0};                                  ///< The tick of the last snapshot built.
    std::uint32_t _snapshotInterval{1};                            ///< Ticks between two snapshots, set by start().
    std::size_t _droppedInputs{0};                                 ///< Inputs that could not be decoded.
    const packet::PacketRegistry* _packetRegistry{nullptr};        ///< Set during receive(): validates custom packets.
    std::vector<RawPacket> _packets;                               ///< Custom packets waiting for takePackets().
    std::size_t _droppedPackets{0};                                ///< Custom packets dropped for lack of room.
    std::size_t _ignoredMessages{0};                               ///< Messages that were not inputs of a client.
    std::deque<SnapshotFrame> _frames;  ///< The last snapshots, the newest last (kSnapshotHistory, kTransferHistory).
    std::map<std::uint32_t, snapshot::SpawnRecord> _latest;  ///< The entities of the newest, with every component.
    std::size_t _deltaSnapshots{0};                          ///< Delta snapshots sent.
    std::size_t _incompleteSnapshots{0};                     ///< Snapshots that did not list every entity.
    std::optional<network::TimePoint> _lastWarning;          ///< When the last warning was written.
};

AYLO_ECS_RESOURCE(ServerState, "net.ServerState");
}  // namespace aylo::replication::server
