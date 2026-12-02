/*
** EPITECH PROJECT, 2026
** aylo
** File description:
** PredictionTests
*/

#include <gtest/gtest.h>

#include <algorithm>
#include <cstdint>
#include <memory>
#include <optional>
#include <random>
#include <string>
#include <utility>
#include <vector>

#include "aylo/ecs/app/App.hpp"
#include "aylo/ecs/command/Commands.hpp"
#include "aylo/ecs/component/ComponentTraits.hpp"
#include "aylo/ecs/component/Components.hpp"
#include "aylo/ecs/entity/Entity.hpp"
#include "aylo/ecs/query/DynamicQuery.hpp"
#include "aylo/ecs/query/Query.hpp"
#include "aylo/ecs/schedule/Phase.hpp"
#include "aylo/ecs/schedule/RunMode.hpp"
#include "aylo/ecs/system/DynamicQueries.hpp"
#include "aylo/ecs/world/World.hpp"
#include "aylo/network/NetworkSettings.hpp"
#include "aylo/network/Types.hpp"
#include "aylo/network/client/ClientEvent.hpp"
#include "aylo/network/io/Address.hpp"
#include "aylo/network/server/RoomMessages.hpp"
#include "aylo/replication/ReplicationPlugin.hpp"
#include "aylo/replication/ReplicationSettings.hpp"
#include "aylo/replication/client/ClientState.hpp"
#include "aylo/replication/component/Owner.hpp"
#include "aylo/replication/component/PlayerInput.hpp"
#include "aylo/replication/input/InputKind.hpp"
#include "aylo/replication/input/InputLayout.hpp"
#include "aylo/replication/query/ReplicatedQueries.hpp"
#include "aylo/replication/server/ServerState.hpp"

namespace aylo::test::prediction {
/// @brief The ship of the test game: moved by its input, and interpolated on clients (but the predicted one).
struct Ship {
    float x{0.F};
    float y{0.F};
};

AYLO_ECS_COMPONENT(Ship, "test.Ship", x, y);
}  // namespace aylo::test::prediction

/// @file The local player predicted on a client from its inputs and corrected from the server's snapshots (NET-36),
/// over a link that loses and delays messages both ways. No socket: the snapshots and the inputs go through queues, as
/// in ConvergenceTests.cpp. Both worlds run the same predicted system.
namespace {
namespace network = aylo::network;
using aylo::ecs::App;
using aylo::ecs::Entity;
using aylo::ecs::Phase;
using aylo::ecs::Presence;
using aylo::ecs::ReplicationMode;
using aylo::ecs::RunMode;
using aylo::replication::ReplicationPlugin;
using aylo::replication::ReplicationSettings;
using aylo::replication::client::ClientState;
using aylo::replication::component::Owner;
using aylo::replication::component::PlayerInput;
using aylo::replication::input::InputKind;
using aylo::replication::input::InputLayout;
using aylo::replication::server::ServerState;
using aylo::test::prediction::Ship;

constexpr network::ClientId kClient = 1;

/// @brief The game's movement, on both sides: the move axis pushes the ship along x, a press of `jump` moves it up.
void moveShips(aylo::ecs::Query<Ship, const PlayerInput> ships) {
    for (auto [entity, ship, input] : ships) {
        ship->x += input.axes[0];                                              // `move`, the first axis slot
        if ((input.buttons & 1U) != 0 && (input.previousButtons & 1U) == 0) {  // `jump`, the first button
            ship->y += 10.F;  // on the press only: replays must give the right previous buttons
        }
    }
}

/// @brief Registers what both sides replicate and the predicted system.
void setUpGame(App& app) {
    app.addPlugin(ReplicationPlugin{});
    static_cast<void>(app.getWorld().getComponents().registerType<Ship>(
        {.presence = Presence::kBoth, .replication = ReplicationMode::kEveryChange, .interpolated = true}));
    app.addSystem(Phase::kFixedUpdate, "game.moveShips", &moveShips).predicted(true);
}

InputLayout makeLayout() {
    InputLayout layout;
    layout.add("jump", InputKind::kButton);
    layout.add("move", InputKind::kAxis);
    return layout;
}

struct InFlight {
    std::uint32_t arrival{0};
    network::Bytes payload;
};

/// @brief What a link does to the messages: the share it loses, how many ticks it holds one back at least, and how
/// many more it may.
struct Link {
    double loss{0.0};
    std::uint32_t delay{1};
    std::uint32_t jitter{0};
    bool down{false};  ///< Loses everything.
};

/// @brief A server and a client, each with its world and the same game, and the link between them.
class Game {
  public:
    explicit Game(const std::uint32_t seed) : _random{seed} {
        setUpGame(_serverApp);
        setUpGame(_clientApp);
        _serverLayout = makeLayout();
        _clientLayout = makeLayout();
        _server =
            std::make_unique<ServerState>(network::NetworkSettings{}, ReplicationSettings{}, _serverApp.getWorld());
        _server->prepare(_serverLayout);
        _client = std::make_unique<ClientState>(network::io::Address::resolve("127.0.0.1", 9).value(),
                                                network::NetworkSettings{}, _clientApp.getWorld());
        aylo::ecs::Schedules* schedules = &_clientApp.getSchedules();
        _client->setPredictor({
            .enabled = [schedules] { return schedules->hasPredicted(); },
            .step = [schedules] { schedules->runPredicted(); },
        });
        _clientLayout.freeze();
        for (network::Bytes& message : _server->manifest().encode(ReplicationSettings{})) {
            _client->handle(
                network::client::ServerMessage{.channel = network::Channel::kReliable, .payload = std::move(message)},
                _clientLayout, _commands);
        }
        _client->handle(network::client::ConnectionAccepted{.client = kClient}, _clientLayout, _commands);
        static_cast<void>(_server->handle(network::server::ClientJoined{kClient}, _serverLayout));
        _ship = _serverApp.getWorld().spawn(Owner{.client = kClient}, PlayerInput{}, Ship{});
        static_cast<void>(_server->track(_ship));
    }

    ClientState& client() { return *_client; }

    /// @return The ship on the server.
    [[nodiscard]] Ship serverShip() const { return *_serverApp.getWorld().getComponents().get<Ship>(_ship); }

    /// @return The ship on the client, if it has it.
    [[nodiscard]] std::optional<Ship> clientShip() const {
        const std::optional<Entity> player = _client->localPlayer();
        if (!player) {
            return std::nullopt;
        }
        const Ship* ship = _clientApp.getWorld().getComponents().get<Ship>(*player);
        return ship == nullptr ? std::nullopt : std::optional<Ship>{*ship};
    }

    /// @brief Moves the ship on the server only, as something the client cannot know would (a push).
    void push(const float dx) { _serverApp.getWorld().getComponents().getMut<Ship>(_ship)->x += dx; }

    /// @brief One frame of each side, in the order of a real frame. Client: applies the snapshots that arrived
    /// (PreUpdate), predicts with @p input (FixedUpdate), corrects and sends (PostUpdate). Server: receives, applies
    /// one input, runs the game and sends its snapshot.
    void tick(const Link& link, const PlayerInput& input) { tick(link, link, input); }

    /// @brief tick(), with a link for each way: @p up carries the inputs, @p down the snapshots.
    void tick(const Link& up, const Link& down, const PlayerInput& input) {
        ++_tick;
        for (network::Bytes& payload : arrived(_toClient)) {
            static_cast<void>(_client->applySnapshot(payload, _commands));
        }
        _commands.flush();
        _client->setInput(input);
        _client->predict(_commands);
        _commands.flush();
        _client->reconcile();
        if (std::optional<network::Bytes> message = _client->nextInputMessage(_clientLayout)) {
            send(_toServer, up, std::move(*message));
        }

        for (network::Bytes& payload : arrived(_toServer)) {
            static_cast<void>(_server->handle(
                network::server::ClientMessage{
                    .client = kClient, .channel = network::Channel::kUnreliable, .payload = std::move(payload)},
                _serverLayout));
        }
        _server->applyInput(kClient, *_serverApp.getWorld().getComponents().getMut<PlayerInput>(_ship));
        _serverApp.getSchedules().run(Phase::kFixedUpdate);
        for (network::server::SendMessage& message : buildSnapshots()) {
            send(_toClient, down, std::move(message.payload));
        }
    }

    /// @brief Ticks with the neutral input until what was lost is behind, then over a link that loses nothing,
    /// until the client has the snapshot that confirms its last moving input.
    void settle() {
        for (int tick = 0; tick < 30; ++tick) {
            this->tick(Link{}, PlayerInput{});
        }
        _client->reconcile();
    }

  private:
    std::vector<network::server::SendMessage> buildSnapshots() {
        _queries.clear();
        for (const aylo::ecs::QueryBuilder& builder :
             aylo::replication::query::makeReplicatedReads(_serverApp.getWorld()).queries) {
            _queries.push_back(builder.build(_serverApp.getWorld().getComponents()).value());
        }
        return _server->buildSnapshots(_tick,
                                       aylo::ecs::DynamicQueries{_queries, _serverApp.getWorld().getChangeTick()});
    }

    void send(std::vector<InFlight>& queue, const Link& link, network::Bytes payload) {
        if (link.down || std::uniform_real_distribution<double>{0.0, 1.0}(_random) < link.loss) {
            return;
        }
        const std::uint32_t delay =
            std::uniform_int_distribution<std::uint32_t>{link.delay, link.delay + link.jitter}(_random);
        queue.push_back({.arrival = _tick + delay, .payload = std::move(payload)});
    }

    std::vector<network::Bytes> arrived(std::vector<InFlight>& queue) {
        std::vector<network::Bytes> due;
        std::erase_if(queue, [&](InFlight& message) {
            if (message.arrival > _tick) {
                return false;
            }
            due.push_back(std::move(message.payload));
            return true;
        });
        std::ranges::shuffle(due, _random);
        return due;
    }

    std::mt19937 _random;
    App _serverApp{RunMode::kServer};
    App _clientApp{RunMode::kClient};
    InputLayout _serverLayout;
    InputLayout _clientLayout;
    std::unique_ptr<ServerState> _server;
    std::unique_ptr<ClientState> _client;
    aylo::ecs::Commands _commands{_clientApp.getWorld()};
    std::vector<aylo::ecs::DynamicQuery> _queries;
    std::vector<InFlight> _toClient;
    std::vector<InFlight> _toServer;
    std::uint32_t _tick{0};
    Entity _ship;
};

/// @return The input that holds `move` at @p axis, and `jump` if @p jump.
PlayerInput move(const float axis, const bool jump = false) {
    PlayerInput input{.buttons = jump ? 1U : 0U};
    input.axes[0] = axis;
    return input;
}

/// @brief Ticks until the client has its ship and predicts it.
void join(Game& game, const Link& link) {
    for (int tick = 0; tick < 20; ++tick) {
        game.tick(link, PlayerInput{});
    }
    ASSERT_TRUE(game.clientShip());
}
}  // namespace

TEST(Prediction, MovesTheLocalPlayerAtOnce) {
    Game game{1};
    const Link link{.delay = 2, .jitter = 2};
    join(game, link);
    const float before = game.clientShip()->x;
    const std::size_t waiting = game.client().unconfirmedCount();
    game.tick(link, move(1.F));
    EXPECT_FLOAT_EQ(game.clientShip()->x, before + 1.F);  // not a round trip later
    EXPECT_FLOAT_EQ(game.serverShip().x, before);         // the server has not seen it yet
    EXPECT_LE(game.client().unconfirmedCount(), waiting + 1);
}

TEST(Prediction, EndsWhereTheServerPutsThePlayerOverABadLink) {
    for (std::uint32_t seed = 1; seed <= 5; ++seed) {
        Game game{seed};
        const Link link{.loss = 0.2, .delay = 1, .jitter = 6};
        join(game, link);
        std::mt19937 random{seed};
        for (int tick = 0; tick < 200; ++tick) {
            const float axis = std::uniform_real_distribution<float>{-1.F, 1.F}(random);
            game.tick(link, move(axis, (tick % 7) < 3));
        }
        game.settle();
        ASSERT_TRUE(game.clientShip()) << "seed " << seed;
        EXPECT_FLOAT_EQ(game.clientShip()->x, game.serverShip().x) << "seed " << seed;
        EXPECT_FLOAT_EQ(game.clientShip()->y, game.serverShip().y) << "seed " << seed;
        EXPECT_GT(game.client().correctionCount(), 0U) << "seed " << seed;  // lost inputs: the server guessed
    }
}

TEST(Prediction, AgreesWithTheServerWithoutCorrectionsOnASteadyLink) {
    Game game{2};
    const Link link{.delay = 3};  // late, but steady and nothing lost: the server applies every input once
    join(game, link);
    for (int tick = 0; tick < 100; ++tick) {
        game.tick(link, move(0.5F, (tick % 5) < 2));  // held two ticks: one press, then held
        const float shown = game.clientShip()->x;
        EXPECT_GE(shown, game.serverShip().x);  // ahead of the server, never behind
    }
    game.settle();
    EXPECT_EQ(game.client().correctionCount(), 0U);
    EXPECT_FLOAT_EQ(game.clientShip()->x, game.serverShip().x);
}

TEST(Prediction, ReplaysOnTheServersStateWhenASnapshotLeavesThePlayerOut) {
    Game game{5};
    const Link link{.delay = 2};
    join(game, link);
    const float still = game.serverShip().x;
    const Link lost{.down = true};
    for (int tick = 1; tick <= 10; ++tick) {
        // The server hears nothing: it repeats the neutral input, the ship stays, and its snapshots leave it out.
        game.tick(lost, link, move(1.F));
        EXPECT_FLOAT_EQ(game.serverShip().x, still);
        EXPECT_FLOAT_EQ(game.clientShip()->x, still + static_cast<float>(tick));  // each input counted once
    }
    game.settle();
    EXPECT_FLOAT_EQ(game.clientShip()->x, game.serverShip().x);  // the lost inputs are undone
}

TEST(Prediction, CorrectsAPushTheClientDidNotKnow) {
    Game game{3};
    const Link link{.delay = 2};
    join(game, link);
    for (int tick = 0; tick < 10; ++tick) {
        game.tick(link, move(1.F));
    }
    game.push(100.F);
    for (int tick = 0; tick < 10; ++tick) {
        game.tick(link, move(1.F));
    }
    game.settle();
    EXPECT_GT(game.client().correctionCount(), 0U);
    EXPECT_FLOAT_EQ(game.clientShip()->x, game.serverShip().x);  // snapped onto the server's, inputs replayed
}

TEST(Prediction, SuspendsWhenTheRingIsFullAndResumesAtTheNextSnapshot) {
    Game game{4};
    const Link good{.delay = 1};
    join(game, good);
    const Link dead{.down = true};
    std::size_t ticks = 0;
    while (!game.client().isPredictionSuspended() && ticks < 2 * ClientState::kMaxUnconfirmedInputs) {
        EXPECT_LE(game.client().unconfirmedCount(), ClientState::kMaxUnconfirmedInputs);
        game.tick(dead, move(1.F));
        ++ticks;
    }
    ASSERT_TRUE(game.client().isPredictionSuspended());
    EXPECT_GE(ticks, ClientState::kMaxUnconfirmedInputs - 4);  // the inputs already in flight count too
    EXPECT_EQ(game.client().unconfirmedCount(), ClientState::kMaxUnconfirmedInputs);  // none dropped silently
    const float frozen = game.clientShip()->x;
    game.tick(dead, move(1.F));
    EXPECT_FLOAT_EQ(game.clientShip()->x, frozen);  // no longer predicted

    for (int tick = 0; tick < 5; ++tick) {
        game.tick(good, move(1.F));
    }
    EXPECT_FALSE(game.client().isPredictionSuspended());
    game.settle();
    EXPECT_FLOAT_EQ(game.clientShip()->x, game.serverShip().x);
}

TEST(Prediction, TheSchedulesKnowWhetherAGameHasAPredictedSystem) {
    App world{RunMode::kClient};
    world.addPlugin(ReplicationPlugin{});
    EXPECT_FALSE(world.getSchedules().hasPredicted());
    world.addSystem(Phase::kFixedUpdate, "game.moveShips", &moveShips).predicted(true);
    EXPECT_TRUE(world.getSchedules().hasPredicted());
}
