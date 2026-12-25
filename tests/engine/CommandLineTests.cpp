/*
** EPITECH PROJECT, 2026
** aylo
** File description:
** CommandLineTests
*/

#include <gtest/gtest.h>

#include <cstddef>
#include <limits>
#include <optional>
#include <string>
#include <vector>

#include "aylo/ecs/schedule/RunMode.hpp"
#include "aylo/engine/CommandLine.hpp"
#include "aylo/engine/Exceptions.hpp"

namespace {
using aylo::ecs::RunMode;
using aylo::engine::CommandLine;
using aylo::engine::takeFrameLimit;
using aylo::engine::takeRunMode;
using aylo::engine::exceptions::RuntimeError;

/// @return The flags of @p args.
CommandLine parse(const std::vector<std::string>& args) { return CommandLine::parse(args); }
}  // namespace

TEST(CommandLine, ParsesNothingFromNoArguments) { EXPECT_TRUE(parse({}).flags().empty()); }

TEST(CommandLine, ReadsAFlagAndTheValueAfterIt) {
    const CommandLine commandLine = parse({"--game", "levels/one", "--port", "4243"});

    EXPECT_EQ(commandLine.get("game"), "levels/one");
    EXPECT_EQ(commandLine.get("port"), "4243");
    EXPECT_EQ(commandLine.flags().size(), 2U);
}

TEST(CommandLine, ReadsAValueAfterAnEqualSign) {
    const CommandLine commandLine = parse({"--host=10.0.0.2", "--empty="});

    EXPECT_EQ(commandLine.get("host"), "10.0.0.2");
    EXPECT_EQ(commandLine.get("empty"), "");
}

TEST(CommandLine, GivesTrueToABareFlag) {
    const CommandLine commandLine = parse({"--verbose", "--port", "1", "--fullscreen"});

    EXPECT_EQ(commandLine.get("verbose"), "true");     // followed by another flag
    EXPECT_EQ(commandLine.get("fullscreen"), "true");  // last
}

TEST(CommandLine, TakesANegativeNumberAsAValue) { EXPECT_EQ(parse({"--offset", "-3"}).get("offset"), "-3"); }

TEST(CommandLine, KeepsTheLastValueOfAFlagGivenTwice) {
    EXPECT_EQ(parse({"--port", "1", "--port", "2"}).get("port"), "2");
}

TEST(CommandLine, GivesNothingForAMissingFlag) { EXPECT_FALSE(parse({"--port", "1"}).get("host")); }

TEST(CommandLine, RejectsAnArgumentThatIsNotAFlag) {
    EXPECT_THROW(static_cast<void>(parse({"server"})), RuntimeError);
    EXPECT_THROW(static_cast<void>(parse({"--port", "1", "2"})), RuntimeError);
    EXPECT_THROW(static_cast<void>(parse({"-p", "1"})), RuntimeError);
}

TEST(CommandLine, RejectsAFlagWithoutAName) {
    EXPECT_THROW(static_cast<void>(parse({"--"})), RuntimeError);
    EXPECT_THROW(static_cast<void>(parse({"--=1"})), RuntimeError);
}

TEST(CommandLine, SetsAFlag) {
    CommandLine commandLine = parse({"--port", "1"});

    commandLine.set("port", "2");
    commandLine.set("host", "localhost");
    EXPECT_EQ(commandLine.get("port"), "2");
    EXPECT_EQ(commandLine.get("host"), "localhost");
}

TEST(CommandLine, TurnsBooleansIntoBooleans) {
    EXPECT_EQ(CommandLine::toValue("true"), CommandLine::Value{true});
    EXPECT_EQ(CommandLine::toValue("false"), CommandLine::Value{false});
    EXPECT_EQ(CommandLine::toValue("True"), CommandLine::Value{std::string{"True"}});
}

TEST(CommandLine, TurnsDecimalNumbersIntoNumbers) {
    EXPECT_EQ(CommandLine::toValue("4242"), CommandLine::Value{4242.0});
    EXPECT_EQ(CommandLine::toValue("-3"), CommandLine::Value{-3.0});
    EXPECT_EQ(CommandLine::toValue("+0.5"), CommandLine::Value{0.5});
    EXPECT_EQ(CommandLine::toValue(".5"), CommandLine::Value{0.5});
    EXPECT_EQ(CommandLine::toValue("2."), CommandLine::Value{2.0});
    EXPECT_EQ(CommandLine::toValue("1e3"), CommandLine::Value{1000.0});
    EXPECT_EQ(CommandLine::toValue("1.5E-1"), CommandLine::Value{0.15});
}

TEST(CommandLine, KeepsEverythingElseAsAString) {
    for (const std::string text :
         {"", "localhost", "10.0.0.2", "1e", "-", ".", "+", "inf", "nan", "0x10", "12abc", " 1", "1 "}) {
        EXPECT_EQ(CommandLine::toValue(text), CommandLine::Value{text}) << text;
    }
}

TEST(FrameLimit, IsAbsentWithoutTheFlag) {
    std::vector<std::string> args{"my_game", "--port", "1"};

    EXPECT_FALSE(takeFrameLimit(args));
    EXPECT_EQ(args, (std::vector<std::string>{"my_game", "--port", "1"}));
}

TEST(FrameLimit, TakesTheFlagAndItsValueOnly) {
    std::vector<std::string> args{"--server", "--ticks", "600", "my_game", "--port", "1"};

    EXPECT_EQ(takeFrameLimit(args), std::optional<std::size_t>{600});
    EXPECT_EQ(args, (std::vector<std::string>{"--server", "my_game", "--port", "1"}));
}

TEST(FrameLimit, AcceptsZeroAndTheLargestCount) {
    std::vector<std::string> zero{"--ticks", "0"};
    std::vector<std::string> largest{"--ticks", std::to_string(std::numeric_limits<std::size_t>::max())};

    EXPECT_EQ(takeFrameLimit(zero), std::optional<std::size_t>{0});
    EXPECT_EQ(takeFrameLimit(largest), std::optional<std::size_t>{std::numeric_limits<std::size_t>::max()});
}

TEST(FrameLimit, RejectsACountThatDoesNotFitASize) {
    std::vector<std::string> args{"--ticks", "999999999999999999999999999999"};

    EXPECT_THROW(static_cast<void>(takeFrameLimit(args)), RuntimeError);
}

TEST(FrameLimit, RejectsAMissingOrInvalidValue) {
    for (const std::vector<std::string>& bad : std::vector<std::vector<std::string>>{{"--ticks"},
                                                                                     {"--ticks", "abc"},
                                                                                     {"--ticks", "-1"},
                                                                                     {"--ticks", "+1"},
                                                                                     {"--ticks", "12x"},
                                                                                     {"--ticks", ""},
                                                                                     {"--ticks", " 1"},
                                                                                     {"--ticks", "--server"},
                                                                                     {"--ticks", "1.5"}}) {
        std::vector<std::string> args = bad;

        EXPECT_THROW(static_cast<void>(takeFrameLimit(args)), RuntimeError) << bad.back();
    }
}

TEST(FrameLimit, RejectsTheFlagGivenTwice) {
    for (const std::vector<std::string>& bad :
         std::vector<std::vector<std::string>>{{"--server", "--ticks", "2", "--ticks", "4", "my_game"},
                                               {"--ticks", "2", "my_game", "--ticks", "4"},
                                               {"--ticks", "2", "--ticks", "2"}}) {
        std::vector<std::string> args = bad;

        EXPECT_THROW(static_cast<void>(takeFrameLimit(args)), RuntimeError);
    }
}

TEST(RunModeFlags, RunAClientWithoutAny) {
    std::vector<std::string> args{"my_game", "--port", "1"};

    EXPECT_EQ(takeRunMode(args), RunMode::kClient);
    EXPECT_EQ(args, (std::vector<std::string>{"my_game", "--port", "1"}));
}

TEST(RunModeFlags, AreTakenOutWhereverTheyAre) {
    std::vector<std::string> server{"--server", "my_game", "--port", "1"};
    std::vector<std::string> standalone{"my_game", "--port", "1", "--standalone"};

    EXPECT_EQ(takeRunMode(server), RunMode::kServer);
    EXPECT_EQ(takeRunMode(standalone), RunMode::kStandalone);
    EXPECT_EQ(server, (std::vector<std::string>{"my_game", "--port", "1"}));
    EXPECT_EQ(standalone, (std::vector<std::string>{"my_game", "--port", "1"}));
}

TEST(RunModeFlags, WinOverTheDefaultOfTheProgram) {
    std::vector<std::string> none{"my_game"};
    std::vector<std::string> server{"--server"};

    EXPECT_EQ(takeRunMode(none, RunMode::kStandalone), RunMode::kStandalone);
    EXPECT_EQ(takeRunMode(server, RunMode::kStandalone), RunMode::kServer);
}

TEST(RunModeFlags, CannotBeGivenTogether) {
    std::vector<std::string> args{"--server", "--standalone", "my_game"};

    EXPECT_THROW(static_cast<void>(takeRunMode(args)), RuntimeError);
}
