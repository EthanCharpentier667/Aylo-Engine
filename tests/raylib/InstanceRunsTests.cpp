/*
** EPITECH PROJECT, 2026
** aylo
** File description:
** InstanceRunsTests
*/

#include <gtest/gtest.h>

#include <array>
#include <glm/ext/matrix_float4x4.hpp>
#include <span>

#include "aylo/contract/renderer/drawing/Color.hpp"
#include "aylo/contract/renderer/drawing/StaticMesh.hpp"
#include "backend/raylib/renderer/draw/InstanceRuns.hpp"

using aylo::backend::raylib::renderer::draw::instanceRunOf;
using aylo::contract::renderer::Color;
using aylo::contract::renderer::StaticMeshDraw;
using aylo::contract::renderer::StaticMeshId;

namespace {
constexpr StaticMeshId kTree{.index = 0, .generation = 1};
constexpr StaticMeshId kRock{.index = 1, .generation = 1};
}  // namespace

TEST(RaylibInstances, ModelsOfOneMeshAndColourThatFollowEachOtherAreOneCall) {
    const std::array draws{StaticMeshDraw{.mesh = kTree}, StaticMeshDraw{.mesh = kTree}, StaticMeshDraw{.mesh = kRock},
                           StaticMeshDraw{.mesh = kTree}};
    const std::span<const StaticMeshDraw> all{draws};
    EXPECT_EQ(instanceRunOf(all), 2U);
    EXPECT_EQ(instanceRunOf(all.subspan(2)), 1U);
    EXPECT_EQ(instanceRunOf(all.subspan(3)), 1U);
    EXPECT_EQ(instanceRunOf({}), 0U);
}

TEST(RaylibInstances, ATintedOrPosedModelIsACallOfItsOwn) {
    const std::array joints{glm::mat4{1.0F}};
    const std::array tinted{StaticMeshDraw{.mesh = kTree},
                            StaticMeshDraw{.mesh = kTree, .color = Color{1.0F, 0.0F, 0.0F, 1.0F}}};
    EXPECT_EQ(instanceRunOf(tinted), 1U);
    const std::array posed{StaticMeshDraw{.mesh = kTree, .joints = joints}, StaticMeshDraw{.mesh = kTree}};
    EXPECT_EQ(instanceRunOf(posed), 1U);
    const std::array thenPosed{StaticMeshDraw{.mesh = kTree}, StaticMeshDraw{.mesh = kTree, .joints = joints}};
    EXPECT_EQ(instanceRunOf(thenPosed), 1U);
}
