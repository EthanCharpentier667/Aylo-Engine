/*
** EPITECH PROJECT, 2026
** aylo
** File description:
** ConvergenceTests
*/

#include <gtest/gtest.h>

#include <cstddef>
#include <cstdint>
#include <iostream>
#include <map>
#include <memory>
#include <optional>
#include <random>
#include <utility>
#include <vector>

#include "ServerFixtures.hpp"
#include "aylo/ecs/app/App.hpp"
#include "aylo/ecs/command/Commands.hpp"
#include "aylo/ecs/component/Components.hpp"
#include "aylo/ecs/entity/Entity.hpp"
#include "aylo/ecs/query/DynamicQuery.hpp"
#include "aylo/ecs/system/DynamicQueries.hpp"
#include "aylo/ecs/world/World.hpp"
#include "aylo/network/NetworkSettings.hpp"
#include "aylo/network/Types.hpp"
#include "aylo/network/client/ClientEvent.hpp"
#include "aylo/network/io/Address.hpp"
#include "aylo/network/protocol/Constants.hpp"
#include "aylo/network/server/RoomMessages.hpp"
#include "aylo/replication/ReplicationPlugin.hpp"
#include "aylo/replication/ReplicationSettings.hpp"
#include "aylo/replication/client/ClientState.hpp"
#include "aylo/replication/component/NetworkId.hpp"
#include "aylo/replication/input/InputKind.hpp"
#include "aylo/replication/input/InputLayout.hpp"
#include "aylo/replication/input/InputMessage.hpp"
#include "aylo/replication/query/ReplicatedQueries.hpp"
#include "aylo/replication/server/ServerState.hpp"

/// @file Two worlds, a server's and a client's, joined by a bad link (lost, delayed and reordered messages, both ways):
/// whatever the server's game does, the client's world must end up the same once the game is quiet (NET-21). No
/// socket: the server's snapshots and the client's confirmations go through a queue that loses and delays them.
namespace {
namespace network = aylo::network;
using aylo::ecs::App;
using aylo::ecs::Entity;
using aylo::ecs::Presence;
using aylo::ecs::ReplicationMode;
using aylo::replication::ReplicationPlugin;
using aylo::replication::ReplicationSettings;
using aylo::replication::client::ClientState;
using aylo::replication::component::NetworkId;
using aylo::replication::input::InputKind;
using aylo::replication::input::InputLayout;
using aylo::replication::input::InputSample;
using aylo::replication::server::ServerState;
using aylo::test::server::Follow;
using aylo::test::server::Position;

constexpr network::ClientId kClient = 1;

/// @brief Registers what both sides replicate, in the same order on both.
void registerComponents(App& app) {
    app.addPlugin(ReplicationPlugin{});
    auto& components = app.getWorld().getComponents();
    static_cast<void>(
        components.registerType<Position>({.presence = Presence::kBoth, .replication = ReplicationMode::kEveryChange}));
    static_cast<void>(
        components.registerType<Follow>({.presence = Presence::kBoth, .replication = ReplicationMode::kEveryChange}));
}

/// @return The input actions both sides declare.
InputLayout makeLayout() {
    InputLayout layout;
    layout.add("fire", InputKind::kButton);
    return layout;
}

/// @brief A message on its way, and the tick it arrives at.
struct InFlight {
    std::uint32_t arrival{0};
    network::Bytes payload;
};

/// @brief What a link does to the messages: the share it loses, and how many ticks it may hold one back.
struct Link {
    double loss{0.0};
    std::uint32_t maxDelay{0};
};

/// @brief The server's world and state, the client's world and state, and the link between them.
class Harness {
  public:
    explicit Harness(const std::uint32_t seed) : _random{seed} {
        registerComponents(_serverApp);
        registerComponents(_clientApp);
        _serverLayout = makeLayout();
        _clientLayout = makeLayout();
        _server = std::make_unique<ServerState>(network::NetworkSettings{}, ReplicationSettings{}, serverWorld());
        _server->prepare(_serverLayout);
        _client = std::make_unique<ClientState>(network::io::Address::resolve("127.0.0.1", 9).value(),
                                                network::NetworkSettings{}, clientWorld());
        _clientLayout.freeze();
        for (network::Bytes& message : _server->manifest().encode(ReplicationSettings{})) {
            _client->handle(
                network::client::ServerMessage{.channel = network::Channel::kReliable, .payload = std::move(message)},
                _clientLayout, _commands);
        }
        static_cast<void>(_server->handle(network::server::ClientJoined{kClient}, _serverLayout));
    }

    aylo::ecs::World& serverWorld() { return _serverApp.getWorld(); }
    aylo::ecs::World& clientWorld() { return _clientApp.getWorld(); }
    ServerState& server() { return *_server; }
    ClientState& client() { return *_client; }

    /// @brief Whether the client confirms what it applied; without, the server sends the complete world every time.
    void setConfirming(const bool confirming) { _confirming = confirming; }

    /// @brief Spawns a replicated entity on the server and gives it its NetworkId.
    Entity spawn(const float x) {
        const Entity entity = serverWorld().spawn(Position{.x = x, .y = -x});
        static_cast<void>(_server->track(entity));
        _alive.push_back(entity);
        return entity;
    }

    /// @brief One tick: the game changes the server's world as @p game says, the server sends its snapshot, the
    /// client receives what arrives and confirms.
    template <typename Game>
    void tick(const Link& link, Game game) {
        ++_tick;
        game(*this);
        std::size_t sent = 0;
        for (network::server::SendMessage& message : buildSnapshots()) {
            _bytesSent += message.payload.size();
            if (++sent > network::protocol::kMaxDatagramsPerFlush) {
                continue;  // the transport drops what a flush cannot send
            }
            send(_toClient, link, std::move(message.payload));
        }
        for (network::Bytes& payload : arrived(_toClient)) {
            static_cast<void>(_client->applySnapshot(payload, _commands));
            _commands.flush();
        }
        if (_confirming) {
            const network::Bytes input = aylo::replication::input::encodeInput(
                {.lastAppliedSnapshot = _client->lastWholeTick(), .inputs = {InputSample{.sequence = _tick}}},
                _clientLayout);
            send(_toServer, link, input);
        }
        for (network::Bytes& payload : arrived(_toServer)) {
            static_cast<void>(_server->handle(
                network::server::ClientMessage{
                    .client = kClient, .channel = network::Channel::kUnreliable, .payload = std::move(payload)},
                _serverLayout));
        }
    }

    /// @brief A tick of a game that changes things at random: moves, spawns, despawns, adds and removes Follow.
    void playRandomly(const Link& link) {
        tick(link, [](Harness& harness) { harness.changeRandomly(); });
    }

    /// @brief A tick where every entity moves.
    void moveAll(const Link& link) {
        tick(link, [](Harness& harness) {
            for (const Entity entity : harness._alive) {
                harness.serverWorld().getComponents().getMut<Position>(entity)->x += 1.F;
            }
        });
    }

    /// @brief Spawns @p count entities that each follow another one, half of them one spawned later.
    void spawnFollowers(const std::size_t count) {
        const std::size_t first = _alive.size();
        for (std::size_t index = 0; index < count; ++index) {
            static_cast<void>(spawn(static_cast<float>(index)));
        }
        for (std::size_t index = 0; index < count; ++index) {
            const Entity target = _alive.at(first + ((index + (count / 2)) % count));
            static_cast<void>(serverWorld().getComponents().add(_alive.at(first + index), Follow{.target = target}));
        }
    }

    /// @return The current server tick.
    [[nodiscard]] std::uint32_t tickCount() const noexcept { return _tick; }

    /// @brief A tick where the game changes nothing.
    void stayQuiet(const Link& link) {
        tick(link, [](Harness&) {});
    }

    /// @brief Checks the client's world holds every replicated entity of the server, with the same values, and no
    /// other.
    void expectConverged() {
        auto& serverComponents = serverWorld().getComponents();
        auto& clientComponents = clientWorld().getComponents();
        std::size_t listed = 0;
        for (const Entity entity : _alive) {
            const std::uint32_t networkId = _server->findNetworkId(entity).value();
            const Entity mirror = _client->find(networkId);
            ASSERT_NE(mirror, Entity{}) << "entity " << networkId << " is missing on the client";
            ++listed;
            const Position* position = serverComponents.get<Position>(entity);
            const Position* copy = clientComponents.get<Position>(mirror);
            ASSERT_NE(copy, nullptr) << "entity " << networkId;
            EXPECT_EQ(copy->x, position->x) << "entity " << networkId;
            EXPECT_EQ(copy->y, position->y) << "entity " << networkId;
            const Follow* follow = serverComponents.get<Follow>(entity);
            const Follow* followCopy = clientComponents.get<Follow>(mirror);
            ASSERT_EQ(follow != nullptr, followCopy != nullptr) << "Follow of entity " << networkId;
            if (follow != nullptr) {
                const std::optional<std::uint32_t> target = _server->findNetworkId(follow->target);
                EXPECT_EQ(followCopy->target, target ? _client->find(*target) : Entity{}) << "entity " << networkId;
            }
        }
        std::size_t mirrored = 0;
        for (std::uint32_t networkId = 1; networkId < kMaxNetworkId; ++networkId) {
            mirrored += _client->find(networkId) == Entity{} ? 0 : 1;
        }
        EXPECT_EQ(mirrored, listed) << "the client holds entities the server despawned";
    }

    /// @return The snapshot bytes sent to the client so far.
    [[nodiscard]] std::size_t bytesSent() const noexcept { return _bytesSent; }

  private:
    static constexpr std::uint32_t kMaxNetworkId = 4096;  ///< Above any id a test hands out.

    std::vector<network::server::SendMessage> buildSnapshots() {
        _queries.clear();
        for (const aylo::ecs::QueryBuilder& builder :
             aylo::replication::query::makeReplicatedReads(serverWorld()).queries) {
            _queries.push_back(builder.build(serverWorld().getComponents()).value());
        }
        return _server->buildSnapshots(_tick, aylo::ecs::DynamicQueries{_queries, serverWorld().getChangeTick()});
    }

    void send(std::vector<InFlight>& queue, const Link& link, network::Bytes payload) {
        if (std::uniform_real_distribution<double>{0.0, 1.0}(_random) < link.loss) {
            return;
        }
        const std::uint32_t delay = std::uniform_int_distribution<std::uint32_t>{0, link.maxDelay}(_random);
        queue.push_back({.arrival = _tick + delay, .payload = std::move(payload)});
    }

    /// @return The messages of @p queue due now, in a random order when several are: the link reorders them.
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

    void changeRandomly() {
        auto& components = serverWorld().getComponents();
        std::uniform_int_distribution<int> roll{0, 99};
        for (const Entity entity : _alive) {
            if (roll(_random) < 30) {
                components.getMut<Position>(entity)->x += 1.F;
            }
        }
        if (roll(_random) < 20 || _alive.empty()) {
            static_cast<void>(spawn(static_cast<float>(_tick)));
        }
        if (!_alive.empty() && roll(_random) < 10) {
            const std::size_t index = std::uniform_int_distribution<std::size_t>{0, _alive.size() - 1}(_random);
            serverWorld().despawn(_alive.at(index));
            _alive.erase(_alive.begin() + static_cast<std::ptrdiff_t>(index));
        }
        if (!_alive.empty() && roll(_random) < 15) {
            const Entity entity = _alive.at(std::uniform_int_distribution<std::size_t>{0, _alive.size() - 1}(_random));
            if (components.get<Follow>(entity) != nullptr) {
                static_cast<void>(components.remove<Follow>(entity));
            } else {
                const Entity target =
                    _alive.at(std::uniform_int_distribution<std::size_t>{0, _alive.size() - 1}(_random));
                static_cast<void>(components.add(entity, Follow{.target = target}));
            }
        }
        // A Follow whose target was despawned points at nothing, as the server writes it: an id of 0.
        for (const Entity entity : _alive) {
            const Follow* follow = components.get<Follow>(entity);
            if (follow != nullptr && !follow->target.isNull() && !serverWorld().isAlive(follow->target)) {
                components.getMut<Follow>(entity)->target = Entity{};
            }
        }
    }

    std::mt19937 _random;
    App _serverApp;
    App _clientApp;
    InputLayout _serverLayout;
    InputLayout _clientLayout;
    std::unique_ptr<ServerState> _server;
    std::unique_ptr<ClientState> _client;
    aylo::ecs::Commands _commands{_clientApp.getWorld()};
    std::vector<aylo::ecs::DynamicQuery> _queries;
    std::vector<Entity> _alive;
    std::vector<InFlight> _toClient;
    std::vector<InFlight> _toServer;
    std::uint32_t _tick{0};
    std::size_t _bytesSent{0};
    bool _confirming{true};
};

/// @brief Plays a random game over @p link, then a quiet period long enough for a snapshot to get through.
void playThenSettle(Harness& harness, const Link& link, const int ticks = 300) {
    for (int tick = 0; tick < ticks; ++tick) {
        harness.playRandomly(link);
    }
    for (int tick = 0; tick < 120; ++tick) {
        harness.stayQuiet(link);
    }
}
}  // namespace

TEST(ReplicationConvergence, ConvergesOnAPerfectLink) {
    Harness harness{1};
    playThenSettle(harness, {});
    harness.expectConverged();
    EXPECT_GT(harness.server().deltaSnapshotCount(), 0U);
}

TEST(ReplicationConvergence, ConvergesWithTenPercentLossAndReordering) {
    Harness harness{2};
    playThenSettle(harness, {.loss = 0.1, .maxDelay = 3});
    harness.expectConverged();
    EXPECT_GT(harness.server().deltaSnapshotCount(), 0U);
}

TEST(ReplicationConvergence, ConvergesWithThirtyPercentLossAndReordering) {
    Harness harness{3};
    playThenSettle(harness, {.loss = 0.3, .maxDelay = 5});
    harness.expectConverged();
}

TEST(ReplicationConvergence, ConvergesWhenTheClientNeverConfirms) {
    Harness harness{4};
    harness.setConfirming(false);
    playThenSettle(harness, {.loss = 0.1, .maxDelay = 3});
    harness.expectConverged();
    EXPECT_EQ(harness.server().deltaSnapshotCount(), 0U);
}

TEST(ReplicationConvergence, ConvergesWithAWorldSplitIntoParts) {
    Harness harness{5};
    const Link link{.loss = 0.1, .maxDelay = 2};
    harness.tick(link, [](Harness& game) {
        for (int index = 0; index < 300; ++index) {  // far more than one message holds
            static_cast<void>(game.spawn(static_cast<float>(index)));
        }
    });
    playThenSettle(harness, link, 100);
    harness.expectConverged();
}

TEST(ReplicationConvergence, ConvergesWithManyEntitiesMovingAtOnce) {
    // Most deltas are too big for one message here: they come in parts.
    Harness harness{6};
    const Link link{.loss = 0.1, .maxDelay = 2};
    harness.tick(link, [](Harness& game) {
        for (int index = 0; index < 150; ++index) {
            static_cast<void>(game.spawn(static_cast<float>(index)));
        }
    });
    playThenSettle(harness, link, 100);
    harness.expectConverged();
}

/// @brief Entities of about 23 bytes each: a world of some 15 parts, twice what a tick can send (#310).
constexpr std::size_t kLargeWorld = 600;

TEST(ReplicationConvergence, AWorldLargerThanATickReachesAClientThatConnectsToIt) {
    for (const Link& link : {Link{}, Link{.loss = 0.1, .maxDelay = 3}}) {
        Harness harness{8};
        harness.tick(link, [](Harness& game) { game.spawnFollowers(kLargeWorld); });
        for (int tick = 0; tick < 80; ++tick) {
            harness.stayQuiet(link);
        }
        harness.expectConverged();
        // Then deltas again, from the world it got: nothing changes, so next to nothing is sent.
        const std::size_t before = harness.bytesSent();
        harness.stayQuiet(link);
        EXPECT_LT(harness.bytesSent() - before, 100U);
    }
}

TEST(ReplicationConvergence, AWorldLargerThanATickConvergesWhenAllOfItChangesInOneTick) {
    for (const Link& link : {Link{}, Link{.loss = 0.1, .maxDelay = 3}}) {
        Harness harness{9};
        for (int tick = 0; tick < 60; ++tick) {  // a few at a time, in deltas
            harness.tick(link, [](Harness& game) { game.spawnFollowers(kLargeWorld / 60); });
        }
        harness.moveAll(link);
        for (int tick = 0; tick < 80; ++tick) {
            harness.stayQuiet(link);
        }
        harness.expectConverged();
    }
}

TEST(ReplicationConvergence, AWorldLargerThanATickThatNeverRestsKeepsReachingTheClient) {
    Harness harness{10};
    const Link link{.loss = 0.02, .maxDelay = 3};
    harness.tick(link, [](Harness& game) { game.spawnFollowers(kLargeWorld); });
    for (int tick = 0; tick < 200; ++tick) {
        harness.moveAll(link);
        if (tick > 60) {
            ASSERT_LT(harness.tickCount() - harness.client().lastWholeTick(), 60U) << "the client is frozen";
        }
    }
    for (int tick = 0; tick < 80; ++tick) {
        harness.stayQuiet(link);
    }
    harness.expectConverged();
}

/// @brief The bandwidth of complete snapshots against deltas on the same game (docs/benchmarks/replication.md). The
/// numbers are printed; the test checks only that deltas send less.
TEST(ReplicationBandwidth, DeltasSendLessThanCompleteSnapshots) {
    constexpr int kTicks = 600;  // 10 s at 60 snapshots a second
    std::map<bool, std::size_t> bytes;
    for (const bool confirming : {false, true}) {
        Harness harness{42};
        harness.setConfirming(confirming);
        for (int tick = 0; tick < kTicks; ++tick) {
            harness.playRandomly({.loss = 0.02, .maxDelay = 6});
        }
        bytes[confirming] = harness.bytesSent();
    }
    const double seconds = kTicks / 60.0;
    std::cout << "[bandwidth] complete snapshots: " << static_cast<double>(bytes[false]) / seconds
              << " B/s per client; deltas: " << static_cast<double>(bytes[true]) / seconds << " B/s per client\n";
    EXPECT_LT(bytes[true], bytes[false]);
}

/// @brief The same comparison on a scene closer to a game: 100 entities that never move (the level) and 8 that move
/// every tick (the players).
TEST(ReplicationBandwidth, DeltasSendLittleForAStillLevel) {
    constexpr int kTicks = 600;
    std::map<bool, std::size_t> bytes;
    for (const bool confirming : {false, true}) {
        Harness harness{7};
        harness.setConfirming(confirming);
        std::vector<Entity> players;
        harness.tick({}, [&players](Harness& game) {
            for (int index = 0; index < 100; ++index) {
                static_cast<void>(game.spawn(static_cast<float>(index)));
            }
            for (int index = 0; index < 8; ++index) {
                players.push_back(game.spawn(static_cast<float>(-index)));
            }
        });
        for (int tick = 0; tick < kTicks; ++tick) {
            harness.tick({.loss = 0.02, .maxDelay = 6}, [&players](Harness& game) {
                for (const Entity player : players) {
                    game.serverWorld().getComponents().getMut<Position>(player)->x += 1.F;
                }
            });
        }
        bytes[confirming] = harness.bytesSent();
        for (int tick = 0; tick < 60; ++tick) {  // the last moves are still on their way
            harness.stayQuiet({.loss = 0.02, .maxDelay = 6});
        }
        harness.expectConverged();
    }
    const double seconds = kTicks / 60.0;
    std::cout << "[bandwidth] still level, complete snapshots: " << static_cast<double>(bytes[false]) / seconds
              << " B/s per client; deltas: " << static_cast<double>(bytes[true]) / seconds << " B/s per client\n";
    EXPECT_LT(bytes[true] * 4, bytes[false]);
}
