/*
** EPITECH PROJECT, 2026
** aylo
** File description:
** ParticleFileTests
*/

#include <gtest/gtest.h>

#include <filesystem>
#include <format>
#include <fstream>
#include <random>
#include <stdexcept>
#include <string>
#include <system_error>
#include <variant>

#include "aylo/contract/renderer/drawing/BlendMode.hpp"
#include "aylo/contract/renderer/particle/Particle.hpp"
#include "aylo/contract/renderer/particle/ParticleSystemDesc.hpp"
#include "aylo/core/reload/ChangeSet.hpp"
#include "aylo/core/reload/ReloadOutcome.hpp"
#include "core/asset/AssetId.hpp"
#include "core/asset/exceptions/AssetExceptions.hpp"
#include "plugins/graphics/TextureAssets.hpp"
#include "plugins/particle/ParticleEffect.hpp"
#include "plugins/particle/ParticleEffectAssets.hpp"
#include "plugins/particle/ParticleFile.hpp"
#include "plugins/particle/ParticleReloadable.hpp"
#include "plugins/shader/MaterialAssets.hpp"
#include "plugins/shader/ShaderAssets.hpp"

namespace {
namespace renderer = aylo::contract::renderer;
using aylo::core::asset::AssetId;
using aylo::core::asset::exceptions::AssetLoadException;
using aylo::plugins::particle::ParticleEffectAssets;
using aylo::plugins::particle::ParticleFile;

constexpr const char* kSparks = R"({
  "texture": "particles/spark.png",
  "blend": "alpha",
  "rate": 40,
  "loop": false,
  "bursts": [ { "time": 0.5, "count": 16 } ],
  "shape": { "type": "circle", "radius": 8, "edgeOnly": true },
  "lifetime": { "min": 0.5, "max": 1 },
  "speed": 120,
  "color": [1, 0.5, 0],
  "gravity": [0, 98],
  "colorOverLife": [ { "t": 0, "color": [1, 1, 1, 1] }, { "t": 1, "color": [1, 0, 0, 0] } ],
  "sizeOverLife": [ { "t": 0, "value": 1 }, { "t": 1, "value": 0 } ],
  "flipbook": { "columns": 4, "rows": 2 }
}
)";

/// @brief A game's assets in a folder of their own, with the effect stores a ParticlePlugin would have.
class ParticleFileTest : public ::testing::Test {
  protected:
    void SetUp() override {
        std::filesystem::create_directories(_assets / "particles");
        textures.setDirectory(_assets);
        effects.setDirectory(_assets);
        effects.addLoader(
            std::string{aylo::plugins::particle::kParticleExtension},
            std::make_unique<aylo::plugins::particle::ParticleFileLoader>(&textures, &shaders, &materials));
    }

    void TearDown() override {
        std::error_code error;
        std::filesystem::remove_all(_assets.parent_path(), error);
    }

    void write(const std::string& path, const std::string& text) const {
        std::ofstream{_assets / path, std::ios::binary | std::ios::trunc} << text;
    }

    const std::filesystem::path _assets{std::filesystem::temp_directory_path() /
                                        std::format("aylo-particle-file-{:08x}", std::random_device{}()) / "assets"};
    aylo::plugins::graphics::TextureAssets textures;
    aylo::plugins::shader::ShaderAssets shaders;
    aylo::plugins::shader::MaterialAssets materials;
    ParticleEffectAssets effects;
};
}  // namespace

TEST(ParticleFile, ReadsTheFieldsOfTheSetupForm) {
    const ParticleFile file = ParticleFile::parse(kSparks, "particles/sparks.particles");
    const renderer::ParticleSystemDesc& desc = file.effect.desc;
    EXPECT_EQ(file.texture, "particles/spark.png");
    EXPECT_EQ(file.effect.blend, renderer::BlendMode::kAlpha);
    EXPECT_FLOAT_EQ(desc.rate, 40.0F);
    EXPECT_FALSE(desc.loop);
    ASSERT_EQ(desc.bursts.size(), 1U);
    EXPECT_EQ(desc.bursts.front().count, 16U);
    EXPECT_FLOAT_EQ(desc.bursts.front().time, 0.5F);
    const auto* circle = std::get_if<renderer::CircleShape>(&desc.shape);
    ASSERT_NE(circle, nullptr);
    EXPECT_FLOAT_EQ(circle->radius, 8.0F);
    EXPECT_TRUE(circle->edgeOnly);
    EXPECT_FLOAT_EQ(desc.lifetime.min, 0.5F);
    EXPECT_FLOAT_EQ(desc.speed.min, 120.0F);
    EXPECT_FLOAT_EQ(desc.speed.max, 120.0F);
    EXPECT_FLOAT_EQ(desc.color.w, 1.0F);  // left out: opaque
    EXPECT_FLOAT_EQ(desc.gravity.y, 98.0F);
    EXPECT_EQ(desc.colorOverLife.keys.size(), 2U);
    EXPECT_FLOAT_EQ(desc.sizeOverLife.keys.back().value, 0.0F);
    EXPECT_EQ(file.effect.flipbook.columns, 4U);
    EXPECT_EQ(file.effect.flipbook.rows, 2U);
}

TEST(ParticleFile, WritesWhatItReadsAndLeavesTheDefaultsOut) {
    const ParticleFile file = ParticleFile::parse(kSparks, "sparks.particles");
    const std::string written = file.write();
    EXPECT_FALSE(written.contains("\"angle\"")) << written;
    EXPECT_FALSE(written.contains("0.10000000")) << written;  // floats as short as they read back
    const ParticleFile again = ParticleFile::parse(written, "sparks.particles");
    EXPECT_EQ(again.write(), written);
    EXPECT_EQ(again.texture, file.texture);
    EXPECT_EQ(again.effect.desc.bursts.size(), 1U);
    EXPECT_TRUE(std::holds_alternative<renderer::CircleShape>(again.effect.desc.shape));
}

TEST(ParticleFile, NamesTheFileAndTheKeyOfAMistake) {
    const auto failure = [](const std::string& text) {
        try {
            static_cast<void>(ParticleFile::parse(text, "particles/bad.particles"));
        } catch (const AssetLoadException& error) {
            return std::string{error.what()};
        }
        return std::string{};
    };
    EXPECT_TRUE(failure("not json").contains("particles/bad.particles"));
    EXPECT_TRUE(failure(R"({ "name": "x" })").contains("unknown key 'name'"));
    EXPECT_TRUE(failure(R"({ "speed": { "min": 1 } })").contains("'speed'"));
    EXPECT_TRUE(failure(R"({ "blend": "glow" })").contains("\"additive\""));
    EXPECT_TRUE(failure(R"({ "shape": "cone" })").contains("'shape'"));
    EXPECT_TRUE(failure(R"({ "bursts": [ { "time": 1 } ] })").contains("'count'"));
}

TEST_F(ParticleFileTest, LoadsAnEffectFileWithItsTexture) {
    write("particles/sparks.particles", kSparks);
    const AssetId id = effects.load("particles/sparks.particles");
    EXPECT_EQ(id, AssetId::fromPath("particles/sparks.particles"));
    const aylo::plugins::particle::ParticleEffect* effect = effects.get(id);
    ASSERT_NE(effect, nullptr) << effects.getEntry(id)->error;
    EXPECT_EQ(effect->texture, AssetId::fromPath("particles/spark.png"));
    // And back, by the paths its assets were loaded from.
    EXPECT_EQ(aylo::plugins::particle::describeParticleEffect(*effect, textures, materials).texture,
              "particles/spark.png");
}

TEST_F(ParticleFileTest, ReadsAFileAgainOverItsEffectOrItsFailure) {
    write("particles/smoke.particles", R"({ "rate": 5, "speed": 3 })");
    const AssetId id = effects.load("particles/smoke.particles");
    write("particles/smoke.particles", R"({ "rate": 9 })");
    EXPECT_EQ(effects.reload("particles/smoke.particles"), id);
    EXPECT_FLOAT_EQ(effects.get(id)->desc.rate, 9.0F);
    EXPECT_EQ(effects.getVersion(id), 1U);

    write("particles/smoke.particles", R"({ "lifetime": 0 })");  // invalid: the last version stays
    EXPECT_THROW(static_cast<void>(effects.reload("particles/smoke.particles")), std::exception);
    EXPECT_FLOAT_EQ(effects.get(id)->desc.rate, 9.0F);

    write("particles/broken.particles", "{");
    const AssetId broken = effects.load("particles/broken.particles");
    EXPECT_EQ(effects.get(broken), nullptr);
    write("particles/broken.particles", R"({ "rate": 2 })");
    EXPECT_EQ(effects.reload("particles/broken.particles"), broken);
    ASSERT_NE(effects.get(broken), nullptr);
    EXPECT_FLOAT_EQ(effects.get(broken)->desc.rate, 2.0F);
}

TEST_F(ParticleFileTest, HotReloadReadsTheEffectsTheGameLoaded) {
    write("particles/smoke.particles", R"({ "rate": 5 })");
    write("particles/unused.particles", R"({ "rate": 5 })");
    const AssetId id = effects.load("particles/smoke.particles");
    aylo::plugins::particle::ParticleReloadable reloadable{&effects, "assets"};
    write("particles/smoke.particles", R"({ "rate": 7 })");
    const aylo::core::reload::ReloadOutcome outcome = reloadable.reload(aylo::core::reload::ChangeSet{
        .modified = {"assets/particles/smoke.particles", "assets/particles/unused.particles"}});
    EXPECT_EQ(outcome.status, aylo::core::reload::ReloadOutcome::Status::kApplied);
    EXPECT_FLOAT_EQ(effects.get(id)->desc.rate, 7.0F);
    EXPECT_EQ(effects.getEntry(AssetId::fromPath("particles/unused.particles")), nullptr);

    write("particles/smoke.particles", "{");
    EXPECT_EQ(reloadable.reload(aylo::core::reload::ChangeSet{.modified = {"assets/particles/smoke.particles"}}).status,
              aylo::core::reload::ReloadOutcome::Status::kFailed);
    EXPECT_FLOAT_EQ(effects.get(id)->desc.rate, 7.0F);
}
