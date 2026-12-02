/*
** EPITECH PROJECT, 2026
** aylo
** File description:
** ClientCalls
*/

#pragma once

#include <cstdint>
#include <string>
#include <string_view>

#include "aylo/ecs/app/App.hpp"
#include "aylo/ecs/call/CallTraits.hpp"
#include "aylo/replication/Export.hpp"
#include "aylo/replication/client/ClientState.hpp"

namespace aylo::replication::client {
inline constexpr std::string_view kLocalClientCall = "aylo.replication.localClient";  ///< ClientState::clientId().
inline constexpr std::string_view kConnectCall = "aylo.replication.connect";          ///< ClientState::reconnect().
inline constexpr std::string_view kDisconnectCall = "aylo.replication.disconnect";    ///< ClientState::disconnect().

/// @brief The result of `aylo.replication.localClient`: who this client is to the server.
struct LocalClient {
    bool connected{false};    ///< Whether the server gave this client its id: false while connecting and after.
    std::uint32_t client{0};  ///< The id, as the server's `net.Owner` and `net.ClientConnected` carry it; 0 if none.
    std::string status;       ///< "idle", "connecting", "connected" or "disconnected".
    std::string reason;  ///< Why the last connection ended or failed ("timeout", "serverFull"...); "" while none did.
};
AYLO_ECS_CALL_DATA(LocalClient, "aylo.replication.LocalClient", connected, client, status, reason);

/// @brief The arguments of `aylo.replication.connect`: the server to connect to.
struct ConnectArguments {
    std::string host;       ///< A name or an address; "": the setting `network.host`, or the last connect's.
    std::uint32_t port{0};  ///< 1 to 65535; 0: the setting `network.port`, or the last connect's.
};
AYLO_ECS_CALL_DATA(ConnectArguments, "aylo.replication.ConnectArguments", host, port);

/// @return What `status` says of a connection status: "idle", "connecting", "connected" or "disconnected".
[[nodiscard]] AYLO_REPLICATION_API std::string_view statusName(ConnectionStatus status) noexcept;

/// @return What `reason` says of the state @p state is in: why its last connection ended or failed, "" while none
/// did. "manifestMismatch" when the server's world is not this client's.
[[nodiscard]] AYLO_REPLICATION_API std::string reasonOf(const ClientState& state);

/// @brief Registers the client's engine calls on @p app, for scripts, on the `net.ClientState` resource:
/// `aylo.replication.localClient`, which gives this client's id (so that a script tells its own entities, their
/// `net.Owner`, from the others') and where its connection stands; `aylo.replication.connect`, which starts a new
/// connection; `aylo.replication.disconnect`, which leaves the server. Called by the ReplicationPlugin on the client
/// side, before the scripts load: the resource only has to exist when a script calls them, once the ClientPlugin is
/// built.
AYLO_REPLICATION_API void addClientCalls(ecs::App& app);
}  // namespace aylo::replication::client
