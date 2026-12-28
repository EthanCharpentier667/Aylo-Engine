/*
** EPITECH PROJECT, 2026
** aylo
** File description:
** ArgumentsTests
*/

#include <gtest/gtest.h>

#include <string>
#include <vector>

#include "core/system/Arguments.hpp"

#ifndef _WIN32  // where they are the test program's own
TEST(Arguments, AreThoseOfTheProgramWithoutItsName) {
    std::string program{"aylo-init"};
    std::string name{"Épée"};
    std::vector<char*> argv{program.data(), name.data()};
    EXPECT_EQ(aylo::core::system::getArguments(argv), (std::vector<std::string>{"Épée"}));
}
#endif

TEST(Arguments, AreNoneWithoutAProgramName) {
#ifndef _WIN32
    EXPECT_TRUE(aylo::core::system::getArguments({}).empty());
#else
    EXPECT_NO_THROW(static_cast<void>(aylo::core::system::getArguments({})));
#endif
}
