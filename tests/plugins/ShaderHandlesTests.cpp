/*
** EPITECH PROJECT, 2026
** aylo
** File description:
** ShaderHandlesTests
*/

#include <gtest/gtest.h>

#include <cstring>
#include <filesystem>
#include <format>
#include <fstream>
#include <glm/ext/vector_float4.hpp>
#include <memory>
#include <random>
#include <string>
#include <string_view>
#include <system_error>

#include "FakeBackend.hpp"
#include "TestImages.hpp"
#include "aylo/contract/renderer/shaders/CompiledShader.hpp"
#include "aylo/ecs/resource/ResourceTraits.hpp"
#include "core/asset/AssetId.hpp"
#include "plugins/graphics/TextureAssets.hpp"
#include "plugins/shader/Material.hpp"
#include "plugins/shader/MaterialAssets.hpp"
#include "plugins/shader/ShaderAssets.hpp"
#include "plugins/shader/ShaderHandles.hpp"

using aylo::core::asset::AssetId;
using aylo::plugins::shader::Material;
using aylo::plugins::shader::ShaderHandles;

static_assert(aylo::ecs::Resource<ShaderHandles>);

namespace {
/// @brief A shader with a material value, a texture and an instance value.
constexpr std::string_view kShader =
    "uniform vec4 tint = vec4(1.0);\n"
    "uniform sampler2D noise;\n"
    "instance uniform float flash = 0.5;\n"
    "void fragment() { COLOR = mix(COLOR * tint, texture(noise, UV), flash); }\n";

/// @brief The asset resources, a fake renderer that supports shaders, and the handles under test.
class ShaderHandlesTest : public ::testing::Test {
  protected:
    void SetUp() override { _state->shaders = true; }

    /// @brief Runs ShaderHandles::update(), as the ShaderPlugin does each frame.
    void update() { _handles.update(_shaders, _materials, _textures, _renderer); }

    std::shared_ptr<aylo::test::plugins::FakeBackendState> _state{
        std::make_shared<aylo::test::plugins::FakeBackendState>()};  ///< Drives the fake renderer.
    aylo::test::plugins::FakeRenderer _renderer{_state};             ///< Records the calls.
    aylo::plugins::shader::ShaderAssets _shaders;                    ///< The game's shaders.
    aylo::plugins::shader::MaterialAssets _materials;                ///< The game's materials.
    aylo::plugins::graphics::TextureAssets _textures;                ///< The game's textures.
    ShaderHandles _handles;                                          ///< Under test.
};

/// @brief ShaderHandlesTest with a shader file of its own, to reload.
class ShaderReloadTest : public ShaderHandlesTest {
  protected:
    void SetUp() override {
        ShaderHandlesTest::SetUp();
        write(kShader);
    }
    void TearDown() override {
        std::error_code error;
        std::filesystem::remove(_file, error);
    }

    /// @brief Replaces the text of the file.
    void write(const std::string_view text) const { std::ofstream{_file, std::ios::binary} << text; }

    std::filesystem::path _file{std::filesystem::temp_directory_path() /
                                std::format("aylo_shader_handles_{:08x}.glsl", std::random_device{}())};
};
}  // namespace

TEST_F(ShaderHandlesTest, CreatesTheShadersAndTheirMaterials) {
    const AssetId shader = _shaders.add("glow", kShader);
    const AssetId material =
        _materials.add("red", Material{.shader = shader}.set("tint", glm::vec4{1.0F, 0.0F, 0.0F, 1.0F}));
    update();
    ASSERT_EQ(_state->createdShaders.size(), 1U);
    ASSERT_EQ(_state->createdMaterials.size(), 1U);
    EXPECT_TRUE(_handles.hasShader(shader));
    EXPECT_EQ(_state->createdMaterials[0].values.size(), _shaders.get(shader)->materialSize);
    const ShaderHandles::Material* created = _handles.getMaterial(material);
    ASSERT_NE(created, nullptr);
    EXPECT_NE(created->material, aylo::contract::renderer::MaterialId{});
    EXPECT_FLOAT_EQ(created->instanceDefaults[0].x, 0.5F);
}

TEST_F(ShaderHandlesTest, CreatesNothingWithoutShaderSupport) {
    _state->shaders = false;
    const AssetId shader = _shaders.add("glow", kShader);
    const AssetId material = _materials.add("red", Material{.shader = shader});
    update();
    EXPECT_TRUE(_state->createdShaders.empty());
    EXPECT_EQ(_handles.getMaterial(material), nullptr);
    EXPECT_TRUE(_shaders.takeAdded().empty());
    EXPECT_TRUE(_materials.takeChanged().empty());
}

TEST_F(ShaderHandlesTest, AMaterialWaitsForItsShader) {
    const AssetId material = _materials.add("red", Material{.shader = AssetId::fromPath("glow")});
    update();
    EXPECT_EQ(_handles.getMaterial(material), nullptr);
    static_cast<void>(_shaders.add("glow", kShader));
    update();
    EXPECT_NE(_handles.getMaterial(material), nullptr);
}

TEST_F(ShaderHandlesTest, AMaterialWaitsForItsTextures) {
    const AssetId noise = _textures.load("noise.png", aylo::test::plugins::twoPixelPng());
    const AssetId material =
        _materials.add("red", Material{.shader = _shaders.add("glow", kShader)}.setTexture("noise", noise));
    update();
    EXPECT_EQ(_handles.getMaterial(material), nullptr);
    aylo::plugins::graphics::updateTextures(_textures, _renderer);
    update();
    ASSERT_EQ(_state->createdMaterials.size(), 1U);
    EXPECT_EQ(_state->createdMaterials[0].textures[0], *_textures.getTexture(noise));
}

TEST_F(ShaderHandlesTest, UpdatesAChangedMaterial) {
    const AssetId material = _materials.add("red", Material{.shader = _shaders.add("glow", kShader)});
    update();
    ASSERT_TRUE(_materials.setValue(material, "tint", glm::vec4{0.5F}));
    update();
    EXPECT_EQ(_state->createdMaterials.size(), 1U);
    EXPECT_EQ(_state->updatedMaterials.size(), 1U);
}

TEST_F(ShaderHandlesTest, LeavesOutWhatTheShaderDoesNotDeclareAndSaysItOnce) {
    const AssetId material =
        _materials.add("red", Material{.shader = _shaders.add("glow", kShader)}.set("missing", 1.0F));
    testing::internal::CaptureStderr();
    update();
    EXPECT_NE(_handles.getMaterial(material), nullptr);  // drawn with the rest of its values
    ASSERT_TRUE(_materials.setValue(material, "tint", glm::vec4{0.5F}));
    update();
    const std::string said = testing::internal::GetCapturedStderr();
    EXPECT_NE(said.find("Material 'red': left out 'missing'"), std::string::npos) << said;
    EXPECT_EQ(said.find("left out"), said.rfind("left out"));
    EXPECT_EQ(_state->createdMaterials.size(), 1U);
    EXPECT_EQ(_state->updatedMaterials.size(), 1U);
}

TEST_F(ShaderHandlesTest, DestroysWhatIsUnloaded) {
    const AssetId shader = _shaders.add("glow", kShader);
    const AssetId material = _materials.add("red", Material{.shader = shader});
    update();
    ASSERT_TRUE(_materials.unload(material));
    ASSERT_TRUE(_shaders.unload(shader));
    update();
    EXPECT_EQ(_state->destroyedMaterials.size(), 1U);
    EXPECT_EQ(_state->destroyedShaders.size(), 1U);
    EXPECT_EQ(_handles.getMaterial(material), nullptr);
    EXPECT_FALSE(_handles.hasShader(shader));
}

TEST_F(ShaderHandlesTest, RecreatesTheMaterialsOfAReloadedShader) {
    const AssetId shader = _shaders.add("glow", kShader);
    const AssetId material = _materials.add("red", Material{.shader = shader});
    update();
    ASSERT_TRUE(_shaders.unload(shader));
    update();
    EXPECT_EQ(_state->destroyedMaterials.size(), 1U);
    EXPECT_EQ(_handles.getMaterial(material), nullptr);
    static_cast<void>(_shaders.add("glow", kShader));
    update();
    EXPECT_EQ(_state->createdMaterials.size(), 2U);
    EXPECT_NE(_handles.getMaterial(material), nullptr);
}

TEST_F(ShaderReloadTest, ReplacesTheShaderAndItsMaterialsInOneUpdate) {
    const AssetId shader = _shaders.load(_file);
    const AssetId material = _materials.add("red", Material{.shader = shader});
    update();
    const aylo::contract::renderer::MaterialId before = _handles.getMaterial(material)->material;

    write("instance uniform float flash = 0.25;\nuniform sampler2D noise;\nvoid fragment() { COLOR.a *= flash; }\n");
    ASSERT_TRUE(_shaders.reload(shader));
    update();

    EXPECT_EQ(_state->createdShaders.size(), 2U);
    EXPECT_EQ(_state->destroyedShaders.size(), 1U);
    const ShaderHandles::Material* created = _handles.getMaterial(material);
    ASSERT_NE(created, nullptr);
    EXPECT_NE(created->material, before);
    EXPECT_FLOAT_EQ(created->instanceDefaults[0].x, 0.25F);
}

TEST_F(ShaderReloadTest, GivesTheMaterialAValueItsNewShaderDeclares) {
    const AssetId shader = _shaders.load(_file);
    const AssetId material = _materials.add("red", Material{.shader = shader}.set("strength", 1.0F));
    update();
    ASSERT_NE(_handles.getMaterial(material), nullptr);

    write("uniform float strength;\nvoid fragment() { COLOR.a *= strength; }\n");
    ASSERT_TRUE(_shaders.reload(shader));
    update();
    EXPECT_NE(_handles.getMaterial(material), nullptr);
    float strength = 0.0F;
    std::memcpy(&strength, _state->createdMaterials.back().values.data(), sizeof(strength));
    EXPECT_FLOAT_EQ(strength, 1.0F);  // kept, though the first shader had no use for it
}

TEST_F(ShaderReloadTest, KeepsTheOldShaderWhenTheRendererRefusesTheNewOne) {
    const AssetId shader = _shaders.load(_file);
    const AssetId material = _materials.add("red", Material{.shader = shader});
    update();
    ASSERT_TRUE(_shaders.reload(shader));
    _state->shaders = false;
    _handles.update(_shaders, _materials, _textures, _renderer);
    _state->shaders = true;
    EXPECT_TRUE(_state->destroyedShaders.empty());
    EXPECT_NE(_handles.getMaterial(material), nullptr);
}
