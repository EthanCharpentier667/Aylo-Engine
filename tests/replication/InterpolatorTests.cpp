/*
** EPITECH PROJECT, 2026
** aylo
** File description:
** InterpolatorTests
*/

#include <gtest/gtest.h>

#include <cstddef>
#include <cstdint>
#include <cstring>
#include <optional>
#include <span>
#include <vector>

#include "aylo/ecs/type/Field.hpp"
#include "aylo/ecs/type/TypeInfo.hpp"
#include "aylo/replication/client/Interpolator.hpp"

namespace {
using aylo::ecs::FieldType;
using aylo::replication::client::Interpolator;

/// @brief A component of a vec2 position, an f64 and an i32 that is not blended.
struct Body {
    float x{0.F};
    float y{0.F};
    double heat{0.0};
    std::int32_t frame{0};
};

constexpr std::uint64_t kKey = 7;

aylo::ecs::TypeInfo bodyType() {
    aylo::ecs::TypeInfo type;
    type.name = "test.Body";
    type.size = sizeof(Body);
    type.alignment = alignof(Body);
    type.fields = {
        {.name = "position", .type = FieldType::kVec2, .offset = offsetof(Body, x)},
        {.name = "heat", .type = FieldType::kF64, .offset = offsetof(Body, heat)},
        {.name = "frame", .type = FieldType::kI32, .offset = offsetof(Body, frame)},
    };
    return type;
}

std::vector<std::byte> bytesOf(const Body& body) {
    std::vector<std::byte> bytes(sizeof(Body));
    std::memcpy(bytes.data(), &body, sizeof(Body));
    return bytes;
}

Body bodyOf(const std::optional<std::vector<std::byte>>& bytes) {
    Body body;
    EXPECT_TRUE(bytes.has_value());
    if (bytes && bytes->size() == sizeof(Body)) {
        std::memcpy(&body, bytes->data(), sizeof(Body));
    }
    return body;
}

/// @brief 60 ticks a second, a snapshot every 6 ticks (10 Hz): the delay is two snapshots, 12 ticks.
class InterpolatorTest : public ::testing::Test {
  protected:
    void SetUp() override { interpolator.setRates(60, 10); }

    /// @brief A snapshot of @p tick gives the body @p body.
    void receive(const std::uint32_t tick, const Body& body, const std::uint32_t heldSince = 0) {
        interpolator.record(kKey, tick, bytesOf(body), heldSince);
        interpolator.noteSnapshot(tick);
    }

    /// @return The body at the display tick.
    Body shown() { return bodyOf(interpolator.sample(kKey, bodyType())); }

    Interpolator interpolator;
};
}  // namespace

TEST_F(InterpolatorTest, RunsTwoSnapshotsBehind) {
    EXPECT_DOUBLE_EQ(interpolator.delayTicks(), 12.0);
    interpolator.setRates(60, 60);  // a snapshot every tick: two ticks, no floor
    EXPECT_DOUBLE_EQ(interpolator.delayTicks(), 2.0);
}

TEST_F(InterpolatorTest, SnapshotsArrivingEvenlyAddNoDelay) {
    for (std::uint32_t tick = 100; tick <= 160; tick += 6) {
        interpolator.noteArrival(tick, 5.0 + (static_cast<double>(tick) / 60.0));  // each exactly on time
    }
    EXPECT_NEAR(interpolator.delayTicks(), 12.0, 1e-6);
}

TEST_F(InterpolatorTest, TheJitterLengthensTheDelay) {
    interpolator.noteArrival(100, 100.0 / 60.0);
    interpolator.noteArrival(106, (106.0 + 3.0) / 60.0);  // three ticks later than the first
    interpolator.noteArrival(112, 112.0 / 60.0);
    EXPECT_NEAR(interpolator.delayTicks(), 15.0, 1e-6);
}

TEST_F(InterpolatorTest, TheJitterNeverMakesTheDelayLongerThanTheMaximum) {
    interpolator.noteArrival(100, 100.0 / 60.0);
    interpolator.noteArrival(106, (106.0 / 60.0) + 2.0);  // two seconds late
    EXPECT_NEAR(interpolator.delayTicks(), Interpolator::kMaxDelaySeconds * 60.0, 1e-6);
}

TEST_F(InterpolatorTest, AnOldLateArrivalIsForgotten) {
    std::uint32_t tick = 100;
    interpolator.noteArrival(tick, (static_cast<double>(tick) + 6.0) / 60.0);  // six ticks late, once
    for (std::size_t count = 0; count < Interpolator::kJitterWindow; ++count) {
        tick += 6;
        interpolator.noteArrival(tick, static_cast<double>(tick) / 60.0);
    }
    EXPECT_NEAR(interpolator.delayTicks(), 12.0, 1e-6);
}

TEST_F(InterpolatorTest, ShowsNothingBeforeTheFirstSnapshot) {
    interpolator.advance(1.0);
    EXPECT_FALSE(interpolator.displayTick().has_value());
    EXPECT_FALSE(interpolator.sample(kKey, bodyType()).has_value());
}

TEST_F(InterpolatorTest, BlendsHalfwayBetweenTwoSnapshots) {
    receive(100, {.x = 0.F, .y = 10.F, .heat = 1.0, .frame = 1});
    receive(106, {.x = 6.F, .y = 22.F, .heat = 3.0, .frame = 2});
    receive(112, {.x = 6.F, .y = 22.F, .heat = 3.0, .frame = 2});
    interpolator.advance(0.0);         // starts at 112 - 12 = 100
    interpolator.noteSnapshot(115);    // time goes on on the server too: the display keeps its pace
    interpolator.advance(3.0 / 60.0);  // 103: halfway from 100 to 106

    ASSERT_TRUE(interpolator.displayTick().has_value());
    EXPECT_NEAR(*interpolator.displayTick(), 103.0, 1e-9);
    const Body body = shown();
    EXPECT_FLOAT_EQ(body.x, 3.F);
    EXPECT_FLOAT_EQ(body.y, 16.F);
    EXPECT_DOUBLE_EQ(body.heat, 2.0);
    EXPECT_EQ(body.frame, 1);  // not blended: the older snapshot's
}

TEST_F(InterpolatorTest, HoldsTheLastValueAndNeverGuessesAhead) {
    receive(100, {.x = 5.F});
    interpolator.advance(0.0);
    for (int frame = 0; frame < 100; ++frame) {
        interpolator.advance(1.0 / 60.0);
    }
    EXPECT_FLOAT_EQ(shown().x, 5.F);
}

TEST_F(InterpolatorTest, ShowsTheFirstValueUntilTheDisplayReachesIt) {
    receive(100, {.x = 1.F});
    interpolator.advance(0.0);  // the display is at 88
    EXPECT_FLOAT_EQ(shown().x, 1.F);
}

TEST_F(InterpolatorTest, AStillValueIsHeldUntilTheSnapshotBeforeItMoves) {
    // Unchanged values are not sent again: the client knows the body stood still until 106, the last snapshot it
    // applied whole before 112, so the move is between 106 and 112, not from 100.
    receive(100, {.x = 0.F});
    interpolator.noteSnapshot(106);
    receive(112, {.x = 12.F}, 106);
    receive(118, {.x = 12.F}, 112);
    interpolator.advance(0.0);  // 118 - 12 = 106
    EXPECT_FLOAT_EQ(shown().x, 0.F);
    interpolator.noteSnapshot(121);
    interpolator.advance(3.0 / 60.0);  // 109
    EXPECT_FLOAT_EQ(shown().x, 6.F);
}

TEST_F(InterpolatorTest, ArrivalJitterDoesNotChangeTheMotion) {
    // The same snapshots, received in another rhythm: the ticks space the values, so the display is the same.
    Interpolator late;
    late.setRates(60, 10);
    for (const std::uint32_t tick : {100U, 106U, 112U}) {
        receive(tick, {.x = static_cast<float>(tick)});
    }
    late.record(kKey, 100, bytesOf({.x = 100.F}), 0);
    late.record(kKey, 112, bytesOf({.x = 112.F}), 0);  // 106 came late
    late.record(kKey, 106, bytesOf({.x = 106.F}), 0);  // and is older than what is known: ignored
    late.noteSnapshot(112);
    interpolator.advance(0.0);
    late.advance(0.0);
    interpolator.advance(2.0 / 60.0);
    late.advance(2.0 / 60.0);
    EXPECT_FLOAT_EQ(bodyOf(late.sample(kKey, bodyType())).x, shown().x);
}

TEST_F(InterpolatorTest, CatchesUpGentlyWhenItDrifts) {
    receive(100, {});
    interpolator.advance(0.0);  // 88
    receive(106, {});           // the target moves 6 ticks ahead
    interpolator.advance(1.0 / 60.0);
    // One tick of time, at most 10 % faster: 1.1 ticks, not the 7 of a jump.
    EXPECT_NEAR(*interpolator.displayTick(), 89.1, 1e-9);
}

TEST_F(InterpolatorTest, JumpsWhenFarOff) {
    receive(100, {});
    interpolator.advance(0.0);  // 88
    receive(400, {});           // after a long loss
    interpolator.advance(1.0 / 60.0);
    EXPECT_NEAR(*interpolator.displayTick(), 388.0, 1e-9);
}

TEST_F(InterpolatorTest, ForgetsAComponent) {
    receive(100, {.x = 1.F});
    interpolator.advance(0.0);
    interpolator.forget(kKey);
    EXPECT_FALSE(interpolator.sample(kKey, bodyType()).has_value());
    EXPECT_TRUE(interpolator.keys().empty());
}

TEST_F(InterpolatorTest, PruningKeepsTheValueTheBlendStartsFrom) {
    for (std::uint32_t tick = 100; tick <= 160; tick += 6) {
        receive(tick, {.x = static_cast<float>(tick)});
    }
    interpolator.advance(0.0);  // 160 - 12 = 148
    const Body before = shown();
    interpolator.prune();
    EXPECT_FLOAT_EQ(shown().x, before.x);
}
