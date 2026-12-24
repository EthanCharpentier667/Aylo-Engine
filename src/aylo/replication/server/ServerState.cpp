/*
** EPITECH PROJECT, 2026
** aylo
** File description:
** ServerState
*/

#include "aylo/replication/server/ServerState.hpp"

#include <algorithm>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <format>
#include <functional>
#include <iostream>
#include <iterator>
#include <limits>
#include <map>
#include <memory>
#include <optional>
#include <ranges>
#include <set>
#include <span>
#include <string>
#include <string_view>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <variant>
#include <vector>

#include "aylo/ecs/component/ComponentInfo.hpp"
#include "aylo/ecs/component/Components.hpp"
#include "aylo/ecs/entity/Entity.hpp"
#include "aylo/ecs/query/QueryMatch.hpp"
#include "aylo/ecs/state/States.hpp"
#include "aylo/ecs/system/DynamicQueries.hpp"
#include "aylo/ecs/type/TypeInfo.hpp"
#include "aylo/ecs/world/World.hpp"
#include "aylo/network/NetworkSettings.hpp"
#include "aylo/network/Types.hpp"
#include "aylo/network/admin/AdminProtocol.hpp"
#include "aylo/network/admin/AdminServer.hpp"
#include "aylo/network/admin/AdminSettings.hpp"
#include "aylo/network/bytes/ByteWriter.hpp"
#include "aylo/network/protocol/Constants.hpp"
#include "aylo/network/server/ClientInfo.hpp"
#include "aylo/network/server/NetServer.hpp"
#include "aylo/network/server/RoomMessages.hpp"
#include "aylo/replication/MessageType.hpp"
#include "aylo/replication/ReplicationSettings.hpp"
#include "aylo/replication/component/PlayerInput.hpp"
#include "aylo/replication/event/ClientConnected.hpp"
#include "aylo/replication/event/ClientDisconnected.hpp"
#include "aylo/replication/exceptions/ReplicationExceptions.hpp"
#include "aylo/replication/input/InputLayout.hpp"
#include "aylo/replication/input/InputMessage.hpp"
#include "aylo/replication/packet/PacketCodec.hpp"
#include "aylo/replication/packet/PacketSchema.hpp"
#include "aylo/replication/query/ReplicatedQueries.hpp"
#include "aylo/replication/serialization/EntityMapper.hpp"
#include "aylo/replication/serialization/FieldSerializer.hpp"
#include "aylo/replication/snapshot/Snapshot.hpp"
#include "aylo/replication/state/StateMessage.hpp"
#include "aylo/replication/timesync/TimeSyncMessage.hpp"

namespace aylo::replication::server {
namespace {
/// @brief The shortest delay between two warnings about snapshots that do not fit.
constexpr std::chrono::seconds kWarningInterval{5};

/// @brief Gives the NetworkId of the entities the server tracks.
class TrackingMapper final : public serialization::EntityMapper {
  public:
    /// @param ids The NetworkId of each tracked entity; it must outlive the mapper.
    explicit TrackingMapper(const std::unordered_map<ecs::Entity, std::uint32_t>& ids) noexcept : _ids{&ids} {}
    ~TrackingMapper() override = default;
    TrackingMapper(const TrackingMapper& other) = delete;
    TrackingMapper& operator=(const TrackingMapper& other) = delete;
    TrackingMapper(TrackingMapper&& other) = delete;
    TrackingMapper& operator=(TrackingMapper&& other) = delete;

    [[nodiscard]] std::uint32_t toNetwork(const ecs::Entity entity) const noexcept override {
        const auto found = _ids->find(entity);
        return found == _ids->end() ? 0 : found->second;
    }

    /// @return The null entity: the server never reads entities from the network.
    [[nodiscard]] ecs::Entity toLocal(const std::uint32_t /*networkId*/) const noexcept override { return {}; }

  private:
    const std::unordered_map<ecs::Entity, std::uint32_t>* _ids;  ///< The NetworkId of each tracked entity.
};

/// @brief Writes the value of a component, if the entity's bytes are a whole value.
[[nodiscard]] std::optional<network::Bytes> serializeValue(const ecs::TypeInfo& type,
                                                           const std::span<const std::byte> value,
                                                           const serialization::EntityMapper& mapper) {
    if (value.size() < type.size) {
        return std::nullopt;
    }
    const std::size_t wireSize = serialization::computeWireSize(type, value);
    if (wireSize > std::numeric_limits<std::uint16_t>::max()) {
        return std::nullopt;
    }
    network::Bytes bytes(wireSize);
    network::bytes::ByteWriter writer{bytes};
    serialization::writeFields(writer, type, value, mapper);
    if (!writer.isValid()) {
        return std::nullopt;
    }
    bytes.resize(writer.bytesWritten());
    return bytes;
}

/// @brief Fills the parts (snapshot::kPart) of a tick's snapshot, each as full as it can be.
class PartFiller {
  public:
    explicit PartFiller(const std::uint32_t tick) noexcept : _tick{tick} {}

    /// @param size The bytes of the next record: it fits in a part of its own.
    /// @return The part to put it in; null when it would need more than snapshot::kMaxParts.
    [[nodiscard]] snapshot::Snapshot* place(const std::size_t size) {
        if (_parts.empty() || _size + size > network::protocol::kMaxMessageSize) {
            if (_parts.size() == snapshot::kMaxParts) {
                return nullptr;
            }
            _parts.push_back({.tick = _tick});
            _size = snapshot::kEmptyPartSize;
        }
        _size += size;
        return &_parts.back();
    }

    /// @return The parts, numbered. With kComplete too if together they list the world.
    [[nodiscard]] std::vector<snapshot::Snapshot> finish(const bool complete) {
        const auto count = static_cast<std::uint8_t>(_parts.size());
        std::uint8_t index = 0;
        for (snapshot::Snapshot& part : _parts) {
            part.flags = complete ? static_cast<std::uint8_t>(snapshot::kPart | snapshot::kComplete) : snapshot::kPart;
            part.part = index++;
            part.partCount = count;
        }
        return std::move(_parts);
    }

  private:
    std::uint32_t _tick;                     ///< The tick of the parts.
    std::size_t _size{0};                    ///< The bytes of the last part.
    std::vector<snapshot::Snapshot> _parts;  ///< The parts so far.
};

/// @brief Moves @p records in the parts, in order.
/// @return Whether they all found a place.
template <typename Record, typename Size>
[[nodiscard]] bool placeRecords(PartFiller& parts, std::vector<Record>& records,
                                std::vector<Record> snapshot::Snapshot::* list, Size size) {
    for (Record& record : records) {
        snapshot::Snapshot* part = parts.place(size(record));
        if (part == nullptr) {
            return false;
        }
        (part->*list).push_back(std::move(record));
    }
    return true;
}

/// @return Whether a record cannot be sent at all: too many components, or too big for a part of its own.
template <typename Record>
[[nodiscard]] bool isTooBig(const Record& record) {
    return record.components.size() > snapshot::kMaxRecordComponents ||
           snapshot::kEmptyPartSize + snapshot::computeWireSize(record) > network::protocol::kMaxMessageSize;
}

/// @brief Splits the snapshot of a tick in parts (snapshot::kPart) when it does not fit in one message.
/// @param whole The snapshot, its records in increasing NetworkId, each with its components sorted.
/// @return The snapshot, or its parts in order: spawns, updates, removals, despawns. A record that cannot fit in a
/// part of its own, or that comes after snapshot::kMaxParts full parts, is left out, and then none is flagged complete.
[[nodiscard]] std::vector<snapshot::Snapshot> splitIntoParts(snapshot::Snapshot whole) {
    if (std::erase_if(whole.spawns, isTooBig<snapshot::SpawnRecord>) > 0) {
        whole.flags = 0;
    }
    std::erase_if(whole.updates, isTooBig<snapshot::UpdateRecord>);
    if (snapshot::computeWireSize(whole) <= network::protocol::kMaxMessageSize) {
        return {std::move(whole)};
    }
    PartFiller parts{whole.tick};
    const auto sizeOf = [](const auto& record) { return snapshot::computeWireSize(record); };
    const bool placed = placeRecords(parts, whole.spawns, &snapshot::Snapshot::spawns, sizeOf) &&
                        placeRecords(parts, whole.updates, &snapshot::Snapshot::updates, sizeOf) &&
                        placeRecords(parts, whole.removals, &snapshot::Snapshot::removals,
                                     [](const auto&) { return snapshot::kRemovalSize; }) &&
                        placeRecords(parts, whole.despawns, &snapshot::Snapshot::despawns,
                                     [](const auto&) { return snapshot::kDespawnSize; });
    return parts.finish(placed && whole.flags == snapshot::kComplete);
}

/// @return The messages of @p parts, in order; nothing when one cannot be written.
[[nodiscard]] std::optional<std::vector<network::Bytes>> encodeAll(const std::vector<snapshot::Snapshot>& parts) {
    std::vector<network::Bytes> encoded;
    encoded.reserve(parts.size());
    for (const snapshot::Snapshot& part : parts) {
        std::optional<network::Bytes> bytes = snapshot::encode(part);
        if (!bytes) {
            return std::nullopt;
        }
        encoded.push_back(std::move(*bytes));
    }
    return encoded;
}

/// @return The short ids of the components that differ between @p now and @p old, both sorted by short id: a value
/// changed, or a component in one list only.
[[nodiscard]] std::vector<std::uint16_t> changedShortIds(const std::vector<snapshot::ComponentValue>& now,
                                                         const std::vector<snapshot::ComponentValue>& old) {
    std::vector<std::uint16_t> changed;
    auto left = now.begin();
    auto right = old.begin();
    while (left != now.end() || right != old.end()) {
        if (right == old.end() || (left != now.end() && left->shortId < right->shortId)) {
            changed.push_back((left++)->shortId);
        } else if (left == now.end() || right->shortId < left->shortId) {
            changed.push_back((right++)->shortId);
        } else {
            if (left->bytes != right->bytes) {
                changed.push_back(left->shortId);
            }
            ++left;
            ++right;
        }
    }
    return changed;
}
}  // namespace

ServerState::ServerState(const network::NetworkSettings& network, const ReplicationSettings& settings,
                         const ecs::World& world)
    : _network{network},
      _settings{settings},
      _world{&world},
      _replicated{query::listReplicatedComponents(world)},
      _time{[] { return network::Clock::now(); }} {}

ServerState::~ServerState() = default;

std::uint32_t ServerState::serverTick() const noexcept { return _serverTick; }

std::size_t ServerState::clientCount() const noexcept { return _clients.size(); }

std::size_t ServerState::entityCount() const noexcept { return _entities.size(); }

bool ServerState::isStarted() const noexcept { return _server != nullptr; }

network::server::NetServer& ServerState::netServer() noexcept { return *_server; }

void ServerState::setAdmin(network::admin::AdminSettings settings) {
    if (_server == nullptr && !settings.token.empty()) {
        _adminSettings = std::move(settings);
    }
}

std::uint16_t ServerState::adminPort() const { return _admin ? _admin->localPort() : 0; }

network::admin::AdminServer* ServerState::adminServer() noexcept { return _admin.get(); }

void ServerState::setSchedules(ecs::Schedules* schedules) noexcept { _schedules = schedules; }

void ServerState::bindCommands(ecs::Commands* commands) noexcept {
    if (_worldAdmin) {
        _worldAdmin->bind(commands);
    }
}

const manifest::Manifest& ServerState::manifest() const noexcept { return _manifest; }

std::size_t ServerState::droppedInputCount() const noexcept { return _droppedInputs; }

std::size_t ServerState::ignoredMessageCount() const noexcept { return _ignoredMessages; }

std::size_t ServerState::incompleteSnapshotCount() const noexcept { return _incompleteSnapshots; }

std::size_t ServerState::deltaSnapshotCount() const noexcept { return _deltaSnapshots; }

std::uint64_t ServerState::deltaKey(const std::uint32_t networkId, const std::uint16_t shortId) noexcept {
    constexpr unsigned kShortIdBits = 16;
    return (static_cast<std::uint64_t>(networkId) << kShortIdBits) | shortId;
}

void ServerState::rememberFrame(const std::uint32_t tick, std::map<std::uint32_t, snapshot::SpawnRecord> records) {
    if (!_frames.empty() && _frames.back().tick >= tick) {
        _frames.clear();  // the ticks went back: what was remembered describes another run
        _latest.clear();
    }
    SnapshotFrame frame{.tick = tick};
    frame.listed.reserve(records.size());
    for (const auto& [networkId, record] : records) {
        frame.listed.push_back(networkId);
        const auto before = _latest.find(networkId);
        if (before == _latest.end()) {
            continue;  // spawned since: a delta sends it whole
        }
        for (const std::uint16_t shortId : changedShortIds(record.components, before->second.components)) {
            frame.changed.insert(deltaKey(networkId, shortId));
        }
    }
    for (const auto& [networkId, record] : _latest) {
        if (!records.contains(networkId)) {
            frame.gone.push_back(networkId);
        }
    }
    _latest = std::move(records);
    _frames.push_back(std::move(frame));

    // A world sent over several ticks is the base of the next delta: it is kept longer, but not for ever.
    std::uint32_t needed = tick;
    for (const ClientRecord& client : _clients | std::views::values) {
        if (client.transfer.tick != 0) {
            needed = std::min(needed, client.transfer.tick);
        }
    }
    while (_frames.size() > kSnapshotHistory && (_frames.size() > kTransferHistory || _frames.front().tick < needed)) {
        _frames.pop_front();
    }
}

std::optional<std::vector<network::Bytes>> ServerState::buildDelta(const std::uint32_t base) const {
    const auto start = std::ranges::find(_frames, base, &SnapshotFrame::tick);
    if (base == 0 || start == _frames.end() || std::next(start) == _frames.end()) {
        return std::nullopt;
    }
    // What changed in any snapshot since the base: a client may hold a newer one than the base it confirmed, so a
    // value that changed and came back must be sent too.
    std::unordered_set<std::uint64_t> changed;
    std::set<std::uint32_t> gone;
    for (auto frame = std::next(start); frame != _frames.end(); ++frame) {
        changed.insert(frame->changed.begin(), frame->changed.end());
        gone.insert(frame->gone.begin(), frame->gone.end());
    }
    snapshot::Snapshot delta{.tick = _frames.back().tick};
    for (const auto& [networkId, record] : _latest) {
        if (!std::ranges::binary_search(start->listed, networkId)) {
            delta.spawns.push_back(record);
            continue;
        }
        snapshot::UpdateRecord update{.networkId = networkId};
        for (const snapshot::ComponentValue& value : record.components) {
            if (changed.contains(deltaKey(networkId, value.shortId))) {
                update.components.push_back(value);
            }
        }
        if (!update.components.empty()) {
            delta.updates.push_back(std::move(update));
        }
    }
    constexpr unsigned kShortIdBits = 16;
    for (const std::uint64_t key : changed) {
        const auto networkId = static_cast<std::uint32_t>(key >> kShortIdBits);
        const auto shortId = static_cast<std::uint16_t>(key & std::numeric_limits<std::uint16_t>::max());
        const auto record = _latest.find(networkId);
        if (record != _latest.end() &&
            std::ranges::find(record->second.components, shortId, &snapshot::ComponentValue::shortId) ==
                record->second.components.end()) {
            delta.removals.push_back({.networkId = networkId, .shortId = shortId});
        }
    }
    std::ranges::sort(delta.removals, [](const snapshot::RemovalRecord& left, const snapshot::RemovalRecord& right) {
        return std::pair{left.networkId, left.shortId} < std::pair{right.networkId, right.shortId};
    });
    for (const std::uint32_t networkId : gone) {
        if (!_latest.contains(networkId)) {
            delta.despawns.push_back(networkId);
        }
    }
    const std::vector<snapshot::Snapshot> parts = splitIntoParts(std::move(delta));
    if (parts.size() > kMaxPartsPerTick) {
        return std::nullopt;
    }
    return encodeAll(parts);
}

bool ServerState::continueTransfer(const network::ClientId client, ClientRecord& record,
                                   std::vector<network::server::SendMessage>& commands) const {
    Transfer& transfer = record.transfer;
    if (record.lastAppliedSnapshot > transfer.tick) {
        transfer = Transfer{};  // it holds a newer snapshot: this one is no longer the base of its deltas
    }
    if (!transfer.parts) {
        return false;
    }
    if (record.lastAppliedSnapshot == transfer.tick) {
        transfer.parts.reset();  // it has them all; the tick stays, for the server to remember it
        return false;
    }
    if (!std::ranges::contains(_frames, transfer.tick, &SnapshotFrame::tick)) {
        transfer = Transfer{};  // too old to send a delta from: start again from the world of now
        return false;
    }
    // Round and round until the client confirms: a part that was lost comes back with the next round.
    for (std::size_t sent = 0; sent < kMaxPartsPerTick; ++sent) {
        network::Bytes payload = transfer.parts->at(transfer.next);
        // The input the world of that tick had applied, not a later one: a client that predicts replays from it.
        snapshot::setLastProcessedInput(payload, transfer.lastProcessedInput);
        commands.push_back({.client = client, .channel = network::Channel::kUnreliable, .payload = std::move(payload)});
        transfer.next = (transfer.next + 1) % transfer.parts->size();
    }
    return true;
}

void ServerState::appendSnapshot(const network::ClientId client, const EncodedParts& world,
                                 std::vector<network::server::SendMessage>& commands) {
    ClientRecord& record = _clients.at(client);
    if (continueTransfer(client, record, commands)) {
        return;
    }
    const std::uint32_t processed = record.inputs.lastProcessed();
    const std::optional<std::vector<network::Bytes>> delta = buildDelta(record.lastAppliedSnapshot);
    if (!delta && world->size() > kMaxPartsPerTick) {
        record.transfer = Transfer{.tick = _serverTick, .lastProcessedInput = processed, .parts = world};
        static_cast<void>(continueTransfer(client, record, commands));
        return;
    }
    _deltaSnapshots += delta ? 1 : 0;
    for (network::Bytes payload : delta ? *delta : *world) {
        snapshot::setLastProcessedInput(payload, processed);
        commands.push_back({.client = client, .channel = network::Channel::kUnreliable, .payload = std::move(payload)});
    }
}

bool ServerState::hasClient(const network::ClientId client) const noexcept { return _clients.contains(client); }

std::uint32_t ServerState::lastAppliedSnapshot(const network::ClientId client) const noexcept {
    const auto found = _clients.find(client);
    return found == _clients.end() ? 0 : found->second.lastAppliedSnapshot;
}

std::uint32_t ServerState::lastProcessedInput(const network::ClientId client) const noexcept {
    const auto found = _clients.find(client);
    return found == _clients.end() ? 0 : found->second.inputs.lastProcessed();
}

std::optional<std::uint32_t> ServerState::findNetworkId(const ecs::Entity entity) const noexcept {
    const auto found = _ids.find(entity);
    if (found == _ids.end()) {
        return std::nullopt;
    }
    return found->second;
}

std::optional<ecs::Entity> ServerState::findEntity(const std::uint32_t networkId) const noexcept {
    const auto found = _entities.find(networkId);
    if (found == _entities.end()) {
        return std::nullopt;
    }
    return found->second;
}

void ServerState::setTimeSource(TimeSource source) { _time = std::move(source); }

void ServerState::prepare(input::InputLayout& inputs) {
    if (_settings.tickRate == 0 || _settings.snapshotRate == 0 || _settings.tickRate % _settings.snapshotRate != 0) {
        throw exceptions::ReplicationException{
            std::format("The snapshot rate ({} Hz) must be above 0 and divide the tick rate ({} Hz)",
                        _settings.snapshotRate, _settings.tickRate)};
    }
    const auto& registry = _world->getComponents().getRegistry();
    for (const ecs::ComponentId id : query::listReplicatedComponents(*_world)) {
        if (std::ranges::find(_replicated, id) == _replicated.end()) {
            const ecs::ComponentInfo* info = registry.findById(id);
            throw exceptions::ReplicationException{std::format(
                "The replicated component '{}' was registered after the server plugin: add the plugin that registers "
                "it before the server",
                info == nullptr ? "?" : info->type.name)};
        }
    }
    inputs.freeze();
    _manifest = manifest::Manifest::build(*_world, inputs);
    _snapshotInterval = _settings.tickRate / _settings.snapshotRate;
}

void ServerState::start(input::InputLayout& inputs) {
    prepare(inputs);
    _server = std::make_unique<network::server::NetServer>(_network);
    _server->setWelcomeMessages(_manifest.encode(_settings));
    if (_adminSettings) {
        _admin = std::make_unique<network::admin::AdminServer>(_adminSettings->port, _adminSettings->token, _time());
        _worldAdmin = std::make_unique<admin::WorldAdmin>(*_world, _schedules);
        _admin->setExtensionHandler([world = _worldAdmin.get()](const network::admin::ExtensionRequest& request) {
            return world->handle(request);
        });
    }
}

std::vector<ServerNotification> ServerState::receive(const input::InputLayout& inputs,
                                                     const packet::PacketRegistry* packets) {
    _packetRegistry = packets;
    std::vector<ServerNotification> notifications;
    _server->poll(_time());
    if (_admin) {
        _admin->poll(_time(), *_server,
                     network::admin::GameStatus{
                         .tick = _serverTick,
                         .entityCount = static_cast<std::uint32_t>(_entities.size()),
                     });
    }
    for (const network::server::ServerEvent& serverEvent : _server->takeEvents()) {
        if (std::optional<ServerNotification> notification = handle(serverEvent, inputs)) {
            notifications.push_back(*notification);
        }
    }
    _packetRegistry = nullptr;
    return notifications;
}

std::optional<ServerNotification> ServerState::handle(const network::server::ServerEvent& serverEvent,
                                                      const input::InputLayout& inputs) {
    if (const auto* joined = std::get_if<network::server::ClientJoined>(&serverEvent)) {
        _clients.insert_or_assign(joined->client, ClientRecord{});
        return event::ClientConnected{.client = joined->client};
    }
    if (const auto* left = std::get_if<network::server::ClientLeft>(&serverEvent)) {
        if (_clients.erase(left->client) == 0) {
            return std::nullopt;
        }
        return event::ClientDisconnected{.client = left->client, .reason = static_cast<std::uint8_t>(left->reason)};
    }
    const auto& message = std::get<network::server::ClientMessage>(serverEvent);
    const auto client = _clients.find(message.client);
    if (client != _clients.end() && !message.payload.empty() &&
        message.payload.front() == static_cast<std::byte>(MessageType::kCustomPacket)) {
        // Malformed packets are refused here, before they take a place in the queue (a client's own quota).
        const bool malformed = _packetRegistry != nullptr &&
                               !packet::isAcceptedPacket(*_packetRegistry, packet::PacketDirection::kToServer,
                                                         message.channel, message.payload);
        if (malformed) {
            ++_droppedPackets;
            noteError(message.client);
        } else if (client->second.pendingPackets >= kMaxPendingPackets) {
            ++_droppedPackets;  // too many at once: dropped, but not an error
        } else {
            ++client->second.pendingPackets;
            _packets.push_back(
                RawPacket{.client = message.client, .channel = message.channel, .payload = message.payload});
        }
        return std::nullopt;
    }
    if (client != _clients.end() && !message.payload.empty() &&
        message.payload.front() == static_cast<std::byte>(MessageType::kTimePing)) {
        // Answered at once, with the clock of the moment: the client measures the round trip with it.
        if (const auto ping = timesync::decodePing(message.payload)) {
            static_cast<void>(_server->execute(network::server::SendMessage{
                .client = message.client,
                .channel = network::Channel::kUnreliable,
                .payload = timesync::encodePong({.clientTime = ping->clientTime, .serverTime = serverTime()}),
            }));
            _server->flush(_time());
        } else {
            ++_droppedInputs;
            noteError(message.client);
        }
        return std::nullopt;
    }
    if (client == _clients.end() || message.payload.empty() ||
        message.payload.front() != static_cast<std::byte>(MessageType::kInput)) {
        ++_ignoredMessages;
        if (client != _clients.end()) {
            noteError(message.client);  // a connected client sent what it must not
        }
        return std::nullopt;
    }
    const std::optional<input::InputMessage> decoded = input::decodeInput(message.payload, inputs);
    if (!decoded) {
        ++_droppedInputs;
        noteError(message.client);
        return std::nullopt;
    }
    for (const input::InputSample& sample : decoded->inputs) {
        client->second.inputs.push(sample);
    }
    client->second.lastAppliedSnapshot = std::max(client->second.lastAppliedSnapshot, decoded->lastAppliedSnapshot);
    return std::nullopt;
}

double ServerState::serverTime() {
    const network::TimePoint now = _time();
    if (!_epoch) {
        _epoch = now;
    }
    return std::chrono::duration<double>{now - *_epoch}.count();
}

std::optional<double> ServerState::rtt(const network::ClientId client) const {
    if (_server == nullptr || !_clients.contains(client)) {
        return std::nullopt;
    }
    for (const network::server::ClientInfo& info : _server->clients()) {
        if (info.client == client) {
            return static_cast<double>(info.rttMs) / 1000.0;
        }
    }
    return std::nullopt;
}

std::vector<ServerState::RawPacket> ServerState::takePackets() {
    for (auto& record : _clients | std::views::values) {
        record.pendingPackets = 0;
    }
    return std::exchange(_packets, {});
}

bool ServerState::sendPacket(const network::ClientId client, const network::Channel channel, network::Bytes payload) {
    if (_server == nullptr || (client != 0 && !_clients.contains(client)) || _clients.empty()) {
        return false;
    }
    const bool queued = _server->execute(network::server::SendMessage{
        .client = client == 0 ? network::server::kAllClients : client,
        .channel = channel,
        .payload = std::move(payload),
    });
    if (queued) {
        _server->flush(_time());
    }
    return queued;
}

void ServerState::sendStates(const ecs::States& states) {
    if (_server == nullptr || _clients.empty()) {
        return;
    }
    const std::vector<std::string_view> machines = states.getReplicated();
    bool queued = false;
    for (auto& [client, record] : _clients) {
        for (const std::string_view machine : machines) {
            const std::optional<std::string_view> value = states.get(machine);
            const auto sent = record.states.find(machine);
            if (!value || (sent != record.states.end() && sent->second == *value)) {
                continue;
            }
            std::optional<network::Bytes> message = state::encodeState(machine, *value);
            if (message && _server->execute(network::server::SendMessage{
                               .client = client,
                               .channel = network::Channel::kReliable,
                               .payload = std::move(*message),
                           })) {
                record.states.insert_or_assign(std::string{machine}, std::string{*value});
                queued = true;
            }
        }
    }
    if (queued) {
        _server->flush(_time());
    }
}

void ServerState::noteDroppedPacket(const network::ClientId client) {
    ++_droppedPackets;
    if (client != 0) {
        noteError(client);
    }
}

void ServerState::noteError(const network::ClientId client) {
    if (_server) {
        static_cast<void>(_server->reportError(client, _time()));
    }
}

std::size_t ServerState::droppedPacketCount() const noexcept { return _droppedPackets; }

void ServerState::applyInput(const network::ClientId client, component::PlayerInput& input) {
    const auto found = _clients.find(client);
    input.previousButtons = input.buttons;
    if (found == _clients.end()) {
        input.buttons = 0;
        input.axes = {};
        input.sequence = 0;
        input.clientTime = 0.0;
        return;
    }
    const input::InputSample& sample = found->second.inputs.next();
    input.buttons = sample.buttons;
    input.axes = sample.axes;
    input.sequence = sample.sequence;
    input.clientTime = sample.clientTime;
}

std::optional<std::uint32_t> ServerState::track(const ecs::Entity entity) {
    if (_ids.contains(entity)) {
        return std::nullopt;
    }
    const std::uint32_t networkId = _nextNetworkId++;
    _ids.emplace(entity, networkId);
    _entities.emplace(networkId, entity);
    return networkId;
}

bool ServerState::isSnapshotDue(const std::uint32_t tick) const noexcept {
    return tick - _serverTick >= _snapshotInterval;
}

void ServerState::forgetDeadEntities() {
    for (auto entry = _entities.begin(); entry != _entities.end();) {
        if (_world->isAlive(entry->second)) {
            ++entry;
            continue;
        }
        _ids.erase(entry->second);
        entry = _entities.erase(entry);
    }
}

void ServerState::reportIncomplete(const std::size_t sent, const std::size_t total) {
    ++_incompleteSnapshots;
    const network::TimePoint now = _time();
    if (_lastWarning && now - *_lastWarning < kWarningInterval) {
        return;
    }
    _lastWarning = now;
    std::clog << std::format(
        "[replication] a snapshot lists {} of {} entities: the others do not fit in {} parts of {} bytes\n", sent,
        total, snapshot::kMaxParts, network::protocol::kMaxMessageSize);
}

std::vector<network::server::SendMessage> ServerState::buildSnapshots(const std::uint32_t tick,
                                                                      const ecs::DynamicQueries& replicated) {
    _serverTick = tick;
    forgetDeadEntities();
    if (_clients.empty()) {
        return {};
    }

    const TrackingMapper mapper{_ids};
    const auto& registry = _world->getComponents().getRegistry();
    std::map<std::uint32_t, snapshot::SpawnRecord> records;
    for (std::size_t query = 0; query < std::min(replicated.getCount(), _replicated.size()); ++query) {
        const ecs::ComponentInfo* info = registry.findById(_replicated.at(query));
        const std::optional<std::uint16_t> shortId = _manifest.toShort(_replicated.at(query));
        if (info == nullptr || !shortId) {
            continue;
        }
        const bool variable = serialization::isVariableSize(info->type);
        for (const ecs::QueryMatch& match : replicated.iter(query)) {
            const std::optional<std::uint32_t> networkId = findNetworkId(match.getEntity());
            std::optional<network::Bytes> bytes = serializeValue(info->type, match.get(0), mapper);
            if (!networkId || !bytes) {
                continue;
            }
            snapshot::SpawnRecord& record = records.try_emplace(*networkId).first->second;
            record.networkId = *networkId;
            record.components.push_back({.shortId = *shortId, .bytes = std::move(*bytes), .lengthPrefixed = variable});
        }
    }

    for (auto& [networkId, record] : records) {
        std::ranges::sort(record.components, std::ranges::less{}, &snapshot::ComponentValue::shortId);
    }
    snapshot::Snapshot complete{.tick = tick, .flags = snapshot::kComplete};
    complete.spawns.reserve(records.size());
    for (const auto& [networkId, record] : records) {
        complete.spawns.push_back(record);
    }
    const std::size_t total = records.size();
    rememberFrame(tick, std::move(records));
    const std::vector<snapshot::Snapshot> parts = splitIntoParts(std::move(complete));
    std::size_t listed = 0;
    for (const snapshot::Snapshot& part : parts) {
        listed += part.spawns.size();
    }
    if (listed != total) {
        reportIncomplete(listed, total);
    }
    std::optional<std::vector<network::Bytes>> encoded = encodeAll(parts);
    if (!encoded) {
        return {};
    }
    const auto world = std::make_shared<const std::vector<network::Bytes>>(std::move(*encoded));

    std::vector<network::ClientId> clients;
    clients.reserve(_clients.size());
    for (const auto& [client, record] : _clients) {
        clients.push_back(client);
    }
    std::ranges::sort(clients);
    std::vector<network::server::SendMessage> commands;
    for (const network::ClientId client : clients) {
        appendSnapshot(client, world, commands);
    }
    return commands;
}

void ServerState::sendSnapshots(const std::uint32_t tick, const ecs::DynamicQueries& replicated) {
    for (network::server::SendMessage& command : buildSnapshots(tick, replicated)) {
        _server->execute(std::move(command));
    }
    _server->flush(_time());
}
}  // namespace aylo::replication::server
