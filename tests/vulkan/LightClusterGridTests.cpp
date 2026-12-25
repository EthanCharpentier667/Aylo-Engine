/*
** EPITECH PROJECT, 2026
** aylo
** File description:
** LightClusterGridTests
*/

#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <glm/ext/vector_float4.hpp>

#include "aylo/contract/renderer/view/View3D.hpp"
#include "render/vulkan/rendering/FrameUniforms.hpp"
#include "render/vulkan/rendering/LightClusterGrid.hpp"

using aylo::contract::renderer::Orthographic3D;
using aylo::contract::renderer::Perspective;
using aylo::contract::renderer::Projection3D;
using aylo::render::vulkan::rendering::FrameUniforms;
using aylo::render::vulkan::rendering::kLightClusterCount;
using aylo::render::vulkan::rendering::kLightClusterGrid;
using aylo::render::vulkan::rendering::kLightClusterWords;
using aylo::render::vulkan::rendering::setLightClusters;

namespace {
/// @return The uniforms of picture @p picture seen through @p projection.
FrameUniforms clustersOf(const Projection3D& projection, std::uint32_t picture = 0) {
    FrameUniforms uniforms;
    setLightClusters(uniforms, projection, picture);
    return uniforms;
}

/// @return The slice of a point @p depth in front of a perspective camera, as ayloLightClusterOf() of lighting.glsl
/// finds it.
std::uint32_t perspectiveSlice(const glm::vec4& clusterDepth, float depth) {
    const float slice = std::log(depth / clusterDepth.y) * clusterDepth.z;
    return static_cast<std::uint32_t>(std::clamp(slice, 0.0F, static_cast<float>(kLightClusterGrid.z) - 1.0F));
}
}  // namespace

TEST(LightClusterGrid, EachPictureOfAFrameHasItsOwn) {
    const FrameUniforms scene = clustersOf(Perspective{});
    const FrameUniforms preview = clustersOf(Perspective{}, 1);
    EXPECT_EQ(scene.clusterGrid.x, kLightClusterGrid.x);
    EXPECT_EQ(scene.clusterGrid.y, kLightClusterGrid.y);
    EXPECT_EQ(scene.clusterGrid.z, kLightClusterGrid.z);
    EXPECT_EQ(scene.clusterGrid.w, 0U);
    EXPECT_EQ(preview.clusterGrid.w, kLightClusterCount * kLightClusterWords);
}

TEST(LightClusterGrid, APerspectivesSlicesGoFromItsNearToItsFarPlaneAndGetDeeper) {
    const glm::vec4 depth = clustersOf(Perspective{.nearPlane = 0.5F, .farPlane = 100.0F}).clusterDepth;
    EXPECT_FLOAT_EQ(depth.x, 0.5F);
    EXPECT_FLOAT_EQ(depth.w, 100.0F);
    EXPECT_EQ(perspectiveSlice(depth, 0.5F), 0U);
    EXPECT_EQ(perspectiveSlice(depth, 99.9F), kLightClusterGrid.z - 1);
    // Half of the slices for the first tenth of the distance and less: what is near is cut finer.
    EXPECT_GT(perspectiveSlice(depth, 10.0F), kLightClusterGrid.z / 2);
}

TEST(LightClusterGrid, ANearPlaneCloseToTheCameraDoesNotTakeTheSlices) {
    const glm::vec4 depth = clustersOf(Perspective{.nearPlane = 0.001F, .farPlane = 1000.0F}).clusterDepth;
    EXPECT_FLOAT_EQ(depth.x, 0.001F);
    EXPECT_FLOAT_EQ(depth.y, 0.5F);
    EXPECT_EQ(perspectiveSlice(depth, 0.4F), 0U);
    EXPECT_EQ(perspectiveSlice(depth, 999.0F), kLightClusterGrid.z - 1);
}

TEST(LightClusterGrid, AnOrthographicProjectionsSlicesAreAllAsDeep) {
    const glm::vec4 depth = clustersOf(Orthographic3D{.nearPlane = 2.0F, .farPlane = 50.0F}).clusterDepth;
    EXPECT_FLOAT_EQ(depth.y, 2.0F);
    EXPECT_FLOAT_EQ(depth.z, static_cast<float>(kLightClusterGrid.z) / 48.0F);
}

TEST(LightClusterGrid, PlanesThatMakeNoSenseGiveFiniteSlices) {
    for (const Projection3D& projection : {Projection3D{Perspective{.nearPlane = 0.0F, .farPlane = 0.0F}},
                                           Projection3D{Orthographic3D{.nearPlane = 1.0F, .farPlane = 1.0F}}}) {
        const glm::vec4 depth = clustersOf(projection).clusterDepth;
        EXPECT_TRUE(std::isfinite(depth.y));
        EXPECT_TRUE(std::isfinite(depth.z));
        EXPECT_GT(depth.z, 0.0F);
    }
}
