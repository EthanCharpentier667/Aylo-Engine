/*
** EPITECH PROJECT, 2026
** aylo
** File description:
** RateLimitTests
*/

#include <gtest/gtest.h>

#include <chrono>

#include "FakeClock.hpp"
#include "aylo/network/server/RateLimit.hpp"

namespace {
using aylo::network::server::ErrorBudget;
using aylo::network::server::TokenBucket;
using namespace std::chrono_literals;
}  // namespace

TEST(TokenBucket, LetsABurstThroughThenTheRate) {
    aylo::network::tests::FakeClock clock;
    TokenBucket bucket{10.0, 3.0};
    EXPECT_TRUE(bucket.take(clock.now()));
    EXPECT_TRUE(bucket.take(clock.now()));
    EXPECT_TRUE(bucket.take(clock.now()));
    EXPECT_FALSE(bucket.take(clock.now()));  // the burst is spent
    clock.advance(100ms);                    // one token back at 10 a second
    EXPECT_TRUE(bucket.take(clock.now()));
    EXPECT_FALSE(bucket.take(clock.now()));
}

TEST(TokenBucket, NeverHoldsMoreThanItsBurst) {
    aylo::network::tests::FakeClock clock;
    TokenBucket bucket{10.0, 2.0};
    static_cast<void>(bucket.take(clock.now()));
    clock.advance(1h);
    EXPECT_TRUE(bucket.take(clock.now()));
    EXPECT_TRUE(bucket.take(clock.now()));
    EXPECT_FALSE(bucket.take(clock.now()));
}

TEST(ErrorBudget, IsExceededAboveItsLimitWithinTheWindow) {
    aylo::network::tests::FakeClock clock;
    ErrorBudget budget{2, 1000ms};
    EXPECT_FALSE(budget.note(clock.now()));
    EXPECT_FALSE(budget.note(clock.now()));
    EXPECT_TRUE(budget.note(clock.now()));
}

TEST(ErrorBudget, ForgetsTheErrorsOlderThanItsWindow) {
    aylo::network::tests::FakeClock clock;
    ErrorBudget budget{2, 1000ms};
    EXPECT_FALSE(budget.note(clock.now()));
    EXPECT_FALSE(budget.note(clock.now()));
    clock.advance(1000ms);
    EXPECT_EQ(budget.count(clock.now()), 0U);
    EXPECT_FALSE(budget.note(clock.now()));
}
