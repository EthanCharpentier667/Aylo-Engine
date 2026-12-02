/*
** EPITECH PROJECT, 2026
** aylo
** File description:
** ClientPlugin
*/

#pragma once

#include <string_view>

#include "aylo/ecs/app/Plugin.hpp"
#include "aylo/network/NetworkSettings.hpp"
#include "aylo/network/io/Address.hpp"
#include "aylo/replication/Export.hpp"

namespace aylo::ecs {
class App;
}  // namespace aylo::ecs

namespace aylo::replication::client {
/// @brief The client's replication: connects, checks the manifest, applies snapshots and sends the player's inputs.
///
/// @details An ordinary plugin: build() only registers (the ReplicationPlugin, the ClientState resource and the
/// systems, all on the client side), and the work is done by systems on the phases of the frame:
///
/// | Phase       | System          | What it does                                                              |
/// |-------------|-----------------|---------------------------------------------------------------------------|
/// | Startup     | `net.connect`   | opens the socket and starts connecting                                    |
/// | PreUpdate   | `net.receive`   | polls the transport; checks the manifest; applies the snapshots           |
/// | PreUpdate   | `net.interpolate` | blends the interpolated components between the snapshots                |
/// | FixedUpdate | `net.applyInputs` | numbers the input of the tick; predicts the local player with it        |
/// | PostUpdate  | `net.sendInput` | corrects the predicted player if a snapshot came in a frame with no tick; |
/// |             |                 | sends the last input numbered with the two before                         |
///
/// The entities of a snapshot are created by commands, so they exist from the phase after PreUpdate. The game reads
/// the player's input and calls ClientState::setInput() in a system that runs
/// `.before(ClientPlugin::kSendInputSystem)`: the next fixed tick numbers it, so the client sends one input a tick,
/// as the server applies one a tick. Add the plugin after the ones that register replicated components.
/// @code
/// app.addPlugin(GamePlugin{});
/// app.addPlugin(aylo::replication::client::ClientPlugin{server, aylo::network::NetworkSettings{}});
/// app.addSystem(aylo::ecs::Phase::kPostUpdate, "game.input", &sendInput)
///     .before(std::string{aylo::replication::client::ClientPlugin::kSendInputSystem});
/// @endcode
class AYLO_REPLICATION_API ClientPlugin : public ecs::Plugin {
  public:
    static constexpr std::string_view kName = "aylo.replication.client";  ///< The plugin's name.
    static constexpr std::string_view kConnectSystem = "net.connect";     ///< Startup: connects, unless told not to.
    static constexpr std::string_view kReceiveSystem = "net.receive";     ///< PreUpdate: receives.
    /// PreUpdate, after kReceiveSystem: writes the blended values of the interpolated components.
    static constexpr std::string_view kInterpolateSystem = "net.interpolate";
    /// FixedUpdate: numbers the input of the tick, gives it to the local player and runs the predicted systems on it.
    /// The name of the server's system that applies the inputs, so that a script loaded on both sides orders its
    /// predicted system `after = { "net.applyInputs" }` everywhere.
    static constexpr std::string_view kPredictSystem = "net.applyInputs";
    static constexpr std::string_view kSendInputSystem =
        "net.sendInput";  ///< PostUpdate: the game's input runs before.

    /// @param server The address of the server.
    /// @param settings The transport settings.
    ClientPlugin(const network::io::Address& server, const network::NetworkSettings& settings);
    ~ClientPlugin() override;
    ClientPlugin(const ClientPlugin& other) = default;
    ClientPlugin& operator=(const ClientPlugin& other) = default;
    ClientPlugin(ClientPlugin&& other) noexcept = default;
    ClientPlugin& operator=(ClientPlugin&& other) noexcept = default;

    /// @brief Whether the client connects at start (the default) or waits for `aylo.replication.connect`.
    void setAutoConnect(bool autoConnect) noexcept;

    /// @return "aylo.replication.client".
    [[nodiscard]] std::string_view getName() const noexcept override;

    /// @brief Adds the ReplicationPlugin, inserts the ClientState and adds the systems.
    void build(ecs::App& app) override;

  private:
    network::io::Address _server;        ///< The address of the server.
    network::NetworkSettings _settings;  ///< The transport settings.
    bool _autoConnect{true};             ///< Whether to connect at start.
};
}  // namespace aylo::replication::client
