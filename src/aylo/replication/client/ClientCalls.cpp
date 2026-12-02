/*
** EPITECH PROJECT, 2026
** aylo
** File description:
** ClientCalls
*/

#include "aylo/replication/client/ClientCalls.hpp"

#include <cstdint>
#include <format>
#include <limits>
#include <optional>
#include <string>
#include <string_view>

#include "aylo/ecs/app/App.hpp"
#include "aylo/ecs/command/Commands.hpp"
#include "aylo/ecs/system/ResourceParam.hpp"
#include "aylo/network/Types.hpp"
#include "aylo/network/io/Address.hpp"
#include "aylo/replication/client/ClientState.hpp"
#include "aylo/replication/exceptions/ReplicationExceptions.hpp"

namespace aylo::replication::client {
namespace {
/// @return The name a reason of the transport has in `reason`.
[[nodiscard]] std::string_view nameOf(const network::DisconnectReason reason) noexcept {
    switch (reason) {
        case network::DisconnectReason::kGraceful:
            return "left";
        case network::DisconnectReason::kTimeout:
            return "timeout";
        case network::DisconnectReason::kKicked:
            return "kicked";
        case network::DisconnectReason::kProtocolError:
            return "protocolError";
        case network::DisconnectReason::kManifestMismatch:
            return "manifestMismatch";
        case network::DisconnectReason::kOverflow:
            return "overflow";
        case network::DisconnectReason::kServerShutdown:
            return "serverShutdown";
    }
    return "unknown";
}

/// @return The name a refusal of the server has in `reason`.
[[nodiscard]] std::string_view nameOf(const network::RejectReason reason) noexcept {
    switch (reason) {
        case network::RejectReason::kVersionMismatch:
            return "versionMismatch";
        case network::RejectReason::kServerFull:
            return "serverFull";
        case network::RejectReason::kSessionExpired:
            return "sessionExpired";
    }
    return "unknown";
}

/// @brief `aylo.replication.localClient`: this client's id, once the server gave it, and where its connection stands.
LocalClient localClient(ecs::Res<ClientState> state) {
    const std::optional<network::ClientId> id = state->clientId();
    return LocalClient{.connected = id.has_value(),
                       .client = id.value_or(std::uint32_t{0}),
                       .status = std::string{statusName(state->connectionStatus())},
                       .reason = reasonOf(*state)};
}

/// @brief `aylo.replication.connect`: a new connection, to the server the arguments name.
/// @throws exceptions::ReplicationException When the port is above 65535, or the host does not resolve.
void connect(ecs::ResMut<ClientState> state, ecs::Commands& commands, const ConnectArguments& arguments) {
    constexpr std::uint32_t kMaxPort = std::numeric_limits<std::uint16_t>::max();
    if (arguments.port > kMaxPort) {
        throw exceptions::ReplicationException{
            std::format("{}: port {} is not a port (1 to 65535)", kConnectCall, arguments.port)};
    }
    const network::io::Address& current = state->serverAddress();
    const auto port = arguments.port == 0 ? current.port() : static_cast<std::uint16_t>(arguments.port);
    if (arguments.host.empty()) {
        state->reconnect(network::io::Address{current.bytes(), port}, commands);
        return;
    }
    // A host name is looked up now: the frame waits for the answer. An address ("192.168.1.20") is read at once.
    const std::optional<network::io::Address> server = network::io::Address::resolve(arguments.host, port);
    if (!server) {
        throw exceptions::ReplicationException{
            std::format("{}: '{}' does not resolve to an address", kConnectCall, arguments.host)};
    }
    state->reconnect(*server, commands);
}

/// @brief `aylo.replication.disconnect`: leaves the server.
void disconnect(ecs::ResMut<ClientState> state) { state->disconnect(); }
}  // namespace

std::string_view statusName(const ConnectionStatus status) noexcept {
    switch (status) {
        case ConnectionStatus::kIdle:
            return "idle";
        case ConnectionStatus::kConnecting:
            return "connecting";
        case ConnectionStatus::kConnected:
            return "connected";
        case ConnectionStatus::kDisconnected:
        case ConnectionStatus::kFailed:
            return "disconnected";
    }
    return "disconnected";
}

std::string reasonOf(const ClientState& state) {
    if (state.manifestStatus() == ManifestStatus::kMismatch) {
        return "manifestMismatch";
    }
    if (const std::optional<network::DisconnectReason> ended = state.disconnectReason();
        state.connectionStatus() == ConnectionStatus::kDisconnected && ended) {
        return std::string{nameOf(*ended)};
    }
    if (state.connectionStatus() == ConnectionStatus::kFailed) {
        const std::optional<network::RejectReason> refused = state.rejectReason();
        return refused ? std::string{nameOf(*refused)} : std::string{"timeout"};
    }
    return "";
}

void addClientCalls(ecs::App& app) {
    app.addCall(std::string{kLocalClientCall}, &localClient);
    app.addCall(std::string{kConnectCall}, &connect);
    app.addCall(std::string{kDisconnectCall}, &disconnect);
}
}  // namespace aylo::replication::client
