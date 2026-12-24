/*
** EPITECH PROJECT, 2026
** aylo
** File description:
** ClientState
*/

#pragma once

#include <bitset>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <functional>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <unordered_map>
#include <unordered_set>
#include <vector>

#include "aylo/ecs/entity/Entity.hpp"
#include "aylo/ecs/resource/ResourceTraits.hpp"
#include "aylo/network/NetworkSettings.hpp"
#include "aylo/network/Types.hpp"
#include "aylo/network/client/ClientEvent.hpp"
#include "aylo/network/client/NetClient.hpp"
#include "aylo/network/io/Address.hpp"
#include "aylo/replication/Export.hpp"
#include "aylo/replication/ReplicationSettings.hpp"
#include "aylo/replication/client/Interpolator.hpp"
#include "aylo/replication/component/PlayerInput.hpp"
#include "aylo/replication/input/InputLayout.hpp"
#include "aylo/replication/input/InputMessage.hpp"
#include "aylo/replication/manifest/Manifest.hpp"
#include "aylo/replication/manifest/ManifestReceiver.hpp"
#include "aylo/replication/snapshot/Snapshot.hpp"
#include "aylo/replication/state/StateMessage.hpp"
#include "aylo/replication/timesync/ClockEstimator.hpp"

namespace aylo::ecs {
class Commands;
class World;
}  // namespace aylo::ecs

namespace aylo::replication::client {
/// @brief Where the check of the server's manifest stands.
enum class ManifestStatus : std::uint8_t {
    kWaiting,   ///< The manifest is not complete yet (or the client is not connected).
    kAccepted,  ///< The server and the client agree: snapshots are applied and inputs are sent.
    kMismatch,  ///< They differ: mismatch() tells how, and the client disconnects.
};

/// @brief Where the connection to the server stands.
enum class ConnectionStatus : std::uint8_t {
    kIdle,          ///< connect() was not called.
    kConnecting,    ///< The handshake is under way.
    kConnected,     ///< The server accepted the connection.
    kDisconnected,  ///< An accepted connection ended: see disconnectReason().
    kFailed,        ///< The connection could not be established: see rejectReason().
};

/// @brief What the client's systems share, and what the game reads: the transport, the manifest, the
/// `NetworkId → Entity` map and the inputs sent.
///
/// @details The protocol logic is here and not in the systems, which only pass it the layout and the command buffer:
/// only connect(), receive() and sendInput() need a socket, so handle() and applySnapshot() are tested without an App.
/// Nothing that comes from the network throws: a malformed message is dropped and counted. The writes to the world go
/// through the Commands, applied after the phase. It is an ECS resource, named "net.ClientState", and keeps a pointer
/// to the world it was made for, which must outlive it.
// The fields are grouped by meaning, not by size.
// NOLINTNEXTLINE(clang-analyzer-optin.performance.Padding)
class AYLO_REPLICATION_API ClientState {
  public:
    static constexpr std::size_t kMaxPendingPackets = 256;  ///< The most custom packets kept between two receive().
    static constexpr double kFastPingInterval = 0.1;        ///< Seconds between pings until the clock has a window.
    static constexpr double kPingInterval = 1.0;            ///< Seconds between pings once it has.

    /// @brief Gives the time of the transport.
    using TimeSource = std::function<network::TimePoint()>;

    /// @param server The address of the server.
    /// @param settings The transport settings.
    /// @param world The client's world, once every plugin registered its types; it must outlive the state.
    ClientState(const network::io::Address& server, const network::NetworkSettings& settings, ecs::World& world);
    ~ClientState();
    ClientState(const ClientState& other) = delete;
    ClientState& operator=(const ClientState& other) = delete;
    ClientState(ClientState&& other) noexcept = default;
    ClientState& operator=(ClientState&& other) noexcept = default;

    /// @return Where the check of the manifest stands.
    [[nodiscard]] ManifestStatus manifestStatus() const noexcept;

    /// @return What differs from the server, for the player; empty unless the status is kMismatch.
    [[nodiscard]] std::string_view mismatch() const noexcept;

    /// @return Where the connection stands.
    [[nodiscard]] ConnectionStatus connectionStatus() const noexcept;

    /// @return Why the accepted connection ended, if it did.
    [[nodiscard]] std::optional<network::DisconnectReason> disconnectReason() const noexcept;

    /// @return Why the server refused the connection, if it did (nothing when it did not answer either).
    [[nodiscard]] std::optional<network::RejectReason> rejectReason() const noexcept;

    /// @return The id the server gave to this client, once connected.
    [[nodiscard]] std::optional<network::ClientId> clientId() const noexcept;

    /// @return The settings the server sent at the end of the manifest (the defaults before).
    [[nodiscard]] const ReplicationSettings& serverSettings() const noexcept;

    /// @return The tick of the last snapshot applied, 0 before any.
    [[nodiscard]] std::uint32_t lastAppliedTick() const noexcept;

    /// @return The tick of the last snapshot applied whole (every part of a split one), 0 if none: what the inputs
    /// confirm to the server, which sends what changed since it.
    [[nodiscard]] std::uint32_t lastWholeTick() const noexcept;

    /// @return The last input of this client the server had applied when it wrote the last snapshot applied, 0 if
    /// none.
    [[nodiscard]] std::uint32_t lastProcessedInput() const noexcept;

    /// @return How many messages were dropped because they could not be decoded or were not expected.
    [[nodiscard]] std::size_t droppedCount() const noexcept;

    /// @return How many snapshots were dropped because a newer one was applied already, or the manifest was not
    /// accepted yet.
    [[nodiscard]] std::size_t staleCount() const noexcept;

    /// @return The transport. Only after connect().
    [[nodiscard]] network::client::NetClient& netClient() noexcept;

    /// @return The estimate of the server clock now, in seconds (what `aylo.net.serverTime` returns), or nothing until
    /// the first answer of the server to a ping, and again after a new connect(). Not const: it reads the clock.
    [[nodiscard]] std::optional<double> serverTime();

    /// @return The smoothed round trip to the server, in seconds, 0 until the first answer.
    [[nodiscard]] double rtt() const noexcept;

    /// @brief How many inputs prediction keeps unconfirmed: about one second at 60 ticks a second. When the ring is
    /// full, prediction stops until the next snapshot (design 7.6, "Ring overflow").
    static constexpr std::size_t kMaxUnconfirmedInputs = 64;

    /// @brief What runs the predicted systems of the game once: the client plugin gives Schedules::hasPredicted() and
    /// Schedules::runPredicted(); a test gives its own step.
    struct Predictor {
        std::function<bool()> enabled;  ///< Whether the game has predicted systems.
        std::function<void()> step;     ///< Runs them once, on the entities with a PlayerInput.
    };

    /// @brief Sets what runs the predicted systems; without one (the default), nothing is predicted.
    void setPredictor(Predictor predictor);

    /// @brief FixedUpdate: reconcile(), then numbers the input of the tick (sampleInput()) and, when the game has
    /// predicted systems and the local player is known, writes it in the player's PlayerInput and runs them on it.
    /// @param commands Where a PlayerInput is added to the local player that has none (it is predicted from the next
    /// tick).
    void predict(ecs::Commands& commands);

    /// @brief After a snapshot was applied (its commands flushed): drops the inputs it confirms, restores the local
    /// player to the server's last values and replays the inputs left. Nothing when no snapshot came since the last
    /// call, or nothing is predicted.
    void reconcile();

    /// @brief Numbers the input stored by setInput() for this tick and keeps it for the next input message (with the
    /// two before). Nothing until the manifest is accepted.
    /// @return The input numbered, or nothing.
    std::optional<input::InputSample> sampleInput();

    /// @return How many predicted inputs the server has not confirmed yet.
    [[nodiscard]] std::size_t unconfirmedCount() const noexcept;

    /// @return Whether prediction stopped because the ring was full; the next snapshot applied resumes it.
    [[nodiscard]] bool isPredictionSuspended() const noexcept;

    /// @return How many times reconcile() found the replayed player away from where prediction had put it.
    [[nodiscard]] std::size_t correctionCount() const noexcept;

    /// @brief Stores the input of the game for the frame; ignored until the manifest is accepted.
    /// @param input The input the game read from the player. Its buttons and axes are sent.
    void setInput(const component::PlayerInput& input);

    /// @param networkId The NetworkId of an entity of the server.
    /// @return The local entity, or the null entity if none is known.
    [[nodiscard]] ecs::Entity find(std::uint32_t networkId) const noexcept;

    /// @return The entity whose Owner is the id of this client, if there is one. Not noexcept: it reads the components
    /// of the world.
    [[nodiscard]] std::optional<ecs::Entity> localPlayer() const;

    /// @brief Replaces the source of the transport time (the default is network::Clock::now()), so that a test drives
    /// it with the clock of the App.
    void setTimeSource(TimeSource source);

    /// @brief Opens the socket and starts the handshake.
    /// @throws network::exceptions::SocketException When the socket cannot be opened.
    void connect();

    /// @brief Starts a new connection to @p server: leaves the current one politely, and drops what the last one left
    /// (its replicated entities, recorded in @p commands, its manifest, snapshots, inputs, packets and states), so the
    /// new one starts as a first connection does.
    /// @throws network::exceptions::SocketException When the socket cannot be opened.
    void reconnect(const network::io::Address& server, ecs::Commands& commands);

    /// @brief Leaves the server politely, so that it tells the game at once (disconnectReason() is kGraceful). The
    /// replicated entities stay until the next connection. Nothing while not connecting nor connected.
    void disconnect();

    /// @brief Whether the client plugin connects at start (the default), or waits for a script.
    void setAutoConnect(bool autoConnect) noexcept;

    /// @return Whether the client plugin connects at start.
    [[nodiscard]] bool autoConnects() const noexcept;

    /// @return The server this client connects to: the settings', or the last reconnect()'s.
    [[nodiscard]] const network::io::Address& serverAddress() const noexcept;

    /// @brief Receives what arrived, and handles every event.
    /// @param inputs The client's input actions.
    /// @param commands Where the changes to the world are recorded.
    void receive(input::InputLayout& inputs, ecs::Commands& commands);

    /// @brief Handles one event of the transport: the connection, a message of the manifest, a snapshot.
    /// @param clientEvent The event.
    /// @param inputs The client's input actions; frozen once the manifest is checked.
    /// @param commands Where the changes to the world are recorded.
    void handle(const network::client::ClientEvent& clientEvent, input::InputLayout& inputs, ecs::Commands& commands);

    /// @brief Applies a snapshot, all or nothing, if it is newer than the last one applied. A part (snapshot::kPart)
    /// is applied when it is of a newer tick, or of the last tick and not applied yet; once every part of a complete
    /// snapshot is in, the entities none of them listed are removed.
    /// @param message The bytes of the message, starting with the message type.
    /// @param commands Where the changes to the world are recorded.
    /// @return Whether the snapshot was applied; a dropped one leaves the world and the state as they were.
    bool applySnapshot(std::span<const std::byte> message, ecs::Commands& commands);

    /// @brief Moves the display of the interpolated components by a frame and records their blended values in the
    /// commands (Interpolator): what the server moves glides between its snapshots. Nothing before the manifest.
    /// @param seconds The frame's duration.
    void interpolate(double seconds, ecs::Commands& commands);

    /// @return The interpolation of the components that ask for it.
    [[nodiscard]] const Interpolator& interpolator() const noexcept;

    /// @brief Writes the kInput message: the last input numbered by sampleInput() and the two before, oldest first,
    /// and the tick of the last snapshot applied whole. A message is written once per input numbered: the server
    /// applies one input a tick.
    /// @param inputs The client's input actions.
    /// @return The bytes, or nothing when no input was numbered since the last message, or until the manifest is
    /// accepted.
    [[nodiscard]] std::optional<network::Bytes> nextInputMessage(const input::InputLayout& inputs);

    /// @brief Sends nextInputMessage() unreliably and flushes. Does nothing when there is none or when not connected.
    /// @param inputs The client's input actions.
    void sendInput(const input::InputLayout& inputs);

    /// @brief Counts a custom packet that the schemas refused (the plugin decodes after takePackets()).
    void noteDroppedPacket() noexcept;

    /// @brief Takes the custom packet messages the server sent since the last call, oldest first. At most
    /// kMaxPendingPackets are kept between two calls: the rest are dropped.
    [[nodiscard]] std::vector<network::Bytes> takePackets();

    /// @brief Takes the values of state machines the server sent since the last call, oldest first. At most
    /// kMaxPendingPackets are kept between two calls: the rest are dropped.
    [[nodiscard]] std::vector<state::StateMessage> takeStates();

    /// @brief Counts a state value that names no machine the server owns here, or no value of it.
    void noteDroppedState() noexcept;

    /// @brief Sends a custom packet message to the server.
    /// @param channel How to send it.
    /// @param payload The message (packet::encodePacket()).
    /// @return Whether it was handed to the transport: false when the client is not connected, the manifest is not
    /// accepted, or the transport refused it. An unreliable packet also waits until the server is known to be ready
    /// (a snapshot or a packet came from it): the server drops what it gets before the client's `Ready`, and an
    /// unreliable message may reach it ahead of that `Ready`, even in the same datagram. Reliable packets are
    /// delivered after `Ready`, in order, so they need not wait.
    bool sendPacket(network::Channel channel, std::span<const std::byte> payload);

  private:
    /// @brief Checks the manifest once it is complete; accepts it or disconnects.
    void checkManifest(input::InputLayout& inputs);

    /// @brief Tells whether a mapped entity exists, or is reserved by a command not flushed yet.
    [[nodiscard]] bool isLive(ecs::Entity entity) const;

    /// @brief Decodes every value of a snapshot without touching the world: whether it can be applied.
    [[nodiscard]] bool validate(const snapshot::Snapshot& decoded, const manifest::Manifest& manifest) const;

    /// @brief Records the spawn of every entity of the snapshot the client does not have.
    void spawnEntities(const snapshot::Snapshot& decoded, ecs::Commands& commands);

    /// @brief Records the values of the components of an entity, but those it already holds: the world sees a
    /// replicated component change only when its value does.
    /// @return Whether they all refer to entities the client knows: a reference to one it does not know is null.
    bool writeValues(std::uint32_t networkId, const std::vector<snapshot::ComponentValue>& values,
                     const manifest::Manifest& manifest, ecs::Commands& commands);

    /// @brief Gives up the parts of an older tick, if the snapshot is the first part received of a newer one.
    /// @return Whether it is.
    bool startParts(const snapshot::Snapshot& decoded);

    /// @brief Records the values of every spawn and update of the snapshot. Those of a part that refer to an entity
    /// not received yet are kept, to be written again once every part is in.
    /// @return Whether the snapshot lists this client's player.
    bool writeRecords(const snapshot::Snapshot& decoded, const manifest::Manifest& manifest, ecs::Commands& commands);

    /// @brief Records the removal of the components the snapshot lists.
    void removeComponents(const snapshot::Snapshot& decoded, const manifest::Manifest& manifest,
                          ecs::Commands& commands);

    /// @brief Forgets the interpolated values and the server's values kept for prediction of every component of the
    /// entity @p networkId.
    void forgetValues(std::uint32_t networkId);

    /// @return The NetworkId of localPlayer().
    [[nodiscard]] std::optional<std::uint32_t> localPlayerId() const;

    /// @return Whether a snapshot's values for @p entity belong to this client's player: their Owner, or the
    /// entity's when they have none, names this client.
    [[nodiscard]] bool isOwned(ecs::Entity entity, const std::vector<snapshot::ComponentValue>& values,
                               const manifest::Manifest& manifest) const;

    /// @return Whether the game predicts: a predictor is set and the game has predicted systems.
    [[nodiscard]] bool predicts() const;

    /// @return The current values in @p entity of the components kept for the entity @p networkId.
    [[nodiscard]] std::unordered_map<std::uint64_t, std::vector<std::byte>> capture(std::uint32_t networkId,
                                                                                    ecs::Entity entity) const;

    /// @brief Writes the server's last values of the entity @p networkId into @p entity, where they differ.
    /// @return Whether any value differed.
    bool restore(std::uint32_t networkId, ecs::Entity entity);

    /// @brief Writes @p input in the PlayerInput of @p entity, with @p previousButtons, and runs the predicted systems.
    void step(ecs::Entity entity, const input::InputSample& input, std::uint32_t previousButtons);

    /// @brief Records the despawn of the entities the snapshot lists, and forgets them.
    void despawnEntities(const snapshot::Snapshot& decoded, ecs::Commands& commands);

    /// @brief Tells whether a part (snapshot::kPart) may be applied: of a newer tick than the last snapshot applied, or
    /// of the same tick, of as many parts, and not applied yet.
    [[nodiscard]] bool acceptsPart(const snapshot::Snapshot& decoded) const;

    /// @brief Of a complete snapshot, or of a part of one: records the removal of the components its records do not
    /// list, since a record lists all of its entity's.
    void removeUnlistedComponents(const snapshot::Snapshot& decoded, const manifest::Manifest& manifest,
                                  ecs::Commands& commands);

    /// @brief Of a complete snapshot, once all of it is in: records the despawn of the entities it does not list, and
    /// forgets them.
    void removeUnlistedEntities(const std::unordered_set<std::uint32_t>& listed, ecs::Commands& commands);

    network::io::Address _server;        ///< The server's address.
    network::NetworkSettings _settings;  ///< The transport settings.
    ecs::World* _world;                  ///< The world replicated into.
    /// @return The local clock, in seconds since the first call.
    [[nodiscard]] double localSeconds();

    /// @brief Sends a ping when one is due: every kFastPingInterval while the clock is being found, then every
    /// kPingInterval.
    void sendTimePing();

    TimeSource _time;                                            ///< The transport time.
    std::unique_ptr<network::client::NetClient> _client;         ///< Created by connect().
    ConnectionStatus _connection{ConnectionStatus::kIdle};       ///< Where the connection stands.
    std::optional<network::ClientId> _clientId;                  ///< Given by the server.
    std::optional<network::DisconnectReason> _disconnectReason;  ///< Why the connection ended.
    std::optional<network::RejectReason> _rejectReason;          ///< Why the connection was refused.
    manifest::ManifestReceiver _receiver;                        ///< Collects the manifest.
    std::optional<manifest::Manifest> _manifest;                 ///< Set once accepted.
    ManifestStatus _manifestStatus{ManifestStatus::kWaiting};    ///< The result of the check.
    std::string _mismatch;                                       ///< The first difference, if any.
    std::vector<std::size_t> _componentSizes;                    ///< The wire size of each component by short id.
    std::unordered_map<std::uint32_t, ecs::Entity> _entities;    ///< NetworkId → local entity.
    std::unordered_set<ecs::Entity> _reserved;                   ///< Entities spawned by commands not flushed yet.
    std::unordered_set<std::uint64_t>
        _pending;                          ///< Components (NetworkId, ComponentId) commands not flushed yet touch.
    std::uint32_t _lastAppliedTick{0};     ///< The tick of the last snapshot applied.
    std::uint32_t _lastWholeTick{0};       ///< The tick of the last snapshot applied whole: every part of it.
    std::uint32_t _applyingTick{0};        ///< While a snapshot is applied: its tick.
    std::uint32_t _heldSince{0};           ///< While a snapshot is applied: the last tick applied whole before it.
    Interpolator _interpolator;            ///< The values of the interpolated components.
    std::uint32_t _lastProcessedInput{0};  ///< The last input the server's values of this client's player include.
    std::uint32_t _partTick{0};            ///< The tick of the parts being put together.
    std::uint8_t _partCount{0};            ///< How many parts that tick has.
    std::bitset<snapshot::kMaxParts> _partsSeen;    ///< The parts of that tick already applied.
    std::unordered_set<std::uint32_t> _partListed;  ///< The NetworkIds those parts listed.
    /// @brief The values of those parts that refer to an entity no part has brought yet, by NetworkId: written again
    /// once every part is in.
    std::unordered_map<std::uint32_t, std::vector<snapshot::ComponentValue>> _partUnresolved;
    std::uint32_t _nextInputSequence{1};           ///< The sequence of the next input sent.
    std::optional<component::PlayerInput> _input;  ///< The game's input for the frame.
    std::deque<input::InputSample> _recentInputs;  ///< The last three, oldest first.
    bool _inputSampled{false};                     ///< An input was numbered since the last message.
    Predictor _predictor;                          ///< Runs the predicted systems; empty: nothing is predicted.
    std::deque<input::InputSample> _unconfirmed;   ///< Predicted inputs the server has not confirmed, oldest first.
    std::uint32_t _confirmedButtons{0};            ///< The buttons of the last input confirmed.
    bool _suspended{false};                        ///< Prediction stopped: the ring was full.
    bool _reconcilePending{false};                 ///< A snapshot was applied since the last reconcile().
    std::size_t _corrections{0};                   ///< See correctionCount().
    /// @brief The server's last value of each plain-data component of this client's player, by (NetworkId,
    /// ComponentId): what prediction restores before it replays, since a delta leaves out what did not change.
    std::unordered_map<std::uint64_t, std::vector<std::byte>> _authority;
    std::unordered_map<std::uint64_t, std::vector<std::byte>>
        _shown;                                ///< The player's values after the last prediction.
    timesync::ClockEstimator _clock;           ///< The server clock, from the pings.
    std::optional<network::TimePoint> _epoch;  ///< The zero of the local clock, set on first use.
    std::optional<double> _lastPing;           ///< The local clock when the last ping was sent.
    std::vector<network::Bytes> _packets;      ///< Custom packets waiting for takePackets().
    std::vector<state::StateMessage> _states;  ///< State values waiting for takeStates().
    bool _serverReady{false};                  ///< The server answered after our `Ready`.
    bool _autoConnect{true};                   ///< Whether the plugin connects at start.
    std::size_t _dropped{0};                   ///< Messages that could not be used.
    std::size_t _stale{0};                     ///< Snapshots that were not applied.
};

AYLO_ECS_RESOURCE(ClientState, "net.ClientState");
}  // namespace aylo::replication::client
