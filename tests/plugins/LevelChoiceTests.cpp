/*
** EPITECH PROJECT, 2026
** aylo
** File description:
** LevelChoiceTests
*/

#include <gtest/gtest.h>

#include <array>
#include <glm/trigonometric.hpp>
#include <limits>

#include "aylo/contract/renderer/view/View3D.hpp"
#include "plugins/mesh/LevelChoice.hpp"

namespace {
using aylo::contract::renderer::Orthographic3D;
using aylo::contract::renderer::Perspective;
using aylo::contract::renderer::View3D;
using aylo::plugins::mesh::chooseLevel;
using aylo::plugins::mesh::sizeInView;
}  // namespace

TEST(LevelChoice, AModelTwiceAsFarIsHalfAsBig) {
    const View3D view{.projection = Perspective{.fieldOfView = glm::radians(90.0F)}};
    EXPECT_NEAR(sizeInView(view, {0.0F, 0.0F, -5.0F}, 10.0F), 1.0F, 1e-5F);  // it fills the view
    EXPECT_NEAR(sizeInView(view, {0.0F, 0.0F, -10.0F}, 10.0F), 0.5F, 1e-5F);
    EXPECT_EQ(sizeInView(view, {0.0F, 0.0F, 0.0F}, 10.0F), std::numeric_limits<float>::infinity());
}

TEST(LevelChoice, AnOrthographicViewHasNoFar) {
    const View3D view{.projection = Orthographic3D{.height = 20.0F}};
    EXPECT_FLOAT_EQ(sizeInView(view, {0.0F, 0.0F, -5.0F}, 10.0F), 0.5F);
    EXPECT_FLOAT_EQ(sizeInView(view, {0.0F, 0.0F, -500.0F}, 10.0F), 0.5F);
}

TEST(LevelChoice, TakesTheLevelOfTheSize) {
    constexpr std::array kSizes{0.5F, 0.2F};
    EXPECT_EQ(chooseLevel(0.9F, kSizes, 2, 0), 0U);
    EXPECT_EQ(chooseLevel(0.5F, kSizes, 2, 0), 0U);
    EXPECT_EQ(chooseLevel(0.4F, kSizes, 2, 0), 1U);
    EXPECT_EQ(chooseLevel(0.1F, kSizes, 2, 0), 2U);
    EXPECT_EQ(chooseLevel(0.0001F, kSizes, 2, 0), 2U);  // the last one, however far
}

TEST(LevelChoice, ASizeAfterTheLastLevelHidesTheModel) {
    constexpr std::array kSizes{0.5F, 0.2F, 0.01F};
    EXPECT_EQ(chooseLevel(0.05F, kSizes, 2, 0), 2U);
    EXPECT_EQ(chooseLevel(0.005F, kSizes, 2, 0), 3U);
    // A model without levels can still be hidden.
    constexpr std::array kHidden{0.02F};
    EXPECT_EQ(chooseLevel(0.03F, kHidden, 0, 0), 0U);
    EXPECT_EQ(chooseLevel(0.01F, kHidden, 0, 0), 1U);
}

TEST(LevelChoice, AMissingSizeIsTheDefault) {
    EXPECT_EQ(chooseLevel(0.31F, {}, 2, 0), 0U);
    EXPECT_EQ(chooseLevel(0.29F, {}, 2, 0), 1U);
    EXPECT_EQ(chooseLevel(0.09F, {}, 2, 0), 2U);
    EXPECT_EQ(chooseLevel(0.0F, {}, 2, 0), 2U);
}

TEST(LevelChoice, GoesBackToMoreDetailOnlyPastTheSize) {
    constexpr std::array kSizes{0.5F};
    EXPECT_EQ(chooseLevel(0.52F, kSizes, 1, 0), 0U);
    EXPECT_EQ(chooseLevel(0.52F, kSizes, 1, 1), 1U);  // it stays: 0.52 is not 10% above 0.5
    EXPECT_EQ(chooseLevel(0.56F, kSizes, 1, 1), 0U);
    EXPECT_EQ(chooseLevel(0.49F, kSizes, 1, 0), 1U);  // less detail is taken at once
}
