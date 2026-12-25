/*
** EPITECH PROJECT, 2026
** aylo
** File description:
** Frustum3DTests
*/

#include <gtest/gtest.h>

#include <array>
#include <cstdint>
#include <glm/ext/matrix_float4x4.hpp>
#include <glm/ext/matrix_transform.hpp>
#include <glm/ext/vector_float2.hpp>
#include <glm/ext/vector_float3.hpp>
#include <glm/ext/vector_float4.hpp>
#include <glm/ext/vector_uint2.hpp>
#include <glm/ext/vector_uint4_sized.hpp>
#include <numbers>
#include <vector>

#include "aylo/contract/renderer/drawing/StaticMesh.hpp"
#include "aylo/contract/renderer/view/CameraView3D.hpp"
#include "aylo/contract/renderer/view/Frustum3D.hpp"
#include "aylo/contract/renderer/view/View3D.hpp"

namespace {
using aylo::contract::renderer::CameraView3D;
using aylo::contract::renderer::computeJointBounds;
using aylo::contract::renderer::Frustum3D;
using aylo::contract::renderer::JointBounds;
using aylo::contract::renderer::Orthographic3D;
using aylo::contract::renderer::Perspective;
using aylo::contract::renderer::placeBounds;
using aylo::contract::renderer::StaticMeshBounds;
using aylo::contract::renderer::StaticMeshDesc;
using aylo::contract::renderer::StaticMeshVertex;
using aylo::contract::renderer::View3D;

constexpr float kTolerance = 1e-4F;

/// @return A cube of 2 units around @p center.
StaticMeshBounds cubeAt(const glm::vec3& center) { return {.min = center - 1.0F, .max = center + 1.0F}; }

/// @return What @p view shows in a square window.
Frustum3D frustumOf(const View3D& view) {
    return Frustum3D{CameraView3D{view, glm::vec2{0.0F}, glm::uvec2{600, 600}}.getViewProjection()};
}

void expectNear(const glm::vec3& actual, const glm::vec3& expected) {
    EXPECT_NEAR(actual.x, expected.x, kTolerance);
    EXPECT_NEAR(actual.y, expected.y, kTolerance);
    EXPECT_NEAR(actual.z, expected.z, kTolerance);
}
}  // namespace

TEST(Frustum3D, SeesWhatIsInFrontOfAPerspectiveCamera) {
    // 90 degrees, so what is seen at a distance d is d above, below, left and right.
    const Frustum3D frustum =
        frustumOf(View3D{.projection = Perspective{
                             .fieldOfView = std::numbers::pi_v<float> / 2.0F, .nearPlane = 0.5F, .farPlane = 100.0F}});
    EXPECT_TRUE(frustum.sees(cubeAt({0.0F, 0.0F, -10.0F})));
    EXPECT_FALSE(frustum.sees(cubeAt({0.0F, 0.0F, 10.0F})));    // behind
    EXPECT_TRUE(frustum.sees(cubeAt({10.5F, 0.0F, -10.0F})));   // across the right edge
    EXPECT_FALSE(frustum.sees(cubeAt({13.0F, 0.0F, -10.0F})));  // past it
    EXPECT_FALSE(frustum.sees(cubeAt({-13.0F, 0.0F, -10.0F})));
    EXPECT_FALSE(frustum.sees(cubeAt({0.0F, 13.0F, -10.0F})));
    EXPECT_FALSE(frustum.sees(cubeAt({0.0F, -13.0F, -10.0F})));
    EXPECT_TRUE(frustum.sees(cubeAt({0.0F, 0.0F, -100.5F})));  // across the far plane
    EXPECT_FALSE(frustum.sees(cubeAt({0.0F, 0.0F, -102.0F})));
    EXPECT_TRUE(frustum.sees({.min = glm::vec3{-500.0F}, .max = glm::vec3{500.0F}}));  // the camera is inside
}

TEST(Frustum3D, SeesWhatIsInTheBoxOfAnOrthographicCamera) {
    const Frustum3D frustum =
        frustumOf(View3D{.position = {5.0F, 0.0F, 0.0F},
                         .projection = Orthographic3D{.height = 10.0F, .nearPlane = 1.0F, .farPlane = 20.0F}});
    EXPECT_TRUE(frustum.sees(cubeAt({5.0F, 0.0F, -10.0F})));
    EXPECT_TRUE(frustum.sees(cubeAt({10.5F, 4.0F, -19.0F})));
    EXPECT_FALSE(frustum.sees(cubeAt({-2.0F, 0.0F, -10.0F})));
    EXPECT_FALSE(frustum.sees(cubeAt({5.0F, 0.0F, 1.0F})));
}

TEST(StaticMeshBounds, ATurnedBoxStillHoldsTheModel) {
    const StaticMeshBounds stick{.min = {0.0F, 0.0F, 0.0F}, .max = {4.0F, 0.0F, 0.0F}};
    const glm::mat4 world = glm::rotate(glm::translate(glm::mat4{1.0F}, {1.0F, 2.0F, 3.0F}),
                                        std::numbers::pi_v<float> / 2.0F, glm::vec3{0.0F, 0.0F, 1.0F});
    const StaticMeshBounds placed = placeBounds(stick, glm::scale(world, glm::vec3{2.0F}));
    expectNear(placed.min, {1.0F, 2.0F, 3.0F});
    expectNear(placed.max, {1.0F, 10.0F, 3.0F});
}

TEST(StaticMeshBounds, ASkinnedModelIsWhereItsJointsAre) {
    // An arm of two vertices, one per joint, and one that no joint moves.
    StaticMeshDesc arm;
    arm.vertices = {StaticMeshVertex{.position = {0.0F, 0.0F, 0.0F}}, StaticMeshVertex{.position = {1.0F, 0.0F, 0.0F}},
                    StaticMeshVertex{.position = {0.0F, -1.0F, 0.0F}}};
    EXPECT_TRUE(computeJointBounds(arm).empty());
    arm.joints = {glm::u16vec4{0}, glm::u16vec4{1, 0, 0, 0}, glm::u16vec4{0}};
    arm.weights = {{1.0F, 0.0F, 0.0F, 0.0F}, {0.5F, 0.5F, 0.0F, 0.0F}, glm::vec4{0.0F}};
    const std::vector<JointBounds> parts = computeJointBounds(arm);
    ASSERT_EQ(parts.size(), 3U);
    EXPECT_EQ(parts.at(2).joint, JointBounds::kNoJoint);

    const std::array joints{glm::mat4{1.0F}, glm::translate(glm::mat4{1.0F}, {0.0F, 8.0F, 0.0F})};
    const StaticMeshBounds posed = placeBounds(parts, joints, glm::translate(glm::mat4{1.0F}, {10.0F, 0.0F, 0.0F}));
    expectNear(posed.min, {10.0F, -1.0F, 0.0F});
    expectNear(posed.max, {11.0F, 8.0F, 0.0F});  // the hand is half way up, inside
    const StaticMeshBounds missing = placeBounds(parts, std::array{glm::mat4{1.0F}}, glm::mat4{1.0F});
    expectNear(missing.max, {1.0F, 0.0F, 0.0F});  // a joint that was not given moves nothing
}
