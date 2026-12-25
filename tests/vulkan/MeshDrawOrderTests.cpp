/*
** EPITECH PROJECT, 2026
** aylo
** File description:
** MeshDrawOrderTests
*/

#include <gtest/gtest.h>

#include <array>
#include <cstdint>
#include <glm/ext/vector_float2.hpp>
#include <glm/ext/vector_float3.hpp>
#include <glm/ext/vector_float4.hpp>
#include <glm/ext/vector_uint2.hpp>
#include <vector>

#include "aylo/contract/renderer/drawing/StaticMesh.hpp"
#include "aylo/contract/renderer/view/CameraView3D.hpp"
#include "aylo/contract/renderer/view/Frustum3D.hpp"
#include "aylo/contract/renderer/view/View3D.hpp"
#include "render/vulkan/rendering/MeshDrawOrder.hpp"

using aylo::render::vulkan::rendering::MeshDrawKey;
using aylo::render::vulkan::rendering::MeshViewpoint;
using aylo::render::vulkan::rendering::orderMeshDraws;

TEST(MeshDrawOrder, DrawsTheOpaqueFirstThenTheBlendedBackToFront) {
    const std::array draws{
        MeshDrawKey{.center = {0.0F, 0.0F, -2.0F}, .transparent = true},   // near glass
        MeshDrawKey{.center = {0.0F, 0.0F, -9.0F}, .transparent = false},  // a wall
        MeshDrawKey{.center = {0.0F, 0.0F, -6.0F}, .transparent = true},   // far glass
        MeshDrawKey{.center = {0.0F, 0.0F, -1.0F}, .transparent = false},  // a crate
    };
    std::vector<std::uint32_t> order;
    orderMeshDraws(draws, MeshViewpoint{}, order);
    EXPECT_EQ(order, (std::vector<std::uint32_t>{1, 3, 2, 0}));
}

TEST(MeshDrawOrder, SortsFromAnySide) {
    // Seen from the other side, the two panes of glass swap.
    const std::array draws{MeshDrawKey{.center = {0.0F, 0.0F, -2.0F}, .transparent = true},
                           MeshDrawKey{.center = {0.0F, 0.0F, -6.0F}, .transparent = true}};
    std::vector<std::uint32_t> order;
    orderMeshDraws(draws, MeshViewpoint{.position = {0.0F, 0.0F, -10.0F}, .forward = {0.0F, 0.0F, 1.0F}}, order);
    EXPECT_EQ(order, (std::vector<std::uint32_t>{0, 1}));
    orderMeshDraws(draws, MeshViewpoint{.position = {0.0F, 0.0F, 5.0F}}, order);
    EXPECT_EQ(order, (std::vector<std::uint32_t>{1, 0}));
}

TEST(MeshDrawOrder, AnOrthographicViewSortsAlongItsForward) {
    // Off to the side, the pane farther along the view is drawn first even if it is nearer to the camera's point.
    const std::array draws{MeshDrawKey{.center = {50.0F, 0.0F, -3.0F}, .transparent = true},
                           MeshDrawKey{.center = {0.0F, 0.0F, -5.0F}, .transparent = true}};
    std::vector<std::uint32_t> order;
    orderMeshDraws(draws, MeshViewpoint{.perspective = false}, order);
    EXPECT_EQ(order, (std::vector<std::uint32_t>{1, 0}));
}

TEST(MeshDrawOrder, TurningAwayFromASceneDropsItsDraws) {
    using aylo::contract::renderer::CameraView3D;
    using aylo::contract::renderer::Frustum3D;
    using aylo::contract::renderer::StaticMeshBounds;
    using aylo::contract::renderer::View3D;
    const StaticMeshBounds ahead{.min = {-1.0F, -1.0F, -11.0F}, .max = {1.0F, 1.0F, -9.0F}};
    const StaticMeshBounds behind{.min = {-1.0F, -1.0F, 9.0F}, .max = {1.0F, 1.0F, 11.0F}};
    const std::array draws{
        MeshDrawKey{.box = ahead},                       // a crate
        MeshDrawKey{.box = ahead, .transparent = true},  // a window
        MeshDrawKey{.box = behind},                      // a tree
        MeshDrawKey{},                                   // a flag its shader moves: no box
    };
    const auto look = [&draws](const glm::vec4& rotation) {
        const CameraView3D view{View3D{.rotation = rotation}, glm::vec2{0.0F}, glm::uvec2{800, 600}};
        std::vector<std::uint32_t> order;
        orderMeshDraws(draws, MeshViewpoint{.frustum = Frustum3D{view.getViewProjection()}}, order);
        return order;
    };
    EXPECT_EQ(look({0.0F, 0.0F, 0.0F, 1.0F}), (std::vector<std::uint32_t>{0, 3, 1}));
    EXPECT_EQ(look({0.0F, 1.0F, 0.0F, 0.0F}), (std::vector<std::uint32_t>{2, 3}));           // turned around
    EXPECT_EQ(look({0.7071068F, 0.0F, 0.0F, 0.7071068F}), (std::vector<std::uint32_t>{3}));  // looking up
}
