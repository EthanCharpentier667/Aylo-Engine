/*
** EPITECH PROJECT, 2026
** aylo
** File description:
** ScheduleTests
*/

#include <gmock/gmock.h>
#include <gtest/gtest.h>

#include <algorithm>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "aylo/ecs/command/Commands.hpp"
#include "aylo/ecs/component/ComponentTraits.hpp"
#include "aylo/ecs/event/EventInfo.hpp"
#include "aylo/ecs/event/EventTraits.hpp"
#include "aylo/ecs/exceptions/ScheduleException.hpp"
#include "aylo/ecs/query/Query.hpp"
#include "aylo/ecs/resource/ResourceTraits.hpp"
#include "aylo/ecs/schedule/Phase.hpp"
#include "aylo/ecs/schedule/RunMode.hpp"
#include "aylo/ecs/schedule/Schedule.hpp"
#include "aylo/ecs/system/EventReader.hpp"
#include "aylo/ecs/system/EventWriter.hpp"
#include "aylo/ecs/system/ResourceParam.hpp"
#include "aylo/ecs/system/Side.hpp"
#include "aylo/ecs/system/System.hpp"
#include "aylo/ecs/type/TypeInfo.hpp"
#include "aylo/ecs/world/World.hpp"

namespace aylo::test::schedule {
struct Marker {};
AYLO_ECS_COMPONENT(Marker, "test.schedule.Marker");

struct ServerRuns {
    int count;
};
AYLO_ECS_RESOURCE(ServerRuns, "test.schedule.ServerRuns", count);

struct ClientRuns {
    int count;
};
AYLO_ECS_RESOURCE(ClientRuns, "test.schedule.ClientRuns", count);

struct BothRuns {
    int count;
};
AYLO_ECS_RESOURCE(BothRuns, "test.schedule.BothRuns", count);

struct SeenInPhase {
    int count;
};
AYLO_ECS_RESOURCE(SeenInPhase, "test.schedule.SeenInPhase", count);

struct SeenAfterPhase {
    int count;
};
AYLO_ECS_RESOURCE(SeenAfterPhase, "test.schedule.SeenAfterPhase", count);

struct Health {
    int value;
};
AYLO_ECS_COMPONENT(Health, "test.schedule.Health", value);

struct Glow {
    float intensity;
};
AYLO_ECS_COMPONENT(Glow, "test.schedule.Glow", intensity);

struct Score {
    int value;
};
AYLO_ECS_RESOURCE(Score, "test.schedule.Score", value);

struct Hit {
    int damage;
};
AYLO_ECS_EVENT(Hit, "test.schedule.Hit", damage);

struct Heal {
    int amount;
};
AYLO_ECS_EVENT(Heal, "test.schedule.Heal", amount);
}  // namespace aylo::test::schedule

namespace {
using aylo::ecs::Commands;
using aylo::ecs::EventId;
using aylo::ecs::Phase;
using aylo::ecs::Query;
using aylo::ecs::ResMut;
using aylo::ecs::RunMode;
using aylo::ecs::Schedule;
using aylo::ecs::Side;
using aylo::ecs::System;
using aylo::ecs::World;
using aylo::ecs::exceptions::ScheduleException;
using aylo::test::schedule::BothRuns;
using aylo::test::schedule::ClientRuns;
using aylo::test::schedule::Heal;
using aylo::test::schedule::Hit;
using aylo::test::schedule::Marker;
using aylo::test::schedule::SeenAfterPhase;
using aylo::test::schedule::SeenInPhase;
using aylo::test::schedule::ServerRuns;

void noop() {}

void countServer(ResMut<ServerRuns> runs) { ++runs->count; }
void countClient(ResMut<ClientRuns> runs) { ++runs->count; }
void countBoth(ResMut<BothRuns> runs) { ++runs->count; }

void spawnMarker(Commands& commands) { static_cast<void>(commands.spawn().add(Marker{})); }

void countInPhase(Query<aylo::ecs::With<Marker>> markers, ResMut<SeenInPhase> seen) {
    for (auto [entity] : markers) {
        ++seen->count;
    }
}

void countAfterPhase(Query<aylo::ecs::With<Marker>> markers, ResMut<SeenAfterPhase> seen) {
    for (auto [entity] : markers) {
        ++seen->count;
    }
}

void writeHealth(Query<aylo::test::schedule::Health> /*healths*/) {}
void readHealth(Query<const aylo::test::schedule::Health> /*healths*/) {}
void writeGlow(Query<aylo::test::schedule::Glow> /*glows*/) {}
void readHealthWriteGlow(Query<const aylo::test::schedule::Health, aylo::test::schedule::Glow> /*both*/) {}
void writeScore(ResMut<aylo::test::schedule::Score> /*score*/) {}
void appendScore(aylo::ecs::ResAppend<aylo::test::schedule::Score> /*score*/) {}
void readScore(aylo::ecs::Res<aylo::test::schedule::Score> /*score*/) {}
void sendHit(aylo::ecs::EventWriter<Hit> /*hits*/) {}
void readHit(aylo::ecs::EventReader<Hit> /*hits*/) {}
void sendHeal(aylo::ecs::EventWriter<Heal> /*heals*/) {}

/// @return The order of a schedule, as strings, to compare it.
std::vector<std::string> orderOf(const Schedule& schedule) {
    std::vector<std::string> names;
    for (const std::string_view name : schedule.getOrder()) {
        names.emplace_back(name);
    }
    return names;
}

/// @brief Expects build() to throw a ScheduleException whose message contains every text of `texts`.
void expectBuildError(Schedule& schedule, const std::vector<std::string>& texts) {
    try {
        schedule.build();
        FAIL() << "build() did not throw";
    } catch (const ScheduleException& error) {
        for (const std::string& text : texts) {
            EXPECT_NE(std::string_view{error.what()}.find(text), std::string_view::npos) << error.what();
        }
    }
}

/// @return The events of the schedule's list, as a vector to compare it.
std::vector<EventId> writtenBy(const Schedule& schedule) {
    const std::span<const EventId> events = schedule.getWrittenEvents();
    return {events.begin(), events.end()};
}
}  // namespace

TEST(Schedule, KnowsItsPhaseAndMode) {
    World world;
    const Schedule schedule{world, RunMode::kClient, Phase::kRender};
    EXPECT_EQ(schedule.getPhase(), Phase::kRender);
    EXPECT_EQ(schedule.getRunMode(), RunMode::kClient);
    EXPECT_FALSE(schedule.isBuilt());
    EXPECT_TRUE(schedule.getOrder().empty());
}

TEST(Schedule, RunsSystemsWithoutConstraintsByName) {
    World world;
    Schedule schedule{world, RunMode::kStandalone, Phase::kUpdate};
    schedule.addSystem("c", &noop);
    schedule.addSystem("a", &noop);
    schedule.addSystem("b", &noop);
    schedule.build();
    EXPECT_EQ(orderOf(schedule), (std::vector<std::string>{"a", "b", "c"}));
}

TEST(Schedule, FollowsAfterAndBefore) {
    World world;
    Schedule schedule{world, RunMode::kStandalone, Phase::kFixedUpdate};
    schedule.addSystem("a.damage", &noop).after("z.collision");
    schedule.addSystem("z.collision", &noop).after("m.movement");
    schedule.addSystem("m.movement", &noop);
    schedule.addSystem("b.input", &noop).before("m.movement");
    schedule.build();
    EXPECT_EQ(orderOf(schedule), (std::vector<std::string>{"b.input", "m.movement", "z.collision", "a.damage"}));
}

TEST(Schedule, OrdersTheSameWhateverTheRegistrationOrder) {
    World world;
    Schedule forward{world, RunMode::kStandalone, Phase::kUpdate};
    forward.addSystem("a", &noop);
    forward.addSystem("b", &noop).after("d");
    forward.addSystem("c", &noop);
    forward.addSystem("d", &noop);
    Schedule backward{world, RunMode::kStandalone, Phase::kUpdate};
    backward.addSystem("d", &noop);
    backward.addSystem("c", &noop);
    backward.addSystem("b", &noop).after("d");
    backward.addSystem("a", &noop);
    forward.build();
    backward.build();
    EXPECT_EQ(orderOf(forward), (std::vector<std::string>{"a", "c", "d", "b"}));
    EXPECT_EQ(orderOf(forward), orderOf(backward));
}

TEST(Schedule, RejectsACycleListingItsSystems) {
    World world;
    Schedule schedule{world, RunMode::kStandalone, Phase::kFixedUpdate};
    schedule.addSystem("a", &noop).after("c");
    schedule.addSystem("b", &noop).after("a");
    schedule.addSystem("c", &noop).after("b");
    schedule.addSystem("d", &noop).after("c");  // waits on the cycle, not part of it
    expectBuildError(schedule, {"cycle", "FixedUpdate", "'a'", "'b'", "'c'"});
}

TEST(Schedule, RejectsASystemOrderedAfterItself) {
    World world;
    Schedule schedule{world, RunMode::kStandalone, Phase::kUpdate};
    schedule.addSystem("loop", &noop).after("loop");
    expectBuildError(schedule, {"cycle", "'loop' -> 'loop'"});
}

TEST(Schedule, RejectsATargetOutsideTheSchedule) {
    World world;
    Schedule schedule{world, RunMode::kStandalone, Phase::kUpdate};
    schedule.addSystem("aylo.collision", &noop).after("aylo.movment");
    expectBuildError(schedule, {"'aylo.collision' runs after 'aylo.movment', which is not a system of phase Update"});
}

namespace {
/// @return A system named @p name in the group @p group, doing nothing.
System grouped(World& world, std::string name, std::string group) {
    System system{world, std::move(name), &noop};
    system.setGroup(std::move(group));
    return system;
}
}  // namespace

TEST(Schedule, OrdersASystemAgainstEveryMemberOfAGroup) {
    World world;
    Schedule schedule{world, RunMode::kStandalone, Phase::kUpdate};
    schedule.addSystem("game.Marker.onUpdate", &noop).after("game.Ball");
    schedule.addSystem(grouped(world, "game.Ball.onUpdate", "game.Ball"));
    schedule.addSystem(grouped(world, "game.Ball.other", "game.Ball"));
    schedule.addSystem("game.Last", &noop).before("game.Ball");
    schedule.build();
    EXPECT_THAT(schedule.getOrder(),
                ::testing::ElementsAre("game.Last", "game.Ball.onUpdate", "game.Ball.other", "game.Marker.onUpdate"));
}

TEST(Schedule, ADeclaredGroupWithNoSystemInThePhaseOrdersNothing) {
    World world;
    Schedule schedule{world, RunMode::kStandalone, Phase::kUpdate};
    schedule.addSystem("game.Marker.onUpdate", &noop).after("game.Ball");
    schedule.declareGroup("game.Ball");  // its systems are in other phases
    EXPECT_NO_THROW(schedule.build());
}

TEST(Schedule, ASystemNamingItsOwnGroupIsOrderedAgainstTheOthers) {
    World world;
    Schedule schedule{world, RunMode::kStandalone, Phase::kUpdate};
    schedule.addSystem(grouped(world, "game.A.second", "game.A")).after("game.A");
    schedule.addSystem(grouped(world, "game.A.first", "game.A"));
    schedule.build();
    EXPECT_THAT(schedule.getOrder(), ::testing::ElementsAre("game.A.first", "game.A.second"));
}

TEST(Schedule, RejectsANameThatIsNeitherASystemNorAGroup) {
    World world;
    Schedule schedule{world, RunMode::kStandalone, Phase::kUpdate};
    schedule.addSystem(grouped(world, "game.Ball.onUpdate", "game.Ball"));
    schedule.addSystem("game.Marker.onUpdate", &noop).after("game.Bal");
    expectBuildError(schedule, {"'game.Marker.onUpdate' runs after 'game.Bal'", "nor a group of systems"});
}

TEST(Schedule, RejectsTwoSystemsWithTheSameName) {
    World world;
    Schedule schedule{world, RunMode::kStandalone, Phase::kUpdate};
    schedule.addSystem("aylo.movement", &noop);
    EXPECT_TRUE(schedule.contains("aylo.movement"));
    EXPECT_FALSE(schedule.contains("aylo.collision"));
    EXPECT_THROW(schedule.addSystem("aylo.movement", &noop), ScheduleException);
    schedule.build();
    EXPECT_EQ(orderOf(schedule), (std::vector<std::string>{"aylo.movement"}));  // the second was not added
}

TEST(Schedule, RunsOnlyTheSystemsOfItsMode) {
    for (const RunMode mode : {RunMode::kServer, RunMode::kClient, RunMode::kStandalone}) {
        World world;
        world.getResources().insert(ServerRuns{.count = 0});
        world.getResources().insert(ClientRuns{.count = 0});
        world.getResources().insert(BothRuns{.count = 0});
        Schedule schedule{world, mode, Phase::kUpdate};
        schedule.addSystem("server", &countServer);  // kServer by default
        schedule.addSystem("client", &countClient).setSide(Side::kClient);
        schedule.addSystem("both", &countBoth).setSide(Side::kBoth);
        schedule.run();
        EXPECT_EQ(world.getResources().get<ServerRuns>()->count, mode == RunMode::kClient ? 0 : 1);
        EXPECT_EQ(world.getResources().get<ClientRuns>()->count, mode == RunMode::kServer ? 0 : 1);
        EXPECT_EQ(world.getResources().get<BothRuns>()->count, 1);
    }
}

TEST(Schedule, ClientsRunAPredictedSystemOnlyWhenAsked) {
    for (const RunMode mode : {RunMode::kServer, RunMode::kClient, RunMode::kStandalone}) {
        World world;
        world.getResources().insert(ServerRuns{.count = 0});
        world.getResources().insert(ClientRuns{.count = 0});
        Schedule schedule{world, mode, Phase::kFixedUpdate};
        schedule.addSystem("move", &countServer).predicted(true);
        schedule.addSystem("other", &countClient).setSide(Side::kBoth);
        EXPECT_TRUE(schedule.hasPredicted());
        schedule.run();
        // The server and a standalone world run it as any server system; a client leaves it out.
        EXPECT_EQ(world.getResources().get<ServerRuns>()->count, mode == RunMode::kClient ? 0 : 1);
        schedule.runPredicted();
        schedule.runPredicted();
        // Only a client runs it on demand, and only it: the rest of the schedule does not run again.
        EXPECT_EQ(world.getResources().get<ServerRuns>()->count, mode == RunMode::kClient ? 2 : 1);
        EXPECT_EQ(world.getResources().get<ClientRuns>()->count, 1);
    }
}

TEST(Schedule, RunsAPredictedSystemOnlyUnderItsCondition) {
    World world;
    world.getResources().insert(ServerRuns{.count = 0});
    Schedule schedule{world, RunMode::kClient, Phase::kFixedUpdate};
    bool allowed = false;
    schedule.addSystem("move", &countServer).predicted(true).runIf([&allowed](const World&) { return allowed; });
    schedule.runPredicted();
    EXPECT_EQ(world.getResources().get<ServerRuns>()->count, 0);
    allowed = true;
    schedule.runPredicted();
    EXPECT_EQ(world.getResources().get<ServerRuns>()->count, 1);
}

TEST(Schedule, RefusesAPredictedSystemThatIsNotAServerSystemOfFixedUpdate) {
    World world;
    Schedule update{world, RunMode::kClient, Phase::kUpdate};
    update.addSystem("move", &noop).predicted(true);
    expectBuildError(update, {"'move'", "predicted", "FixedUpdate"});

    Schedule fixed{world, RunMode::kClient, Phase::kFixedUpdate};
    fixed.addSystem("move", &noop).predicted(true).setSide(Side::kBoth);
    expectBuildError(fixed, {"'move'", "predicted", "not a server system"});

    Schedule plain{world, RunMode::kClient, Phase::kFixedUpdate};
    plain.addSystem("move", &noop);
    EXPECT_FALSE(plain.hasPredicted());
    EXPECT_NO_THROW(plain.runPredicted());
}

TEST(Schedule, AppliesCommandsAfterItsSystems) {
    World world;
    world.getResources().insert(SeenInPhase{.count = 0});
    world.getResources().insert(SeenAfterPhase{.count = 0});
    Schedule fixed{world, RunMode::kStandalone, Phase::kFixedUpdate};
    fixed.addSystem("spawn", &spawnMarker);
    fixed.addSystem("count", &countInPhase).after("spawn");
    Schedule update{world, RunMode::kStandalone, Phase::kUpdate};
    update.addSystem("later", &countAfterPhase);
    fixed.run();
    EXPECT_EQ(world.getResources().get<SeenInPhase>()->count, 0);  // the spawn waits for the end of the schedule
    EXPECT_EQ(world.getEntityCount(), 1U);
    update.run();
    EXPECT_EQ(world.getResources().get<SeenAfterPhase>()->count, 1);
}

TEST(Schedule, BuildsWhenRunAndAgainAfterChanges) {
    World world;
    world.getResources().insert(ServerRuns{.count = 0});
    world.getResources().insert(ClientRuns{.count = 0});
    Schedule schedule{world, RunMode::kStandalone, Phase::kUpdate};
    schedule.addSystem("server", &countServer);
    schedule.run();  // built on the first run
    EXPECT_TRUE(schedule.isBuilt());
    EXPECT_EQ(orderOf(schedule), (std::vector<std::string>{"server"}));

    schedule.addSystem("client", &countClient);
    EXPECT_FALSE(schedule.isBuilt());
    schedule.run();  // built again: the new system runs
    EXPECT_EQ(orderOf(schedule), (std::vector<std::string>{"client", "server"}));
    EXPECT_EQ(world.getResources().get<ClientRuns>()->count, 1);
    EXPECT_EQ(world.getResources().get<ServerRuns>()->count, 2);
}

TEST(Schedule, RunThrowsWhenItCannotBeBuilt) {
    World world;
    Schedule schedule{world, RunMode::kStandalone, Phase::kUpdate};
    schedule.addSystem("a", &noop).after("missing");
    EXPECT_THROW(schedule.run(), ScheduleException);
    EXPECT_FALSE(schedule.isBuilt());
}

TEST(Schedule, RejectsTwoWritersOfAComponentWithNoOrder) {
    World world;
    Schedule schedule{world, RunMode::kStandalone, Phase::kFixedUpdate};
    schedule.addSystem("aylo.damage", &writeHealth);
    schedule.addSystem("aylo.regen", &writeHealth);
    expectBuildError(schedule, {"phase FixedUpdate",
                                "'aylo.damage' and 'aylo.regen' both use component "
                                "'test.schedule.Health', one of them writing it"});
}

TEST(Schedule, RejectsAReaderAndAWriterWithNoOrder) {
    World world;
    Schedule schedule{world, RunMode::kStandalone, Phase::kUpdate};
    schedule.addSystem("ui", &readHealth);
    schedule.addSystem("damage", &writeHealth);
    expectBuildError(schedule, {"'damage' and 'ui' both use component 'test.schedule.Health'"});
}

TEST(Schedule, RejectsConflictsOnResourcesAndEvents) {
    World world;
    Schedule resources{world, RunMode::kStandalone, Phase::kUpdate};
    resources.addSystem("a", &writeScore);
    resources.addSystem("b", &readScore);
    expectBuildError(resources, {"resource 'test.schedule.Score'"});

    Schedule events{world, RunMode::kStandalone, Phase::kUpdate};
    events.addSystem("detect", &sendHit);
    events.addSystem("react", &readHit);
    expectBuildError(events, {"event 'test.schedule.Hit'"});
}

TEST(Schedule, ListsEveryAmbiguousPair) {
    World world;
    Schedule schedule{world, RunMode::kStandalone, Phase::kUpdate};
    schedule.addSystem("a", &writeHealth);
    schedule.addSystem("b", &writeHealth);
    schedule.addSystem("c", &writeScore);
    schedule.addSystem("d", &readScore);
    expectBuildError(schedule, {"'a' and 'b'", "'c' and 'd'"});
}

TEST(Schedule, AcceptsReadersSharingData) {
    World world;
    Schedule schedule{world, RunMode::kStandalone, Phase::kUpdate};
    schedule.addSystem("a", &readHealth);
    schedule.addSystem("b", &readHealth);
    EXPECT_NO_THROW(schedule.build());
}

TEST(Schedule, AcceptsSystemsAppendingToAResource) {
    World world;
    Schedule schedule{world, RunMode::kStandalone, Phase::kUpdate};
    schedule.addSystem("a", &appendScore);
    schedule.addSystem("b", &appendScore);
    EXPECT_NO_THROW(schedule.build());
}

TEST(Schedule, RefusesAnAppendUnorderedWithAWriteOrARead) {
    World world;
    Schedule schedule{world, RunMode::kStandalone, Phase::kUpdate};
    schedule.addSystem("append", &appendScore);
    schedule.addSystem("read", &readScore);
    schedule.addSystem("write", &writeScore).after("read");
    expectBuildError(schedule, {"'append' and 'read'", "'append' and 'write'"});
}

TEST(Schedule, AcceptsAppendsOrderedAgainstWhatEmptiesTheResource) {
    World world;
    Schedule schedule{world, RunMode::kStandalone, Phase::kUpdate};
    schedule.addSystem("a", &appendScore).before("empty");
    schedule.addSystem("b", &appendScore).before("empty");
    schedule.addSystem("empty", &writeScore);
    EXPECT_NO_THROW(schedule.build());
}

TEST(Schedule, AcceptsConflictingSystemsOnceOrdered) {
    World world;
    Schedule schedule{world, RunMode::kStandalone, Phase::kUpdate};
    schedule.addSystem("damage", &writeHealth);
    schedule.addSystem("move", &noop).after("damage");
    schedule.addSystem("regen", &writeHealth).after("move");  // ordered through "move"
    schedule.addSystem("ui", &readHealth).after("regen");
    EXPECT_NO_THROW(schedule.build());
}

TEST(Schedule, StandaloneRunsAServerSystemBeforeAClientSystemThatTouchesTheSameData) {
    World world;
    Schedule schedule{world, RunMode::kStandalone, Phase::kUpdate};
    schedule.addSystem("a.client", &readHealth).setSide(Side::kClient);  // added first, and first by name
    schedule.addSystem("b.server", &writeHealth).setSide(Side::kServer);
    schedule.addSystem("c.both", &readScore).setSide(Side::kBoth);
    EXPECT_NO_THROW(schedule.build());
    EXPECT_THAT(orderOf(schedule), ::testing::ElementsAre("b.server", "a.client", "c.both"));
}

TEST(Schedule, StandaloneStillRejectsTwoServerSystemsWithNoOrder) {
    World world;
    Schedule schedule{world, RunMode::kStandalone, Phase::kUpdate};
    schedule.addSystem("a", &writeHealth).setSide(Side::kServer);
    schedule.addSystem("b", &readHealth).setSide(Side::kServer);
    expectBuildError(schedule, {"'a' and 'b'"});
}

TEST(Schedule, ChecksAmbiguitiesWhateverTheRunMode) {
    World world;
    Schedule schedule{world, RunMode::kServer, Phase::kUpdate};
    world.getComponents().registerType<aylo::test::schedule::Glow>({.presence = aylo::ecs::Presence::kClientOnly});
    schedule.addSystem("server", &writeGlow);
    schedule.addSystem("client", &writeGlow).setSide(Side::kClient);  // never run on a server
    expectBuildError(schedule, {"'client' and 'server'"});            // they do run together in standalone
}

TEST(Schedule, AcceptsAClientSystemThatWritesClientOnlyComponents) {
    World world;
    world.getComponents().registerType<aylo::test::schedule::Glow>({.presence = aylo::ecs::Presence::kClientOnly});
    Schedule schedule{world, RunMode::kClient, Phase::kUpdate};
    schedule.addSystem("glow", &readHealthWriteGlow).setSide(Side::kClient);  // reading a replicated one is fine
    EXPECT_NO_THROW(schedule.build());
}

TEST(Schedule, RefusesAClientSystemThatWritesAReplicatedComponent) {
    World world;
    world.getComponents().registerType<aylo::test::schedule::Health>(
        {.replication = aylo::ecs::ReplicationMode::kEveryChange});
    Schedule schedule{world, RunMode::kClient, Phase::kUpdate};
    auto config = schedule.addSystem("heal", &writeHealth);
    try {
        config.setSide(Side::kClient);
        FAIL() << "expected a ScheduleException";
    } catch (const ScheduleException& error) {
        EXPECT_THAT(error.what(), testing::HasSubstr("'heal'"));
        EXPECT_THAT(error.what(), testing::HasSubstr("test.schedule.Health"));
        EXPECT_THAT(error.what(), testing::HasSubstr("replicated"));
    }
    EXPECT_EQ(schedule.findSystem("heal")->getSide(), Side::kServer);  // the side is left as it was
}

TEST(Schedule, RefusesAClientSystemThatWritesAServerOnlyComponent) {
    World world;
    world.getComponents().registerType<aylo::test::schedule::Health>({.presence = aylo::ecs::Presence::kServerOnly});
    Schedule schedule{world, RunMode::kClient, Phase::kUpdate};
    EXPECT_THROW(schedule.addSystem("heal", &writeHealth).setSide(Side::kClient), ScheduleException);
}

TEST(Schedule, AcceptsAClientSystemThatWritesALocalComponent) {
    World world;  // Health is on both sides but never replicated: nothing overwrites it
    Schedule schedule{world, RunMode::kClient, Phase::kUpdate};
    EXPECT_NO_THROW(schedule.addSystem("heal", &writeHealth).setSide(Side::kClient));
}

TEST(Schedule, AcceptsAServerOrBothSystemThatWritesAReplicatedComponent) {
    World world;
    world.getComponents().registerType<aylo::test::schedule::Health>(
        {.replication = aylo::ecs::ReplicationMode::kEveryChange});
    Schedule schedule{world, RunMode::kStandalone, Phase::kUpdate};
    EXPECT_NO_THROW(schedule.addSystem("server", &writeHealth).setSide(Side::kServer));
    EXPECT_NO_THROW(schedule.addSystem("both", &writeHealth).setSide(Side::kBoth));
}

TEST(Schedule, ListsTheEventsItsSystemsWrite) {
    World world;
    Schedule schedule{world, RunMode::kStandalone, Phase::kFixedUpdate};
    schedule.addSystem("heal", &sendHeal);
    schedule.addSystem("hit", &sendHit);
    schedule.addSystem("hitAgain", &sendHit).after("hit");    // written twice, listed once
    schedule.addSystem("react", &readHit).after("hitAgain");  // reading does not count
    schedule.build();
    std::vector<EventId> expected{*world.getEvents().find("test.schedule.Hit"),
                                  *world.getEvents().find("test.schedule.Heal")};
    std::ranges::sort(expected);
    EXPECT_EQ(writtenBy(schedule), expected);
}

TEST(Schedule, ListsOnlyTheWritersOfItsMode) {
    World world;
    Schedule schedule{world, RunMode::kClient, Phase::kFixedUpdate};
    schedule.addSystem("hit", &sendHit).setSide(Side::kServer);
    schedule.build();
    EXPECT_TRUE(writtenBy(schedule).empty());
}

TEST(Schedule, BuildsAgainAfterASideChange) {
    World world;
    Schedule schedule{world, RunMode::kClient, Phase::kFixedUpdate};
    Schedule::SystemConfig hit = schedule.addSystem("hit", &sendHit);
    schedule.build();
    EXPECT_TRUE(writtenBy(schedule).empty());  // kServer by default: not run on a client
    hit.setSide(Side::kBoth);
    EXPECT_FALSE(schedule.isBuilt());
    schedule.build();
    EXPECT_EQ(writtenBy(schedule).size(), 1U);
}

namespace {
/// @return A system spec named @p name that runs @p function, after the systems of @p after.
template <typename Function>
Schedule::SystemSpec makeSpec(World& world, const std::string& name, Function function,
                              std::vector<std::string> after = {}, std::vector<std::string> before = {}) {
    return {.system = aylo::ecs::System{world, name, function}, .after = std::move(after), .before = std::move(before)};
}

/// @brief Expects replaceSystems() to throw a ScheduleException whose message contains @p text.
void expectReplaceError(Schedule& schedule, std::vector<Schedule::SystemSpec> systems,
                        const std::vector<std::string>& removed, const std::string_view text) {
    try {
        schedule.replaceSystems(std::move(systems), removed);
        FAIL() << "replaceSystems() did not throw";
    } catch (const ScheduleException& error) {
        EXPECT_NE(std::string_view{error.what()}.find(text), std::string_view::npos) << error.what();
    }
}
}  // namespace

TEST(ScheduleReplace, ReplacesASystemByName) {
    World world;
    world.getResources().insert(ServerRuns{.count = 0});
    world.getResources().insert(ClientRuns{.count = 0});
    Schedule schedule{world, RunMode::kStandalone, Phase::kUpdate};
    schedule.addSystem("a", &countServer);
    schedule.addSystem("b", &noop);
    std::vector<Schedule::SystemSpec> systems;
    systems.push_back(makeSpec(world, "a", &countClient));

    schedule.replaceSystems(std::move(systems), {});
    schedule.run();

    EXPECT_TRUE(schedule.isBuilt());
    EXPECT_EQ(orderOf(schedule), (std::vector<std::string>{"a", "b"}));
    EXPECT_EQ(world.getResources().get<ServerRuns>()->count, 0);
    EXPECT_EQ(world.getResources().get<ClientRuns>()->count, 1);
}

TEST(ScheduleReplace, AddsAndRemovesInOneStep) {
    World world;
    Schedule schedule{world, RunMode::kStandalone, Phase::kUpdate};
    schedule.addSystem("a", &noop);
    schedule.addSystem("b", &noop);
    std::vector<Schedule::SystemSpec> systems;
    systems.push_back(makeSpec(world, "c", &noop));

    schedule.replaceSystems(std::move(systems), std::vector<std::string>{"a"});

    EXPECT_EQ(orderOf(schedule), (std::vector<std::string>{"b", "c"}));
    EXPECT_FALSE(schedule.contains("a"));
}

TEST(ScheduleReplace, TakesTheConstraintsOfTheNewSystem) {
    World world;
    Schedule schedule{world, RunMode::kStandalone, Phase::kUpdate};
    schedule.addSystem("a", &noop);
    schedule.addSystem("b", &noop).before("a");
    schedule.build();
    EXPECT_EQ(orderOf(schedule), (std::vector<std::string>{"b", "a"}));
    std::vector<Schedule::SystemSpec> systems;
    systems.push_back(makeSpec(world, "b", &noop, {"a"}));

    schedule.replaceSystems(std::move(systems), {});

    EXPECT_EQ(orderOf(schedule), (std::vector<std::string>{"a", "b"}));
}

TEST(ScheduleReplace, LeavesTheScheduleAsItWasWhenTheNewOneCannotBeBuilt) {
    World world;
    world.getResources().insert(ServerRuns{.count = 0});
    world.getResources().insert(BothRuns{.count = 0});
    Schedule schedule{world, RunMode::kStandalone, Phase::kUpdate};
    schedule.addSystem("a", &countServer);
    schedule.addSystem("b", &countBoth).after("a");
    schedule.build();
    std::vector<Schedule::SystemSpec> systems;
    systems.push_back(makeSpec(world, "a", &noop, {"b"}));

    expectReplaceError(schedule, std::move(systems), {}, "form a cycle");

    EXPECT_TRUE(schedule.isBuilt());
    EXPECT_EQ(orderOf(schedule), (std::vector<std::string>{"a", "b"}));
    schedule.run();
    EXPECT_EQ(world.getResources().get<ServerRuns>()->count, 1) << "the old system is back";
    EXPECT_EQ(world.getResources().get<BothRuns>()->count, 1);
}

TEST(ScheduleReplace, RefusesToRemoveASystemOthersAreOrderedAgainst) {
    World world;
    Schedule schedule{world, RunMode::kStandalone, Phase::kUpdate};
    schedule.addSystem("a", &noop);
    schedule.addSystem("b", &noop).after("a");
    schedule.build();

    expectReplaceError(schedule, {}, {"a"}, "which is not a system of phase");

    EXPECT_EQ(orderOf(schedule), (std::vector<std::string>{"a", "b"}));
    EXPECT_TRUE(schedule.contains("a"));
}

TEST(ScheduleReplace, RefusesToRemoveAnUnknownSystem) {
    World world;
    Schedule schedule{world, RunMode::kStandalone, Phase::kUpdate};
    schedule.addSystem("a", &noop);

    expectReplaceError(schedule, {}, {"missing"}, "Cannot remove system 'missing'");

    EXPECT_TRUE(schedule.contains("a"));
}

TEST(ScheduleReplace, RefusesANameGivenTwice) {
    World world;
    Schedule schedule{world, RunMode::kStandalone, Phase::kUpdate};
    schedule.addSystem("a", &noop);
    std::vector<Schedule::SystemSpec> twice;
    twice.push_back(makeSpec(world, "x", &noop));
    twice.push_back(makeSpec(world, "x", &noop));
    std::vector<Schedule::SystemSpec> removedAndPut;
    removedAndPut.push_back(makeSpec(world, "a", &noop));

    expectReplaceError(schedule, std::move(twice), {}, "twice");
    expectReplaceError(schedule, std::move(removedAndPut), {"a"}, "twice, or removed and put");

    EXPECT_EQ(schedule.getOrder().size(), 0U) << "never built: nothing changed";
    EXPECT_TRUE(schedule.contains("a"));
    EXPECT_FALSE(schedule.contains("x"));
}

TEST(ScheduleReplace, BuildsASchedulesThatWasNotBuiltYet) {
    World world;
    Schedule schedule{world, RunMode::kStandalone, Phase::kUpdate};

    std::vector<Schedule::SystemSpec> systems;
    systems.push_back(makeSpec(world, "a", &noop));
    schedule.replaceSystems(std::move(systems), {});

    EXPECT_TRUE(schedule.isBuilt());
    EXPECT_EQ(orderOf(schedule), (std::vector<std::string>{"a"}));
}
