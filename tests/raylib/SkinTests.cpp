/*
** EPITECH PROJECT, 2026
** aylo
** File description:
** SkinTests
*/

#include <gtest/gtest.h>

#include <cstddef>
#include <cstdint>
#include <glm/ext/matrix_float4x4.hpp>
#include <glm/ext/matrix_transform.hpp>
#include <glm/ext/vector_float3.hpp>
#include <glm/ext/vector_float4.hpp>
#include <glm/ext/vector_uint4_sized.hpp>
#include <optional>
#include <stdexcept>
#include <vector>

#include "aylo/contract/renderer/drawing/StaticMesh.hpp"
#include "backend/raylib/renderer/draw/Skin.hpp"

namespace {
namespace cr = aylo::contract::renderer;
namespace draw = aylo::backend::raylib::renderer::draw;

/// @return Two triangles over four vertices, the last two skinned to joint 1, the first two to joint 0.
cr::StaticMeshDesc skinnedQuad() {
    cr::StaticMeshDesc desc;
    desc.vertices.resize(4);
    desc.indices = {0, 1, 2, 2, 1, 3};
    desc.joints = {glm::u16vec4{0, 0, 0, 0}, glm::u16vec4{0, 0, 0, 0}, glm::u16vec4{1, 0, 0, 0},
                   glm::u16vec4{1, 2, 0, 0}};
    desc.weights = {glm::vec4{1, 0, 0, 0}, glm::vec4{1, 0, 0, 0}, glm::vec4{1, 0, 0, 0}, glm::vec4{0.75F, 0.25F, 0, 0}};
    return desc;
}
}  // namespace

TEST(RaylibSkin, GivesEachCornerTheSkinOfItsVertex) {
    const cr::StaticMeshDesc desc = skinnedQuad();
    const cr::StaticMeshPart part{.indexOffset = 3, .indexCount = 3};

    const std::optional<draw::SkinAttributes> skin = draw::skinAttributesOf(desc, part, 3);

    ASSERT_TRUE(skin.has_value());
    // Corners 3, 4, 5 are vertices 2, 1, 3.
    EXPECT_EQ(skin->joints, (std::vector<float>{1, 0, 0, 0, 0, 0, 0, 0, 1, 2, 0, 0}));
    EXPECT_EQ(skin->weights, (std::vector<float>{1, 0, 0, 0, 1, 0, 0, 0, 0.75F, 0.25F, 0, 0}));
}

TEST(RaylibSkin, GivesNoSkinToARigidMesh) {
    cr::StaticMeshDesc desc = skinnedQuad();
    desc.joints.clear();
    desc.weights.clear();

    EXPECT_FALSE(draw::skinAttributesOf(desc, cr::StaticMeshPart{.indexOffset = 0, .indexCount = 6}, 6).has_value());
}

TEST(RaylibSkin, SendsTheColumnsOfEachJoint) {
    const glm::mat4 moved = glm::translate(glm::mat4{1.0F}, glm::vec3{1, 2, 3});
    const std::vector<glm::mat4> joints{glm::mat4{1.0F}, moved};

    const std::vector<glm::vec4> columns = draw::jointColumnsOf(joints);

    ASSERT_EQ(columns.size(), 8U);
    EXPECT_EQ(columns.at(0), glm::vec4(1, 0, 0, 0));
    EXPECT_EQ(columns.at(7), glm::vec4(1, 2, 3, 1));  // the translation is the last column
}

TEST(RaylibSkin, SendsNoMoreThanTheShaderHolds) {
    const std::vector<glm::mat4> joints(draw::kMaxSkinJoints + 5, glm::mat4{1.0F});

    EXPECT_EQ(draw::jointColumnsOf(joints).size(), draw::kMaxSkinJoints * 4);
}

TEST(RaylibSkin, RefusesASkinThatIsNotOnePerVertex) {
    cr::StaticMeshDesc desc = skinnedQuad();
    EXPECT_NO_THROW(draw::validateMesh(desc));

    desc.weights.pop_back();
    EXPECT_THROW(draw::validateMesh(desc), std::invalid_argument);

    desc.weights.clear();
    EXPECT_THROW(draw::validateMesh(desc), std::invalid_argument);  // joints without weights
}

TEST(RaylibSkin, RefusesAnIndexOutOfTheVertices) {
    cr::StaticMeshDesc desc = skinnedQuad();
    desc.indices.push_back(static_cast<std::uint32_t>(desc.vertices.size()));

    EXPECT_THROW(draw::validateMesh(desc), std::invalid_argument);
}
