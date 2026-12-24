/*
** EPITECH PROJECT, 2026
** aylo
** File description:
** ClientState
*/

#include "aylo/replication/client/ClientState.hpp"

#include <algorithm>
#include <array>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <limits>
#include <memory>
#include <optional>
#include <span>
#include <string_view>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <variant>
#include <vector>

#include "aylo/ecs/command/Commands.hpp"
#include "aylo/ecs/component/ComponentInfo.hpp"
#include "aylo/ecs/component/Components.hpp"
#include "aylo/ecs/entity/Entity.hpp"
#include "aylo/ecs/type/TypeInfo.hpp"
#include "aylo/ecs/world/World.hpp"
#include "aylo/network/NetworkSettings.hpp"
#include "aylo/network/Types.hpp"
#include "aylo/network/bytes/ByteReader.hpp"
#include "aylo/network/bytes/ByteWriter.hpp"
#include "aylo/network/client/ClientEvent.hpp"
#include "aylo/network/client/NetClient.hpp"
#include "aylo/network/io/Address.hpp"
#include "aylo/replication/MessageType.hpp"
#include "aylo/replication/ReplicationSettings.hpp"
#include "aylo/replication/component/NetworkId.hpp"
#include "aylo/replication/component/Owner.hpp"
#include "aylo/replication/component/PlayerInput.hpp"
#include "aylo/replication/input/InputLayout.hpp"
#include "aylo/replication/input/InputMessage.hpp"
#include "aylo/replication/manifest/Manifest.hpp"
#include "aylo/replication/serialization/EntityMapper.hpp"
#include "aylo/replication/serialization/FieldSerializer.hpp"
#include "aylo/replication/snapshot/Snapshot.hpp"
#include "aylo/replication/state/StateMessage.hpp"
#include "aylo/replication/timesync/TimeSyncMessage.hpp"

namespace aylo::replication::client {
namespace {
/// @brief Turns every reference into the null entity: the mapper of the validation, which touches no state.
class NullMapper final : public serialization::EntityMapper {
  public:
    NullMapper() = default;
    ~NullMapper() override = default;
    NullMapper(const NullMapper& other) = delete;
    NullMapper& operator=(const NullMapper& other) = delete;
    NullMapper(NullMapper&& other) = delete;
    NullMapper& operator=(NullMapper&& other) = delete;

    [[nodiscard]] std::uint32_t toNetwork(const ecs::Entity /*entity*/) const noexcept override { return 0; }

    [[nodiscard]] ecs::Entity toLocal(const std::uint32_t /*networkId*/) const noexcept override { return {}; }
};

/// @brief Gives the local entity of the NetworkIds the client knows.
/// @return Whether a value of @p type is its bytes: no hook, not a tag. Prediction keeps and restores only those.
[[nodiscard]] bool isPlainValue(const ecs::TypeInfo& type) noexcept {
    return type.size > 0 && type.hooks.copy == nullptr && type.hooks.destruct == nullptr;
}

class MapMapper final : public serialization::EntityMapper {
  public:
    /// @param entities The `NetworkId → Entity` map; it must outlive the mapper.
    /// @param unknown Set when a value refers to an entity the map lacks; null, or it must outlive the mapper.
    explicit MapMapper(const std::unordered_map<std::uint32_t, ecs::Entity>& entities, bool* unknown = nullptr) noexcept
        : _entities{&entities}, _unknown{unknown} {}
    ~MapMapper() override = default;
    MapMapper(const MapMapper& other) = delete;
    MapMapper& operator=(const MapMapper& other) = delete;
    MapMapper(MapMapper&& other) = delete;
    MapMapper& operator=(MapMapper&& other) = delete;

    /// @return 0: the client never writes entities to the network.
    [[nodiscard]] std::uint32_t toNetwork(const ecs::Entity /*entity*/) const noexcept override { return 0; }

    [[nodiscard]] ecs::Entity toLocal(const std::uint32_t networkId) const noexcept override {
        const auto found = _entities->find(networkId);
        if (found != _entities->end()) {
            return found->second;
        }
        if (_unknown != nullptr && networkId != 0) {
            *_unknown = true;
        }
        return {};
    }

  private:
    const std::unordered_map<std::uint32_t, ecs::Entity>* _entities;  ///< The `NetworkId → Entity` map.
    bool* _unknown;  ///< Set when a reference is to an entity the map lacks; may be null.
};

/// @brief Gives back the NetworkId of a local entity, to write a value of the world as the server wrote it.
/// @details A search through the map: only a value with an entity field asks, and its entity is usually found first.
class NetworkIdMapper final : public serialization::EntityMapper {
  public:
    /// @param entities The `NetworkId → Entity` map; it must outlive the mapper.
    explicit NetworkIdMapper(const std::unordered_map<std::uint32_t, ecs::Entity>& entities) noexcept
        : _entities{&entities} {}
    ~NetworkIdMapper() override = default;
    NetworkIdMapper(const NetworkIdMapper& other) = delete;
    NetworkIdMapper& operator=(const NetworkIdMapper& other) = delete;
    NetworkIdMapper(NetworkIdMapper&& other) = delete;
    NetworkIdMapper& operator=(NetworkIdMapper&& other) = delete;

    /// @return The NetworkId the entity was received as, or 0 (the null entity) for one the server did not send.
    [[nodiscard]] std::uint32_t toNetwork(const ecs::Entity entity) const noexcept override {
        const auto found = std::ranges::find(*_entities, entity, [](const auto& known) { return known.second; });
        return found == _entities->end() ? 0 : found->first;
    }

    /// @return The null entity: only used to write.
    [[nodiscard]] ecs::Entity toLocal(const std::uint32_t /*networkId*/) const noexcept override { return {}; }

  private:
    const std::unordered_map<std::uint32_t, ecs::Entity>* _entities;  ///< The `NetworkId → Entity` map.
};

/// @brief Tells whether an entity already holds a value received from the server: its own value, written as the
/// server writes it, gives the same bytes. Exact for every serializable type, lists and entity fields included.
[[nodiscard]] bool holdsValue(const ecs::Components& components, const ecs::Entity entity, const ecs::ComponentId id,
                              const ecs::TypeInfo& type, const std::span<const std::byte> received,
                              const serialization::EntityMapper& mapper) {
    if (!components.has(entity, id)) {
        return false;
    }
    if (type.size == 0) {
        return true;  // a tag has no value: having it is holding it
    }
    const std::span<const std::byte> current = components.get(entity, id);
    if (current.size() < type.size || serialization::computeWireSize(type, current) != received.size()) {
        return false;
    }
    network::Bytes bytes(received.size());
    network::bytes::ByteWriter writer{bytes};
    serialization::writeFields(writer, type, current, mapper);
    return writer.isValid() && writer.bytesWritten() == received.size() && std::ranges::equal(bytes, received);
}

/// @brief The key of a component of a replicated entity in ClientState::_pending.
[[nodiscard]] constexpr std::uint64_t pendingKey(const std::uint32_t networkId, const ecs::ComponentId id) noexcept {
    constexpr std::uint64_t kIdBits = 32;
    return (static_cast<std::uint64_t>(networkId) << kIdBits) | id;
}

/// @brief One value of a component read from the network. A type that owns memory (a list field) is a live object,
/// built here and destroyed with this: the world takes a copy of it.
class ReceivedValue {
  public:
    explicit ReceivedValue(const ecs::TypeInfo& type) : _bytes(type.size) {
        if (type.hooks.destruct != nullptr) {
            type.hooks.construct(_bytes.data(), type.hooks.context);
            _owned = &type;
        }
    }
    ~ReceivedValue() {
        if (_owned != nullptr) {
            _owned->hooks.destruct(_bytes.data(), _owned->hooks.context);
        }
    }
    ReceivedValue(const ReceivedValue& other) = delete;
    ReceivedValue& operator=(const ReceivedValue& other) = delete;
    ReceivedValue(ReceivedValue&& other) noexcept
        : _bytes{std::move(other._bytes)}, _owned{std::exchange(other._owned, nullptr)} {}
    ReceivedValue& operator=(ReceivedValue&& other) = delete;

    /// @return The bytes of the value.
    [[nodiscard]] std::span<std::byte> getBytes() noexcept { return _bytes; }

  private:
    std::vector<std::byte> _bytes;         ///< The value; its buffer does not move with this object.
    const ecs::TypeInfo* _owned{nullptr};  ///< The type to destroy the value with; null for plain data.
};

/// @brief Reads one value of a component.
/// @return The value, or nothing when the bytes are not a valid value.
[[nodiscard]] std::optional<ReceivedValue> readValue(const ecs::TypeInfo& type, const std::span<const std::byte> bytes,
                                                     const serialization::EntityMapper& mapper) {
    ReceivedValue value{type};
    network::bytes::ByteReader reader{bytes};
    if (!serialization::readFields(reader, type, value.getBytes(), mapper) || !reader.isFinished()) {
        return std::nullopt;
    }
    return value;
}

/// @brief Keeps the server's value of a component of this client's player in @p authority, for prediction to restore
/// (plain data only); forgets the key of any other.
void keepAuthority(std::unordered_map<std::uint64_t, std::vector<std::byte>>& authority, const std::uint64_t key,
                   const bool owned, const ecs::TypeInfo& type, const std::span<const std::byte> bytes,
                   const serialization::EntityMapper& mapper) {
    if (!owned || !isPlainValue(type)) {
        authority.erase(key);
        return;
    }
    if (std::optional<ReceivedValue> received = readValue(type, bytes, mapper)) {
        const std::span<const std::byte> value = received->getBytes();
        authority.insert_or_assign(key, std::vector<std::byte>(value.begin(), value.end()));
    }
}
}  // namespace

ClientState::ClientState(const network::io::Address& server, const network::NetworkSettings& settings,
                         ecs::World& world)
    : _server{server}, _settings{settings}, _world{&world}, _time{[] { return network::Clock::now(); }} {}

ClientState::~ClientState() = default;

ManifestStatus ClientState::manifestStatus() const noexcept { return _manifestStatus; }

std::string_view ClientState::mismatch() const noexcept { return _mismatch; }

ConnectionStatus ClientState::connectionStatus() const noexcept { return _connection; }

std::optional<network::DisconnectReason> ClientState::disconnectReason() const noexcept { return _disconnectReason; }

std::optional<network::RejectReason> ClientState::rejectReason() const noexcept { return _rejectReason; }

std::optional<network::ClientId> ClientState::clientId() const noexcept { return _clientId; }

const ReplicationSettings& ClientState::serverSettings() const noexcept { return _receiver.serverSettings(); }

std::uint32_t ClientState::lastAppliedTick() const noexcept { return _lastAppliedTick; }

std::uint32_t ClientState::lastWholeTick() const noexcept { return _lastWholeTick; }

std::uint32_t ClientState::lastProcessedInput() const noexcept { return _lastProcessedInput; }

std::size_t ClientState::droppedCount() const noexcept { return _dropped; }

std::size_t ClientState::staleCount() const noexcept { return _stale; }

network::client::NetClient& ClientState::netClient() noexcept { return *_client; }

void ClientState::setInput(const component::PlayerInput& input) {
    if (_manifestStatus == ManifestStatus::kAccepted) {
        _input = input;
    }
}

ecs::Entity ClientState::find(const std::uint32_t networkId) const noexcept {
    const auto found = _entities.find(networkId);
    return found == _entities.end() ? ecs::Entity{} : found->second;
}

std::optional<ecs::Entity> ClientState::localPlayer() const {
    const std::optional<std::uint32_t> networkId = localPlayerId();
    if (!networkId) {
        return std::nullopt;
    }
    return _entities.at(*networkId);
}

std::optional<std::uint32_t> ClientState::localPlayerId() const {
    if (!_clientId) {
        return std::nullopt;
    }
    // The lowest NetworkId wins if the game gave two entities to one client: the answer must not depend on the
    // iteration order of the map.
    std::optional<std::uint32_t> best;
    for (const auto& [networkId, entity] : _entities) {
        const auto* owner = _world->getComponents().get<component::Owner>(entity);
        if (owner != nullptr && owner->client == *_clientId && (!best || networkId < *best)) {
            best = networkId;
        }
    }
    return best;
}

void ClientState::setTimeSource(TimeSource source) { _time = std::move(source); }

void ClientState::connect() {
    _client = std::make_unique<network::client::NetClient>(_server, _settings);
    _connection = ConnectionStatus::kConnecting;
    _serverReady = false;
    _clock.reset();  // the server may be another one: its clock is found again
    _lastPing.reset();
    _client->connect(_time());
}

void ClientState::reconnect(const network::io::Address& server, ecs::Commands& commands) {
    disconnect();
    for (const auto& [networkId, entity] : _entities) {
        commands.despawn(entity);
    }
    _entities.clear();
    _reserved.clear();
    _pending.clear();
    _interpolator = Interpolator{};
    _receiver = manifest::ManifestReceiver{};
    _manifest.reset();
    _manifestStatus = ManifestStatus::kWaiting;
    _mismatch.clear();
    _componentSizes.clear();
    _lastAppliedTick = 0;
    _lastWholeTick = 0;
    _lastProcessedInput = 0;
    _partTick = 0;
    _partCount = 0;
    _partsSeen.reset();
    _partListed.clear();
    _partUnresolved.clear();
    _recentInputs.clear();
    _inputSampled = false;
    _input.reset();
    _unconfirmed.clear();
    _confirmedButtons = 0;
    _suspended = false;
    _reconcilePending = false;
    _authority.clear();
    _shown.clear();
    _packets.clear();
    _states.clear();
    _clientId.reset();
    _disconnectReason.reset();
    _rejectReason.reset();
    _server = server;
    connect();
}

void ClientState::disconnect() {
    if (!_client || (_connection != ConnectionStatus::kConnecting && _connection != ConnectionStatus::kConnected)) {
        return;
    }
    _client->disconnect(_time());
    _connection = ConnectionStatus::kDisconnected;
    _disconnectReason = network::DisconnectReason::kGraceful;
    _serverReady = false;
}

const network::io::Address& ClientState::serverAddress() const noexcept { return _server; }

void ClientState::setAutoConnect(const bool autoConnect) noexcept { _autoConnect = autoConnect; }

bool ClientState::autoConnects() const noexcept { return _autoConnect; }

void ClientState::receive(input::InputLayout& inputs, ecs::Commands& commands) {
    if (!_client) {
        return;
    }
    _client->poll(_time());
    for (const network::client::ClientEvent& clientEvent : _client->takeEvents()) {
        handle(clientEvent, inputs, commands);
    }
}

void ClientState::handle(const network::client::ClientEvent& clientEvent, input::InputLayout& inputs,
                         ecs::Commands& commands) {
    if (const auto* accepted = std::get_if<network::client::ConnectionAccepted>(&clientEvent)) {
        _connection = ConnectionStatus::kConnected;
        _clientId = accepted->client;
        return;
    }
    if (const auto* left = std::get_if<network::client::Disconnected>(&clientEvent)) {
        _connection = ConnectionStatus::kDisconnected;
        _serverReady = false;
        _disconnectReason = left->reason;
        return;
    }
    if (const auto* failed = std::get_if<network::client::ConnectFailed>(&clientEvent)) {
        _connection = ConnectionStatus::kFailed;
        _rejectReason = failed->reason;
        return;
    }
    const auto& message = std::get<network::client::ServerMessage>(clientEvent);
    if (message.payload.empty()) {
        ++_dropped;
        return;
    }
    const auto type = static_cast<std::uint8_t>(message.payload.front());
    if (type == static_cast<std::uint8_t>(MessageType::kSnapshot)) {
        // The server sends snapshots to the clients that sent their `Ready` only.
        _serverReady = _serverReady || _manifestStatus == ManifestStatus::kAccepted;
        static_cast<void>(applySnapshot(message.payload, commands));
        return;
    }
    if (type == static_cast<std::uint8_t>(MessageType::kCustomPacket)) {
        if (_manifestStatus != ManifestStatus::kAccepted || _packets.size() >= kMaxPendingPackets) {
            ++_dropped;
        } else {
            _serverReady = true;  // it sends packets to the clients that are ready only
            _packets.push_back(message.payload);
        }
        return;
    }
    if (type == static_cast<std::uint8_t>(MessageType::kTimePong)) {
        const std::optional<timesync::TimePong> pong = timesync::decodePong(message.payload);
        if (!pong || !_clock.addSample(pong->clientTime, localSeconds(), pong->serverTime)) {
            ++_dropped;  // malformed, from the future, or too slow to tell anything
        }
        return;
    }
    if (type == static_cast<std::uint8_t>(MessageType::kState)) {
        std::optional<state::StateMessage> decoded = state::decodeState(message.payload);
        if (!decoded || _manifestStatus != ManifestStatus::kAccepted || _states.size() >= kMaxPendingPackets) {
            ++_dropped;
        } else {
            _states.push_back(std::move(*decoded));
        }
        return;
    }
    const bool isManifest = type >= static_cast<std::uint8_t>(MessageType::kManifestComponent) &&
                            type <= static_cast<std::uint8_t>(MessageType::kManifestEnd);
    if (!isManifest || _manifestStatus != ManifestStatus::kWaiting || !_receiver.receive(message.payload)) {
        ++_dropped;
        return;
    }
    if (_receiver.isComplete()) {
        checkManifest(inputs);
    }
}

void ClientState::checkManifest(input::InputLayout& inputs) {
    inputs.freeze();
    manifest::ManifestCheck result = _receiver.check(*_world, inputs);
    if (!result.manifest) {
        _manifestStatus = ManifestStatus::kMismatch;
        _mismatch = std::move(result.mismatch);
        if (_client) {
            _client->disconnect(_time(), network::DisconnectReason::kManifestMismatch);
        }
        return;
    }
    _manifest = std::move(result.manifest);
    _componentSizes = snapshot::computeComponentSizes(*_manifest, *_world);
    _manifestStatus = ManifestStatus::kAccepted;
    if (_client) {
        _client->sendReady();
    }
}

bool ClientState::isLive(const ecs::Entity entity) const {
    return _world->isAlive(entity) || _reserved.contains(entity);
}

bool ClientState::validate(const snapshot::Snapshot& decoded, const manifest::Manifest& manifest) const {
    const auto& registry = _world->getComponents().getRegistry();
    const NullMapper mapper;
    const auto isValid = [&](const std::vector<snapshot::ComponentValue>& values) {
        return std::ranges::all_of(values, [&](const snapshot::ComponentValue& value) {
            const std::optional<ecs::ComponentId> id = manifest.toLocal(value.shortId);
            const ecs::ComponentInfo* info = id ? registry.findById(*id) : nullptr;
            return info != nullptr && readValue(info->type, value.bytes, mapper).has_value();
        });
    };
    return std::ranges::all_of(decoded.spawns,
                               [&](const snapshot::SpawnRecord& record) { return isValid(record.components); }) &&
           std::ranges::all_of(decoded.updates,
                               [&](const snapshot::UpdateRecord& record) { return isValid(record.components); }) &&
           std::ranges::all_of(decoded.removals, [&](const snapshot::RemovalRecord& record) {
               return manifest.toLocal(record.shortId).has_value();
           });
}

void ClientState::spawnEntities(const snapshot::Snapshot& decoded, ecs::Commands& commands) {
    for (const snapshot::SpawnRecord& record : decoded.spawns) {
        const auto known = _entities.find(record.networkId);
        if (known != _entities.end() && isLive(known->second)) {
            continue;
        }
        const ecs::Entity entity = commands.spawn().add(component::NetworkId{.value = record.networkId}).getEntity();
        _reserved.insert(entity);
        _entities.insert_or_assign(record.networkId, entity);
    }
}

bool ClientState::writeValues(const std::uint32_t networkId, const std::vector<snapshot::ComponentValue>& values,
                              const manifest::Manifest& manifest, ecs::Commands& commands) {
    const auto entity = _entities.find(networkId);
    if (entity == _entities.end()) {
        return true;
    }
    const ecs::Components& components = _world->getComponents();
    const auto& registry = components.getRegistry();
    bool unknown = false;
    const MapMapper mapper{_entities, &unknown};
    const NetworkIdMapper back{_entities};
    const bool owned = isOwned(entity->second, values, manifest);
    for (const snapshot::ComponentValue& value : values) {
        const std::optional<ecs::ComponentId> id = manifest.toLocal(value.shortId);
        if (!id) {
            continue;
        }
        const ecs::ComponentInfo* info = registry.findById(*id);
        if (info == nullptr) {
            continue;
        }
        const std::uint64_t key = pendingKey(networkId, *id);
        keepAuthority(_authority, key, owned, info->type, value.bytes, mapper);
        if (info->interpolated && owned) {
            // This client's own entity is shown as it comes (and predicted from, when the game predicts): showing it
            // in the past would delay every input of the player by the interpolation delay.
            _interpolator.forget(key);
        } else if (info->interpolated) {
            // Kept for the display, which writes the blended value every frame (interpolate()); written now only if
            // the entity does not have the component yet, so that it has it from this frame.
            if (std::optional<ReceivedValue> received = readValue(info->type, value.bytes, mapper)) {
                _interpolator.record(key, _applyingTick, received->getBytes(), _heldSince);
                if (!_pending.contains(key) && !components.has(entity->second, *id)) {
                    static_cast<void>(commands.add(entity->second, *id, received->getBytes()));
                    _pending.insert(key);
                }
            }
            continue;
        }
        // A value the entity already holds is not written again, so that `Changed` means changed: a snapshot lists
        // every component every time. Unless commands not applied yet touch it: the world is then not up to date.
        if (!_pending.contains(key) && holdsValue(components, entity->second, *id, info->type, value.bytes, back)) {
            continue;
        }
        if (std::optional<ReceivedValue> received = readValue(info->type, value.bytes, mapper)) {
            static_cast<void>(commands.add(entity->second, *id, received->getBytes()));
            _pending.insert(key);
        }
    }
    return !unknown;
}

void ClientState::removeComponents(const snapshot::Snapshot& decoded, const manifest::Manifest& manifest,
                                   ecs::Commands& commands) {
    for (const snapshot::RemovalRecord& record : decoded.removals) {
        const auto entity = _entities.find(record.networkId);
        const std::optional<ecs::ComponentId> id = manifest.toLocal(record.shortId);
        if (entity != _entities.end() && id) {
            static_cast<void>(commands.remove(entity->second, *id));
            _pending.insert(pendingKey(record.networkId, *id));
            _interpolator.forget(pendingKey(record.networkId, *id));
            _authority.erase(pendingKey(record.networkId, *id));
        }
    }
}

void ClientState::forgetValues(const std::uint32_t networkId) {
    constexpr std::uint64_t kIdBits = 32;
    _interpolator.forgetIf([networkId](const std::uint64_t key) { return (key >> kIdBits) == networkId; });
    std::erase_if(_authority, [networkId](const auto& entry) { return (entry.first >> kIdBits) == networkId; });
}

void ClientState::interpolate(const double seconds, ecs::Commands& commands) {
    if (_manifestStatus != ManifestStatus::kAccepted) {
        return;
    }
    const ReplicationSettings& rates = serverSettings();
    _interpolator.setRates(rates.tickRate, rates.snapshotRate);
    _interpolator.advance(seconds);
    const ecs::Components& components = _world->getComponents();
    constexpr std::uint64_t kIdBits = 32;
    for (const std::uint64_t key : _interpolator.keys()) {
        const auto entity = _entities.find(static_cast<std::uint32_t>(key >> kIdBits));
        const auto id = static_cast<ecs::ComponentId>(key & std::numeric_limits<std::uint32_t>::max());
        const ecs::ComponentInfo* info = components.getRegistry().findById(id);
        if (entity == _entities.end() || info == nullptr) {
            continue;
        }
        const std::optional<std::vector<std::byte>> value = _interpolator.sample(key, info->type);
        if (!value) {
            continue;
        }
        // Unchanged: not written again, so that `Changed` means changed.
        if (components.has(entity->second, id) && std::ranges::equal(components.get(entity->second, id), *value)) {
            continue;
        }
        static_cast<void>(commands.add(entity->second, id, *value));
    }
    _interpolator.prune();
}

const Interpolator& ClientState::interpolator() const noexcept { return _interpolator; }

void ClientState::despawnEntities(const snapshot::Snapshot& decoded, ecs::Commands& commands) {
    for (const std::uint32_t networkId : decoded.despawns) {
        const auto entity = _entities.find(networkId);
        if (entity != _entities.end()) {
            commands.despawn(entity->second);
            _entities.erase(entity);
            forgetValues(networkId);
        }
    }
}

bool ClientState::acceptsPart(const snapshot::Snapshot& decoded) const {
    if (decoded.tick > _lastAppliedTick) {
        return true;
    }
    return decoded.tick == _lastAppliedTick && decoded.tick == _partTick && decoded.partCount == _partCount &&
           !_partsSeen.test(decoded.part);
}

void ClientState::removeUnlistedEntities(const std::unordered_set<std::uint32_t>& listed, ecs::Commands& commands) {
    for (auto entity = _entities.begin(); entity != _entities.end();) {
        if (listed.contains(entity->first)) {
            ++entity;
            continue;
        }
        commands.despawn(entity->second);
        forgetValues(entity->first);
        entity = _entities.erase(entity);
    }
}

void ClientState::removeUnlistedComponents(const snapshot::Snapshot& decoded, const manifest::Manifest& manifest,
                                           ecs::Commands& commands) {
    const std::span<const ecs::ComponentId> replicated = manifest.components();
    for (const snapshot::SpawnRecord& record : decoded.spawns) {
        const ecs::Entity entity = find(record.networkId);
        std::vector<bool> isListed(replicated.size(), false);
        for (const snapshot::ComponentValue& value : record.components) {
            isListed.at(value.shortId) = true;
        }
        for (std::size_t shortId = 0; shortId < replicated.size(); ++shortId) {
            if (!isListed.at(shortId)) {
                static_cast<void>(commands.remove(entity, replicated[shortId]));          // NOLINT
                _pending.insert(pendingKey(record.networkId, replicated[shortId]));       // NOLINT
                _interpolator.forget(pendingKey(record.networkId, replicated[shortId]));  // NOLINT
                _authority.erase(pendingKey(record.networkId, replicated[shortId]));      // NOLINT
            }
        }
    }
}

bool ClientState::startParts(const snapshot::Snapshot& decoded) {
    if ((decoded.flags & snapshot::kPart) == 0 || decoded.tick == _partTick) {
        return false;
    }
    _partTick = decoded.tick;
    _partCount = decoded.partCount;
    _partsSeen.reset();
    _partListed.clear();
    _partUnresolved.clear();
    return true;
}

bool ClientState::writeRecords(const snapshot::Snapshot& decoded, const manifest::Manifest& manifest,
                               ecs::Commands& commands) {
    const bool isPart = (decoded.flags & snapshot::kPart) != 0;
    const std::optional<std::uint32_t> player = localPlayerId();
    bool hasPlayer = false;
    const auto write = [&](const auto& record) {
        hasPlayer = hasPlayer || record.networkId == player;
        if (!writeValues(record.networkId, record.components, manifest, commands) && isPart) {
            _partUnresolved.insert_or_assign(record.networkId, record.components);
        }
    };
    std::ranges::for_each(decoded.spawns, write);
    std::ranges::for_each(decoded.updates, write);
    return hasPlayer;
}

bool ClientState::applySnapshot(const std::span<const std::byte> message, ecs::Commands& commands) {
    if (_manifestStatus != ManifestStatus::kAccepted || !_manifest) {
        ++_stale;
        return false;
    }
    const manifest::Manifest& manifest = *_manifest;
    const std::optional<snapshot::Snapshot> decoded = snapshot::decode(message, _componentSizes);
    if (!decoded || !validate(*decoded, manifest)) {
        ++_dropped;
        return false;
    }
    const bool isPart = (decoded->flags & snapshot::kPart) != 0;
    if (isPart ? !acceptsPart(*decoded) : decoded->tick <= _lastAppliedTick) {
        ++_stale;
        return false;
    }
    if (commands.isEmpty()) {
        _reserved.clear();  // what was reserved is alive by now, or gone
        _pending.clear();   // and the world holds what was written
    }

    _applyingTick = decoded->tick;
    _heldSince = _lastWholeTick;
    // Every spawn first, so that a field can refer to an entity spawned by the same snapshot.
    spawnEntities(*decoded, commands);
    const bool startsParts = startParts(*decoded);
    const bool hasPlayer = writeRecords(*decoded, manifest, commands);
    removeComponents(*decoded, manifest, commands);
    despawnEntities(*decoded, commands);
    const bool complete = (decoded->flags & snapshot::kComplete) != 0;
    if (isPart) {
        _partsSeen.set(decoded->part);
    }
    const bool whole = !isPart || _partsSeen.count() == _partCount;
    if (complete) {
        removeUnlistedComponents(*decoded, manifest, commands);
        std::unordered_set<std::uint32_t> single;
        std::unordered_set<std::uint32_t>& listed = isPart ? _partListed : single;
        for (const snapshot::SpawnRecord& record : decoded->spawns) {
            listed.insert(record.networkId);
        }
        if (whole) {
            removeUnlistedEntities(listed, commands);
        }
    }

    _lastAppliedTick = decoded->tick;
    _interpolator.noteSnapshot(decoded->tick);
    if (!isPart || startsParts) {  // the parts of a large world come over several ticks: that is not jitter
        _interpolator.noteArrival(decoded->tick, localSeconds());
    }
    if (whole) {
        for (const auto& [networkId, values] : std::exchange(_partUnresolved, {})) {
            writeValues(networkId, values, manifest, commands);
        }
        _lastWholeTick = decoded->tick;  // a part alone is not the world: the server must not send deltas from it
    }
    if (whole || hasPlayer) {
        // The input and the player's values go together: replaying from one without the other would misplace it.
        _lastProcessedInput = decoded->lastProcessedInput;
        _reconcilePending = true;
    }
    return true;
}

double ClientState::localSeconds() {
    const network::TimePoint now = _time();
    if (!_epoch) {
        _epoch = now;
    }
    return std::chrono::duration<double>{now - *_epoch}.count();
}

std::optional<double> ClientState::serverTime() { return _clock.serverTime(localSeconds()); }

double ClientState::rtt() const noexcept { return _clock.rtt(); }

void ClientState::sendTimePing() {
    const double now = localSeconds();
    const double interval =
        _clock.sampleCount() < timesync::ClockEstimator::kWindow ? kFastPingInterval : kPingInterval;
    if (_lastPing && now - *_lastPing < interval) {
        return;
    }
    _lastPing = now;
    static_cast<void>(_client->send(network::Channel::kUnreliable, timesync::encodePing({.clientTime = now})));
}

std::optional<input::InputSample> ClientState::sampleInput() {
    if (_manifestStatus != ManifestStatus::kAccepted) {
        return std::nullopt;
    }
    const component::PlayerInput input = _input.value_or(component::PlayerInput{});
    std::array<float, component::kMaxInputAxes> axes{};
    // As the server will read them, so that a prediction moves exactly as the server does.
    std::ranges::transform(input.axes, axes.begin(), input::roundTripAxis);
    _recentInputs.push_back({.sequence = _nextInputSequence++,
                             .buttons = input.buttons,
                             .axes = axes,
                             .clientTime = serverTime().value_or(0.0)});
    while (_recentInputs.size() > input::kMaxInputsPerMessage) {
        _recentInputs.pop_front();
    }
    _inputSampled = true;
    return _recentInputs.back();
}

std::optional<network::Bytes> ClientState::nextInputMessage(const input::InputLayout& inputs) {
    if (_manifestStatus != ManifestStatus::kAccepted || !std::exchange(_inputSampled, false)) {
        return std::nullopt;
    }
    return input::encodeInput(
        {
            .lastAppliedSnapshot = _lastWholeTick,
            .inputs = std::vector<input::InputSample>(_recentInputs.begin(), _recentInputs.end()),
        },
        inputs);
}

void ClientState::sendInput(const input::InputLayout& inputs) {
    if (!_client || _connection != ConnectionStatus::kConnected) {
        return;
    }
    sendTimePing();
    if (const std::optional<network::Bytes> message = nextInputMessage(inputs)) {
        static_cast<void>(_client->send(network::Channel::kUnreliable, *message));
        _client->flush(_time());
    }
}

void ClientState::noteDroppedPacket() noexcept { ++_dropped; }

std::vector<network::Bytes> ClientState::takePackets() { return std::exchange(_packets, {}); }

std::vector<state::StateMessage> ClientState::takeStates() { return std::exchange(_states, {}); }

void ClientState::noteDroppedState() noexcept { ++_dropped; }

bool ClientState::sendPacket(const network::Channel channel, const std::span<const std::byte> payload) {
    if (!_client || _connection != ConnectionStatus::kConnected || _manifestStatus != ManifestStatus::kAccepted) {
        return false;
    }
    if (channel != network::Channel::kReliable && !_serverReady) {
        return false;
    }
    const bool queued = _client->send(channel, payload);
    _client->flush(_time());
    return queued;
}

void ClientState::setPredictor(Predictor predictor) { _predictor = std::move(predictor); }

bool ClientState::predicts() const { return _predictor.enabled && _predictor.step && _predictor.enabled(); }

std::size_t ClientState::unconfirmedCount() const noexcept { return _unconfirmed.size(); }

bool ClientState::isPredictionSuspended() const noexcept { return _suspended; }

std::size_t ClientState::correctionCount() const noexcept { return _corrections; }

bool ClientState::isOwned(const ecs::Entity entity, const std::vector<snapshot::ComponentValue>& values,
                          const manifest::Manifest& manifest) const {
    if (!_clientId) {
        return false;
    }
    const ecs::Components& components = _world->getComponents();
    const ecs::ComponentInfo* owner = components.getRegistry().find<component::Owner>();
    if (owner != nullptr) {
        const MapMapper mapper{_entities};
        for (const snapshot::ComponentValue& value : values) {
            if (manifest.toLocal(value.shortId) != owner->type.id) {
                continue;
            }
            std::optional<ReceivedValue> received = readValue(owner->type, value.bytes, mapper);
            if (!received) {
                return false;
            }
            component::Owner read;
            std::memcpy(&read, received->getBytes().data(), sizeof(read));
            return read.client == *_clientId;
        }
    }
    const auto* current = components.get<component::Owner>(entity);
    return current != nullptr && current->client == *_clientId;
}

std::unordered_map<std::uint64_t, std::vector<std::byte>> ClientState::capture(const std::uint32_t networkId,
                                                                               const ecs::Entity entity) const {
    constexpr std::uint64_t kIdBits = 32;
    std::unordered_map<std::uint64_t, std::vector<std::byte>> values;
    const ecs::Components& components = _world->getComponents();
    for (const auto& [key, bytes] : _authority) {
        if ((key >> kIdBits) != networkId) {
            continue;
        }
        const auto id = static_cast<ecs::ComponentId>(key & std::numeric_limits<std::uint32_t>::max());
        const std::span<const std::byte> current = components.get(entity, id);
        values.emplace(key, std::vector<std::byte>(current.begin(), current.end()));
    }
    return values;
}

bool ClientState::restore(const std::uint32_t networkId, const ecs::Entity entity) {
    constexpr std::uint64_t kIdBits = 32;
    bool differed = false;
    ecs::Components& components = _world->getComponents();
    for (const auto& [key, bytes] : _authority) {
        if ((key >> kIdBits) != networkId) {
            continue;
        }
        const auto id = static_cast<ecs::ComponentId>(key & std::numeric_limits<std::uint32_t>::max());
        const std::span<const std::byte> current = components.get(entity, id);
        if (current.size() != bytes.size() || std::ranges::equal(current, bytes)) {
            continue;
        }
        // Plain data only (writeValues() keeps no other): the bytes are the value.
        std::ranges::copy(bytes, components.getMut(entity, id).begin());
        differed = true;
    }
    return differed;
}

void ClientState::step(const ecs::Entity entity, const input::InputSample& input, const std::uint32_t previousButtons) {
    if (auto player = _world->getComponents().getMut<component::PlayerInput>(entity)) {
        player->buttons = input.buttons;
        player->previousButtons = previousButtons;
        player->axes = input.axes;
        player->sequence = input.sequence;
        player->clientTime = input.clientTime;
    }
    _predictor.step();
}

void ClientState::reconcile() {
    if (!std::exchange(_reconcilePending, false)) {
        return;
    }
    while (!_unconfirmed.empty() && _unconfirmed.front().sequence <= _lastProcessedInput) {
        _confirmedButtons = _unconfirmed.front().buttons;
        _unconfirmed.pop_front();
    }
    const std::optional<std::uint32_t> networkId = localPlayerId();
    if (!networkId || !predicts()) {
        _unconfirmed.clear();
        _shown.clear();
        return;
    }
    const ecs::Entity entity = _entities.at(*networkId);
    if (!_world->getComponents().has<component::PlayerInput>(entity)) {
        return;  // not predicted yet: the world holds the server's values
    }
    if (_suspended) {
        // The inputs sent while suspended cannot be replayed: start again from the server's state.
        _suspended = false;
        _unconfirmed.clear();
        _shown.clear();
        static_cast<void>(restore(*networkId, entity));
        return;
    }
    static_cast<void>(restore(*networkId, entity));
    std::uint32_t previous = _confirmedButtons;
    for (const input::InputSample& input : _unconfirmed) {
        step(entity, input, previous);
        previous = input.buttons;
    }
    std::unordered_map<std::uint64_t, std::vector<std::byte>> replayed = capture(*networkId, entity);
    if (!_shown.empty() && replayed != _shown) {
        ++_corrections;  // the server knew something the prediction did not: the player snaps to the replay
    }
    _shown = std::move(replayed);
}

void ClientState::predict(ecs::Commands& commands) {
    if (_manifestStatus != ManifestStatus::kAccepted) {
        return;
    }
    reconcile();
    const std::optional<input::InputSample> sample = sampleInput();
    const std::optional<std::uint32_t> networkId = localPlayerId();
    if (!sample || !networkId || !predicts()) {
        _unconfirmed.clear();
        _shown.clear();
        return;
    }
    const ecs::Entity entity = _entities.at(*networkId);
    if (!_world->getComponents().has<component::PlayerInput>(entity)) {
        commands.add(entity, component::PlayerInput{});  // predicted from the next tick
        return;
    }
    if (_suspended) {
        return;
    }
    if (_unconfirmed.size() >= kMaxUnconfirmedInputs) {
        // No snapshot confirmed an input for a whole ring: stop, never drop one silently (design 7.6).
        _suspended = true;
        return;
    }
    const std::uint32_t previous = _unconfirmed.empty() ? _confirmedButtons : _unconfirmed.back().buttons;
    _unconfirmed.push_back(*sample);
    step(entity, *sample, previous);
    _shown = capture(*networkId, entity);
}
}  // namespace aylo::replication::client
