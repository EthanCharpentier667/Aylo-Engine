/*
** EPITECH PROJECT, 2026
** aylo
** File description:
** MeshDrawOrderTests
*/

#include <gtest/gtest.h>

#include <array>
#include <bit>
#include <cstdint>
#include <glm/ext/vector_float2.hpp>
#include <glm/ext/vector_float3.hpp>
#include <glm/ext/vector_float4.hpp>
#include <glm/ext/vector_uint2.hpp>
#include <span>
#include <vector>
#include <vulkan/vulkan_raii.hpp>

#include "aylo/contract/renderer/drawing/StaticMesh.hpp"
#include "aylo/contract/renderer/view/CameraView3D.hpp"
#include "aylo/contract/renderer/view/Frustum3D.hpp"
#include "aylo/contract/renderer/view/View3D.hpp"
#include "render/vulkan/rendering/MeshDrawOrder.hpp"

namespace {
using aylo::contract::renderer::CameraView3D;
using aylo::contract::renderer::Frustum3D;
using aylo::contract::renderer::StaticMeshBounds;
using aylo::contract::renderer::View3D;
using aylo::render::vulkan::rendering::batchCasters;
using aylo::render::vulkan::rendering::batchPicture;
using aylo::render::vulkan::rendering::MeshBatch;
using aylo::render::vulkan::rendering::MeshBinding;
using aylo::render::vulkan::rendering::MeshDrawKey;
using aylo::render::vulkan::rendering::MeshDrawOrder;
using aylo::render::vulkan::rendering::MeshViewpoint;
using aylo::render::vulkan::rendering::orderMeshDraws;

using Indices = std::vector<std::uint32_t>;

/// @brief The calls of a picture: the draws of all of them, and where each call starts.
struct Calls {
    Indices instances;               ///< The draws, one call after another.
    std::vector<MeshBatch> batches;  ///< The calls.
};

/// @return The calls of a picture of @p draws seen from @p viewpoint.
Calls callsOf(std::span<const MeshDrawKey> draws, const MeshViewpoint& viewpoint = {}) {
    MeshDrawOrder order;
    orderMeshDraws(draws, order);
    Calls calls;
    batchPicture(draws, order, viewpoint, calls.instances, calls.batches);
    return calls;
}

/// @return What a draw of part @p part of the mesh @p mesh binds, plain.
MeshBinding bindingOf(const int& mesh, std::uint32_t part = 0) { return MeshBinding{.mesh = &mesh, .part = part}; }

// Two meshes: only their addresses matter.
constexpr int kTree = 1;
constexpr int kRock = 2;
}  // namespace

TEST(MeshDrawOrder, DrawsTheOpaqueFirstThenTheBlendedBackToFront) {
    const std::array draws{
        MeshDrawKey{.center = {0.0F, 0.0F, -2.0F}, .transparent = true},   // near glass
        MeshDrawKey{.center = {0.0F, 0.0F, -9.0F}, .transparent = false},  // a wall
        MeshDrawKey{.center = {0.0F, 0.0F, -6.0F}, .transparent = true},   // far glass
        MeshDrawKey{.center = {0.0F, 0.0F, -1.0F}, .transparent = false},  // a crate
    };
    EXPECT_EQ(callsOf(draws).instances, (Indices{1, 3, 2, 0}));
}

TEST(MeshDrawOrder, SortsFromAnySide) {
    // Seen from the other side, the two panes of glass swap.
    const std::array draws{MeshDrawKey{.center = {0.0F, 0.0F, -2.0F}, .transparent = true},
                           MeshDrawKey{.center = {0.0F, 0.0F, -6.0F}, .transparent = true}};
    const MeshViewpoint behind{.position = {0.0F, 0.0F, -10.0F}, .forward = {0.0F, 0.0F, 1.0F}};
    EXPECT_EQ(callsOf(draws, behind).instances, (Indices{0, 1}));
    EXPECT_EQ(callsOf(draws, MeshViewpoint{.position = {0.0F, 0.0F, 5.0F}}).instances, (Indices{1, 0}));
}

TEST(MeshDrawOrder, AnOrthographicViewSortsAlongItsForward) {
    // Off to the side, the pane farther along the view is drawn first even if it is nearer to the camera's point.
    const std::array draws{MeshDrawKey{.center = {50.0F, 0.0F, -3.0F}, .transparent = true},
                           MeshDrawKey{.center = {0.0F, 0.0F, -5.0F}, .transparent = true}};
    EXPECT_EQ(callsOf(draws, MeshViewpoint{.perspective = false}).instances, (Indices{1, 0}));
}

TEST(MeshDrawOrder, DrawsOfOneMeshAndMaterialAreOneCall) {
    const vk::DescriptorSet red{std::bit_cast<VkDescriptorSet>(std::uintptr_t{8})};
    MeshBinding redTree = bindingOf(kTree);
    redTree.material = red;
    const std::array draws{
        MeshDrawKey{.binding = bindingOf(kTree, 0)}, MeshDrawKey{.binding = bindingOf(kTree, 1)},
        MeshDrawKey{.binding = bindingOf(kRock)},    MeshDrawKey{.binding = bindingOf(kTree, 0)},
        MeshDrawKey{.binding = bindingOf(kTree, 1)}, MeshDrawKey{.binding = redTree},
    };
    const Calls calls = callsOf(draws);
    EXPECT_EQ(calls.instances, (Indices{0, 3, 1, 4, 2, 5}));
    EXPECT_EQ(
        calls.batches,
        (std::vector<MeshBatch>{
            {.first = 0, .count = 2}, {.first = 2, .count = 2}, {.first = 4, .count = 1}, {.first = 5, .count = 1}}));
}

TEST(MeshDrawOrder, BlendedDrawsAreOneCallOnlyWhenNothingIsBetweenThem) {
    const auto pane = [](float depth, const int& mesh) {
        return MeshDrawKey{.center = {0.0F, 0.0F, -depth}, .transparent = true, .binding = bindingOf(mesh)};
    };
    const std::array draws{pane(1.0F, kTree), pane(2.0F, kRock), pane(3.0F, kTree), pane(4.0F, kTree)};
    const Calls calls = callsOf(draws);
    EXPECT_EQ(calls.instances, (Indices{3, 2, 1, 0}));
    EXPECT_EQ(calls.batches,
              (std::vector<MeshBatch>{{.first = 0, .count = 2}, {.first = 2, .count = 1}, {.first = 3, .count = 1}}));
}

TEST(MeshDrawOrder, TheNextPassesOfTheModelsComeAfterTheModels) {
    // The rock is drawn plain, then outlined; the tree has the rock's outline as its own first pass.
    const MeshBinding plain = bindingOf(kRock);
    const MeshBinding outline = bindingOf(kTree);
    const std::array draws{MeshDrawKey{.binding = plain}, MeshDrawKey{.layer = 1, .binding = outline},
                           MeshDrawKey{.binding = outline}, MeshDrawKey{.layer = 1, .binding = plain}};
    EXPECT_EQ(callsOf(draws).instances, (Indices{0, 2, 3, 1}));
}

TEST(MeshDrawOrder, ABackgroundWithoutTheDepthTestKeepsItsPlace) {
    const std::array draws{
        MeshDrawKey{.binding = bindingOf(kRock)},
        MeshDrawKey{.keepsPlace = true, .binding = bindingOf(kTree)},  // covers what came before
        MeshDrawKey{.binding = bindingOf(kRock)},
    };
    const Calls calls = callsOf(draws);
    EXPECT_EQ(calls.instances, (Indices{0, 1, 2}));
    EXPECT_EQ(calls.batches.size(), 3U);
}

TEST(MeshDrawOrder, TurningAwayFromASceneDropsItsDraws) {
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
        return callsOf(draws, MeshViewpoint{.frustum = Frustum3D{view.getViewProjection()}}).instances;
    };
    EXPECT_EQ(look({0.0F, 0.0F, 0.0F, 1.0F}), (Indices{0, 3, 1}));
    EXPECT_EQ(look({0.0F, 1.0F, 0.0F, 0.0F}), (Indices{2, 3}));           // turned around
    EXPECT_EQ(look({0.7071068F, 0.0F, 0.0F, 0.7071068F}), (Indices{3}));  // looking up
}

TEST(MeshDrawOrder, AShadowMapDrawsTheCastersItCovers) {
    const StaticMeshBounds ahead{.min = {-1.0F, -1.0F, -11.0F}, .max = {1.0F, 1.0F, -9.0F}};
    const StaticMeshBounds behind{.min = {-1.0F, -1.0F, 9.0F}, .max = {1.0F, 1.0F, 11.0F}};
    const std::array draws{
        MeshDrawKey{.box = ahead, .binding = bindingOf(kTree)},
        MeshDrawKey{.box = ahead, .castsShadow = false, .binding = bindingOf(kTree)},
        MeshDrawKey{.box = ahead, .transparent = true, .binding = bindingOf(kTree)},
        MeshDrawKey{.box = behind, .binding = bindingOf(kTree)},
        MeshDrawKey{.box = ahead, .binding = bindingOf(kTree)},
    };
    MeshDrawOrder order;
    orderMeshDraws(draws, order);
    const CameraView3D light{View3D{}, glm::vec2{0.0F}, glm::uvec2{512, 512}};
    Indices instances{7};  // what an earlier picture wrote stays
    std::vector<MeshBatch> batches;
    batchCasters(draws, order, Frustum3D{light.getViewProjection()}, instances, batches);
    EXPECT_EQ(instances, (Indices{7, 0, 4}));
    EXPECT_EQ(batches, (std::vector<MeshBatch>{{.first = 1, .count = 2}}));
}
