/*
** EPITECH PROJECT, 2026
** aylo
** File description:
** ClientPlugin
*/

#include "aylo/replication/client/ClientPlugin.hpp"

#include <string>
#include <string_view>
#include <utility>

#include "aylo/ecs/app/App.hpp"
#include "aylo/ecs/command/Commands.hpp"
#include "aylo/ecs/resource/Resources.hpp"
#include "aylo/ecs/schedule/Phase.hpp"
#include "aylo/ecs/schedule/RunMode.hpp"
#include "aylo/ecs/schedule/Schedules.hpp"
#include "aylo/ecs/state/States.hpp"
#include "aylo/ecs/system/EventWriter.hpp"
#include "aylo/ecs/system/ResourceParam.hpp"
#include "aylo/ecs/system/Side.hpp"
#include "aylo/ecs/time/Time.hpp"
#include "aylo/network/NetworkSettings.hpp"
#include "aylo/network/Types.hpp"
#include "aylo/network/io/Address.hpp"
#include "aylo/replication/ReplicationPlugin.hpp"
#include "aylo/replication/client/ClientState.hpp"
#include "aylo/replication/input/InputLayout.hpp"
#include "aylo/replication/packet/PacketCalls.hpp"
#include "aylo/replication/packet/PacketCodec.hpp"
#include "aylo/replication/packet/PacketSchema.hpp"
#include "aylo/replication/state/StateMessage.hpp"

namespace aylo::replication::client {
namespace {
/// @brief Startup: opens the socket and starts connecting, unless the game connects from a script
/// (`network.autoConnect = false`).
void connect(ecs::ResMut<ClientState> state, ecs::ResMut<packet::PacketRegistry> packets) {
    packets->freeze();
    if (state->autoConnects()) {
        state->connect();
    }
}

/// @brief PreUpdate: receives, checks the manifest and records the snapshots in the commands.
void receive(ecs::ResMut<ClientState> state, ecs::ResMut<input::InputLayout> inputs, ecs::Commands& commands,
             ecs::Res<packet::PacketRegistry> packets, ecs::EventWriter<packet::PacketReceived> received,
             ecs::ResMut<ecs::States> states) {
    state->receive(*inputs, commands);
    // The server's states: applied after this phase, before the gameplay of the frame.
    for (const state::StateMessage& value : state->takeStates()) {
        if (!states->follow(value.machine, value.value)) {
            state->noteDroppedState();
        }
    }
    // Only what passes the schema reaches the scripts: the rest is dropped.
    for (const network::Bytes& message : state->takePackets()) {
        if (auto decoded = packet::decodePacket(*packets, packet::PacketDirection::kToClients, message)) {
            const packet::PacketSchema* schema = packets->find(decoded->name);
            received.send(packet::PacketReceived{
                .name = decoded->name,
                .sender = 0,
                .values = packet::formatValues(*schema, decoded->values),
            });
        } else {
            state->noteDroppedPacket();
        }
    }
}

/// @brief PreUpdate, after receive: the interpolated components, blended between the snapshots around the display.
void interpolate(ecs::ResMut<ClientState> state, ecs::Res<ecs::Time> time, ecs::Commands& commands) {
    state->interpolate(time->delta, commands);
}

/// @brief FixedUpdate: numbers the input of the tick and predicts the local player with it.
void predict(ecs::ResMut<ClientState> state, ecs::Commands& commands) { state->predict(commands); }

/// @brief PostUpdate: corrects the predicted player from a snapshot applied in a frame that ran no fixed tick (before
/// the frame is drawn), then sends the last input numbered.
void sendInput(ecs::ResMut<ClientState> state, ecs::Res<input::InputLayout> inputs) {
    state->reconcile();
    state->sendInput(*inputs);
}
}  // namespace

ClientPlugin::ClientPlugin(const network::io::Address& server, const network::NetworkSettings& settings)
    : _server{server}, _settings{settings} {}

ClientPlugin::~ClientPlugin() = default;

std::string_view ClientPlugin::getName() const noexcept { return kName; }

void ClientPlugin::setAutoConnect(const bool autoConnect) noexcept { _autoConnect = autoConnect; }

void ClientPlugin::build(ecs::App& app) {
    app.addPlugin(ReplicationPlugin{});
    ClientState state{_server, _settings, app.getWorld()};
    state.setAutoConnect(_autoConnect);
    ecs::Schedules* schedules = &app.getSchedules();
    state.setPredictor({
        .enabled = [schedules] { return schedules->hasPredicted(); },
        .step = [schedules] { schedules->runPredicted(); },
    });
    app.insertResource(std::move(state));
    if (app.getSchedules().getRunMode() != ecs::RunMode::kServer) {  // a server adds it but never runs it
        app.getWorld().getResources().getMut<ecs::States>()->followServer();
    }

    app.addSystem(ecs::Phase::kStartup, std::string{kConnectSystem}, &connect).setSide(ecs::Side::kClient);
    app.addSystem(ecs::Phase::kPreUpdate, std::string{kReceiveSystem}, &receive).setSide(ecs::Side::kClient);
    app.addSystem(ecs::Phase::kPreUpdate, std::string{kInterpolateSystem}, &interpolate)
        .setSide(ecs::Side::kClient)
        .after(std::string{kReceiveSystem});
    app.addSystem(ecs::Phase::kFixedUpdate, std::string{kPredictSystem}, &predict).setSide(ecs::Side::kClient);
    app.addSystem(ecs::Phase::kPostUpdate, std::string{kSendInputSystem}, &sendInput).setSide(ecs::Side::kClient);
}
}  // namespace aylo::replication::client
