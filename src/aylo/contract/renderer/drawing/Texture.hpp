/*
** EPITECH PROJECT, 2026
** aylo
** File description:
** Texture
*/

#pragma once

#include <cstddef>
#include <cstdint>
#include <glm/ext/vector_uint2.hpp>
#include <string_view>

#include "aylo/contract/renderer/Export.hpp"

namespace aylo::contract::renderer {

/// @brief Refers to a texture of the renderer: store it in sprites and ECS components.
///
/// @details A plain value, cheap to copy, that owns nothing: the renderer creates the texture (createTexture()) and
/// destroys it (destroy(), or its own destruction). The renderer keeps a table indexed by `index`, and bumps the slot's
/// generation each time it frees it, so an id used after its texture was destroyed is detected instead of reaching
/// the slot's next texture. It is local to one renderer: never send it over the network, send an asset path instead.
struct TextureId {
    std::uint32_t index{0};       ///< Slot in the renderer's table.
    std::uint32_t generation{0};  ///< Version of the slot; 0 means "no texture".

    [[nodiscard]] bool operator==(const TextureId& other) const = default;
};

/// @brief How a texture is sampled when drawn bigger or smaller than its size.
enum class TextureFilter : std::uint8_t {
    kNearest,  ///< Sharp pixels: pixel art.
    kLinear,   ///< Smooth interpolation.
};

/// @brief What the pixels of a texture hold.
enum class TextureEncoding : std::uint8_t {
    kSrgb,    ///< sRGB colours with straight alpha: images. The renderer may convert and premultiply them.
    kLinear,  ///< Data sampled as stored, untouched: the distances of a font atlas (Text), normal maps.
    kHdr,     ///< Linear colours that may exceed 1, RGBA as 32-bit floats (16 bytes a pixel) unless
              ///< compressed: an HDR image, a sky.
};

/// @brief How the pixels of a texture are stored. A renderer reads kRgba and says which others it does
/// (IRenderer::supportsTexture()): the GPU samples a compressed format as it is, in 4 to 32 times less memory. Each
/// block of a compressed format holds a rectangle of pixels in a fixed number of bytes (blockOf()).
enum class TextureFormat : std::uint8_t {
    kRgba,       ///< RGBA, 8 bits a channel; 32-bit floats for TextureEncoding::kHdr. Not compressed.
    kBc1,        ///< RGB, 4 bits a pixel. The BC formats: desktop GPUs, Apple Silicon included.
    kBc1Alpha,   ///< The same, a pixel being transparent or not.
    kBc3,        ///< RGBA, 8 bits a pixel.
    kBc4,        ///< One channel, 4 bits a pixel; data only.
    kBc5,        ///< Two channels, 8 bits a pixel; data only.
    kBc6h,       ///< RGB above 1 (kHdr), 8 bits a pixel.
    kBc7,        ///< RGBA, 8 bits a pixel, of better quality than kBc3.
    kAstc4x4,    ///< RGBA, 8 bits a pixel. The ASTC formats: Apple Silicon and mobile GPUs.
    kAstc5x4,    ///< RGBA, 6.4 bits a pixel.
    kAstc5x5,    ///< RGBA, 5.12 bits a pixel.
    kAstc6x5,    ///< RGBA, 4.27 bits a pixel.
    kAstc6x6,    ///< RGBA, 3.56 bits a pixel.
    kAstc8x5,    ///< RGBA, 3.2 bits a pixel.
    kAstc8x6,    ///< RGBA, 2.67 bits a pixel.
    kAstc8x8,    ///< RGBA, 2 bits a pixel.
    kAstc10x5,   ///< RGBA, 2.56 bits a pixel.
    kAstc10x6,   ///< RGBA, 2.13 bits a pixel.
    kAstc10x8,   ///< RGBA, 1.6 bits a pixel.
    kAstc10x10,  ///< RGBA, 1.28 bits a pixel.
    kAstc12x10,  ///< RGBA, 1.07 bits a pixel.
    kAstc12x12,  ///< RGBA, 0.89 bits a pixel.
};

/// @brief How many images a texture holds, and how a shader names the one it reads.
enum class TextureLayout : std::uint8_t {
    kFlat,   ///< One image: `sampler2D`.
    kArray,  ///< Several images of one size, by number: `sampler2DArray`.
    kCube,   ///< The six faces of a cube, by direction: `samplerCube`. In order: +X, -X, +Y, -Y, +Z, -Z.
};

/// @brief The images of a kCube texture.
inline constexpr std::uint32_t kCubeFaces = 6;

/// @brief Creation parameters of a texture. Its pixels are level by level, the largest first, and within a level layer
/// by layer, each row by row from the top, tightly packed: textureBytes() bytes.
struct TextureDesc {
    glm::uvec2 size{0};  ///< In pixels.
    TextureFilter filter = TextureFilter::kNearest;
    bool repeat = false;                                ///< Tiles the texture when the source rect goes past its edges.
    TextureEncoding encoding = TextureEncoding::kSrgb;  ///< Colours or data.
    TextureFormat format = TextureFormat::kRgba;        ///< How the pixels are stored.
    TextureLayout layout = TextureLayout::kFlat;        ///< One image, an array or a cube.
    std::uint32_t layers = 1;                           ///< Images: 1 for kFlat, kCubeFaces for kCube.
    std::uint32_t levels = 1;    ///< Mip levels, each half the one before: smaller versions, for when it is far.
    bool premultiplied = false;  ///< kSrgb: the colours are already multiplied by their alpha. The renderer does it for
                                 ///< kRgba pixels; it cannot for a compressed format, sampled as it is.
};

/// @brief The rectangle of pixels a format stores together.
struct TextureBlock {
    glm::uvec2 size{1};      ///< In pixels: 1x1 if it is not compressed.
    std::uint32_t bytes{4};  ///< Of one block.

    [[nodiscard]] bool operator==(const TextureBlock& other) const = default;
};

/// @return The block of @p format, its pixels holding @p encoding (which only matters for kRgba).
[[nodiscard]] AYLO_CONTRACT_RENDERER_API TextureBlock blockOf(TextureFormat format, TextureEncoding encoding) noexcept;

/// @return The size of mip @p level of @p desc, in pixels: at least 1 a side.
[[nodiscard]] AYLO_CONTRACT_RENDERER_API glm::uvec2 levelSize(const TextureDesc& desc, std::uint32_t level) noexcept;

/// @return The bytes of one layer of mip @p level of @p desc: whole blocks.
[[nodiscard]] AYLO_CONTRACT_RENDERER_API std::size_t levelBytes(const TextureDesc& desc, std::uint32_t level) noexcept;

/// @return The bytes of every layer of every level of @p desc: what IRenderer::createTexture() takes.
[[nodiscard]] AYLO_CONTRACT_RENDERER_API std::size_t textureBytes(const TextureDesc& desc) noexcept;

/// @return The most mip levels an image of @p size has: down to one pixel on its longer side.
[[nodiscard]] AYLO_CONTRACT_RENDERER_API std::uint32_t maxLevels(glm::uvec2 size) noexcept;

/// @return The name of @p format, for messages: "BC7", "ASTC 4x4"...
[[nodiscard]] AYLO_CONTRACT_RENDERER_API std::string_view nameOf(TextureFormat format) noexcept;
}  // namespace aylo::contract::renderer
