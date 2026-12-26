/*
** EPITECH PROJECT, 2026
** aylo
** File description:
** Ktx2DecodingTests
*/

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <glm/ext/vector_float4.hpp>
#include <glm/ext/vector_uint2.hpp>
#include <memory>
#include <span>
#include <string>
#include <vector>

#include "FakeBackend.hpp"
#include "Ktx2Textures.hpp"
#include "aylo/contract/renderer/drawing/Texture.hpp"
#include "core/asset/exceptions/AssetExceptions.hpp"
#include "plugins/graphics/ImageDecoding.hpp"
#include "plugins/graphics/Ktx2Decoding.hpp"
#include "plugins/graphics/TextureAssets.hpp"

namespace {

using aylo::contract::renderer::TextureDesc;
using aylo::contract::renderer::TextureEncoding;
using aylo::contract::renderer::TextureFilter;
using aylo::contract::renderer::TextureFormat;
using aylo::contract::renderer::TextureLayout;
using aylo::plugins::graphics::DecodedTexture;
using aylo::plugins::graphics::decodeKtx2;
using aylo::plugins::graphics::TextureSupport;

/// @return A renderer's answers: every layout, in RGBA and the formats of @p compressed.
TextureSupport supporting(std::vector<TextureFormat> compressed) {
    return [formats = std::move(compressed)](TextureFormat format, TextureLayout /*layout*/,
                                             TextureEncoding /*encoding*/) {
        return format == TextureFormat::kRgba || std::ranges::find(formats, format) != formats.end();
    };
}

/// @return What @p file decodes to for a renderer that takes RGBA and @p compressed.
template <std::size_t N>
DecodedTexture decode(const std::array<std::uint8_t, N>& file, std::vector<TextureFormat> compressed = {},
                      const TextureDesc& asked = {}) {
    return decodeKtx2("image.ktx2", std::as_bytes(std::span{file}), asked, supporting(std::move(compressed)));
}

/// @return Channel @p channel of the first pixel of layer @p layer of @p texture, RGBA with one level.
int channelOf(const DecodedTexture& texture, std::size_t layer, std::size_t channel) {
    const std::size_t image = aylo::contract::renderer::levelBytes(texture.desc, 0);
    return std::to_integer<int>(texture.pixels.at((layer * image) + channel));
}

/// @return Why decoding @p file fails.
template <std::size_t N>
std::string errorOf(const std::array<std::uint8_t, N>& file) {
    try {
        static_cast<void>(decode(file));
    } catch (const aylo::core::asset::exceptions::AssetLoadException& error) {
        return error.what();
    }
    return "";
}

}  // namespace

TEST(Ktx2Decoding, BecomesPlainPixelsWithoutACompressedFormat) {
    const DecodedTexture texture =
        decode(aylo::test::plugins::kKtx2Uastc, {}, TextureDesc{.filter = TextureFilter::kLinear, .repeat = true});
    EXPECT_EQ(texture.desc.size, glm::uvec2(8, 8));
    EXPECT_EQ(texture.desc.levels, 2U);
    EXPECT_EQ(texture.desc.format, TextureFormat::kRgba);
    EXPECT_EQ(texture.desc.encoding, TextureEncoding::kSrgb);
    EXPECT_EQ(texture.desc.filter, TextureFilter::kLinear);
    EXPECT_TRUE(texture.desc.repeat);
    ASSERT_EQ(texture.pixels.size(), std::size_t{(64 + 16) * 4});
    EXPECT_NEAR(channelOf(texture, 0, 0), 220, 3);
    EXPECT_NEAR(channelOf(texture, 0, 1), 60, 3);
    EXPECT_EQ(channelOf(texture, 0, 3), 255);
}

TEST(Ktx2Decoding, BecomesTheCompressedFormatTheRendererTakes) {
    for (const TextureFormat format : {TextureFormat::kBc7, TextureFormat::kAstc4x4, TextureFormat::kBc3}) {
        const DecodedTexture uastc = decode(aylo::test::plugins::kKtx2Uastc, {format});
        EXPECT_EQ(uastc.desc.format, format);
        EXPECT_EQ(uastc.pixels.size(), std::size_t{(4 + 1) * 16});
        EXPECT_EQ(decode(aylo::test::plugins::kKtx2Etc1s, {format}).desc.format, format);
    }
}

TEST(Ktx2Decoding, KeepsPlainPixelsForAnAlphaTheRendererMustMultiply) {
    const DecodedTexture colors = decode(aylo::test::plugins::kKtx2Transparent, {TextureFormat::kBc7});
    EXPECT_EQ(colors.desc.format, TextureFormat::kRgba);
    EXPECT_FALSE(colors.desc.premultiplied);
    EXPECT_NEAR(channelOf(colors, 0, 3), 0, 3);
    // As data, nothing is multiplied.
    const DecodedTexture data = decode(aylo::test::plugins::kKtx2Transparent, {TextureFormat::kBc7},
                                       TextureDesc{.encoding = TextureEncoding::kLinear});
    EXPECT_EQ(data.desc.format, TextureFormat::kBc7);
    EXPECT_EQ(data.desc.encoding, TextureEncoding::kLinear);
}

TEST(Ktx2Decoding, ReadsTheFacesOfACube) {
    const DecodedTexture cube = decode(aylo::test::plugins::kKtx2Cube);
    EXPECT_EQ(cube.desc.layout, TextureLayout::kCube);
    EXPECT_EQ(cube.desc.layers, 6U);
    ASSERT_EQ(cube.pixels.size(), std::size_t{6 * 16 * 4});
    EXPECT_NEAR(channelOf(cube, 0, 0), 220, 3);
    EXPECT_NEAR(channelOf(cube, 1, 0), 60, 3);
    EXPECT_NEAR(channelOf(cube, 5, 1), 200, 3);
}

TEST(Ktx2Decoding, ReadsTheImagesOfAnArray) {
    const DecodedTexture array = decode(aylo::test::plugins::kKtx2Array);
    EXPECT_EQ(array.desc.layout, TextureLayout::kArray);
    EXPECT_EQ(array.desc.layers, 3U);
    EXPECT_NEAR(channelOf(array, 0, 0), 220, 3);
    EXPECT_NEAR(channelOf(array, 1, 1), 200, 3);
}

TEST(Ktx2Decoding, GivesAFormatOfTheGpuAsItIs) {
    const DecodedTexture bc7 = decode(aylo::test::plugins::kKtx2Bc7, {TextureFormat::kBc7});
    EXPECT_EQ(bc7.desc.format, TextureFormat::kBc7);
    ASSERT_EQ(bc7.pixels.size(), 16U);
    EXPECT_EQ(bc7.pixels.front(), std::byte{1});
    EXPECT_EQ(bc7.pixels.back(), std::byte{16});
    const DecodedTexture astc = decode(aylo::test::plugins::kKtx2Astc6x6, {TextureFormat::kAstc6x6});
    EXPECT_EQ(astc.desc.format, TextureFormat::kAstc6x6);
    EXPECT_EQ(astc.desc.size, glm::uvec2(6, 6));
}

TEST(Ktx2Decoding, SaysWhichFormatTheGpuCannotRead) {
    const std::string error = errorOf(aylo::test::plugins::kKtx2Bc7);
    EXPECT_NE(error.find("BC7"), std::string::npos) << error;
    EXPECT_NE(error.find("uastc"), std::string::npos) << error;
}

TEST(Ktx2Decoding, FillsTheAlphaOfRgbPixels) {
    const DecodedTexture texture = decode(aylo::test::plugins::kKtx2Rgb);
    const std::vector<std::byte> expected{std::byte{10}, std::byte{20}, std::byte{30}, std::byte{255},
                                          std::byte{40}, std::byte{50}, std::byte{60}, std::byte{255}};
    EXPECT_EQ(texture.pixels, expected);
}

TEST(Ktx2Decoding, ReadsHalfFloatsAsAnHdrImage) {
    const DecodedTexture texture = decode(aylo::test::plugins::kKtx2Half);
    EXPECT_EQ(texture.desc.encoding, TextureEncoding::kHdr);
    ASSERT_EQ(texture.pixels.size(), sizeof(glm::vec4));
    glm::vec4 color{0.0F};
    std::memcpy(&color, texture.pixels.data(), sizeof(color));
    EXPECT_EQ(color, glm::vec4(2.0F, 1.0F, 0.5F, 1.0F));
}

TEST(Ktx2Decoding, RefusesWhatItCannotRead) {
    EXPECT_NE(errorOf(aylo::test::plugins::kKtx2OneChannel).find("not supported"), std::string::npos);
    EXPECT_NE(errorOf(std::array<std::uint8_t, 4>{1, 2, 3, 4}).find("not a KTX2 file"), std::string::npos);
    std::array<std::uint8_t, 100> cut{};
    std::ranges::copy(std::span{aylo::test::plugins::kKtx2Uastc}.first(cut.size()), cut.begin());
    EXPECT_FALSE(errorOf(cut).empty());
}

TEST(Ktx2Decoding, AnArrayNeedsARendererWithArrays) {
    const TextureSupport flat = [](TextureFormat format, TextureLayout layout, TextureEncoding /*encoding*/) {
        return format == TextureFormat::kRgba && layout == TextureLayout::kFlat;
    };
    EXPECT_THROW(static_cast<void>(decodeKtx2("tiles.ktx2", std::as_bytes(std::span{aylo::test::plugins::kKtx2Array}),
                                              TextureDesc{}, flat)),
                 aylo::core::asset::exceptions::AssetLoadException);
}

TEST(Ktx2Decoding, IsLoadedByTheTextureAssets) {
    const auto state = std::make_shared<aylo::test::plugins::FakeBackendState>();
    aylo::test::plugins::FakeRenderer renderer{state};
    aylo::plugins::graphics::TextureAssets assets;
    const auto id = assets.load("wall.ktx2", std::as_bytes(std::span{aylo::test::plugins::kKtx2Uastc}));
    aylo::plugins::graphics::updateTextures(assets, renderer);
    ASSERT_NE(assets.get(id), nullptr);
    EXPECT_EQ(assets.get(id)->state, aylo::plugins::graphics::AssetState::kLoaded) << assets.get(id)->error;
    ASSERT_EQ(state->createdTextures.size(), 1U);
    EXPECT_EQ(state->createdTextures.front().levels, 2U);
}

TEST(Ktx2Decoding, IsNotAnImageForTheCpu) {
    EXPECT_THROW(static_cast<void>(aylo::plugins::graphics::decodeImage(
                     "atlas.ktx2", std::as_bytes(std::span{aylo::test::plugins::kKtx2Uastc}))),
                 aylo::core::asset::exceptions::AssetLoadException);
}

TEST(TextureFormats, CountWholeBlocks) {
    TextureDesc desc{.size = {10, 6}, .format = TextureFormat::kBc1, .levels = 4};
    EXPECT_EQ(aylo::contract::renderer::levelBytes(desc, 0), std::size_t{3 * 2 * 8});
    EXPECT_EQ(aylo::contract::renderer::levelBytes(desc, 3), 8U);
    EXPECT_EQ(aylo::contract::renderer::textureBytes(desc), std::size_t{48 + 16 + 8 + 8});
    desc = {.size = {4, 4}, .layout = TextureLayout::kCube, .layers = 6};
    EXPECT_EQ(aylo::contract::renderer::textureBytes(desc), std::size_t{6 * 4 * 4 * 4});
    EXPECT_EQ(aylo::contract::renderer::maxLevels({512, 3}), 10U);
}
