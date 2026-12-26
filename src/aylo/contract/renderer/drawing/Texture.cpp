/*
** EPITECH PROJECT, 2026
** aylo
** File description:
** Texture
*/

#include "aylo/contract/renderer/drawing/Texture.hpp"

#include <algorithm>
#include <bit>
#include <cstddef>
#include <cstdint>
#include <glm/common.hpp>
#include <glm/ext/vector_uint2.hpp>
#include <string_view>

namespace aylo::contract::renderer {

TextureBlock blockOf(TextureFormat format, TextureEncoding encoding) noexcept {
    constexpr std::uint32_t kAstcBytes = 16;
    switch (format) {
        case TextureFormat::kRgba:
            return {.size = {1, 1}, .bytes = encoding == TextureEncoding::kHdr ? 16U : 4U};
        case TextureFormat::kBc1:
        case TextureFormat::kBc1Alpha:
        case TextureFormat::kBc4:
            return {.size = {4, 4}, .bytes = 8};
        case TextureFormat::kBc3:
        case TextureFormat::kBc5:
        case TextureFormat::kBc6h:
        case TextureFormat::kBc7:
            return {.size = {4, 4}, .bytes = 16};
        case TextureFormat::kAstc4x4:
            return {.size = {4, 4}, .bytes = kAstcBytes};
        case TextureFormat::kAstc5x4:
            return {.size = {5, 4}, .bytes = kAstcBytes};
        case TextureFormat::kAstc5x5:
            return {.size = {5, 5}, .bytes = kAstcBytes};
        case TextureFormat::kAstc6x5:
            return {.size = {6, 5}, .bytes = kAstcBytes};
        case TextureFormat::kAstc6x6:
            return {.size = {6, 6}, .bytes = kAstcBytes};
        case TextureFormat::kAstc8x5:
            return {.size = {8, 5}, .bytes = kAstcBytes};
        case TextureFormat::kAstc8x6:
            return {.size = {8, 6}, .bytes = kAstcBytes};
        case TextureFormat::kAstc8x8:
            return {.size = {8, 8}, .bytes = kAstcBytes};
        case TextureFormat::kAstc10x5:
            return {.size = {10, 5}, .bytes = kAstcBytes};
        case TextureFormat::kAstc10x6:
            return {.size = {10, 6}, .bytes = kAstcBytes};
        case TextureFormat::kAstc10x8:
            return {.size = {10, 8}, .bytes = kAstcBytes};
        case TextureFormat::kAstc10x10:
            return {.size = {10, 10}, .bytes = kAstcBytes};
        case TextureFormat::kAstc12x10:
            return {.size = {12, 10}, .bytes = kAstcBytes};
        case TextureFormat::kAstc12x12:
            return {.size = {12, 12}, .bytes = kAstcBytes};
    }
    return {};
}

glm::uvec2 levelSize(const TextureDesc& desc, std::uint32_t level) noexcept {
    return level < 32 ? glm::max(desc.size >> level, glm::uvec2{1}) : glm::uvec2{1};
}

std::size_t levelBytes(const TextureDesc& desc, std::uint32_t level) noexcept {
    const TextureBlock block = blockOf(desc.format, desc.encoding);
    const glm::uvec2 blocks = (levelSize(desc, level) + block.size - 1U) / block.size;
    return static_cast<std::size_t>(blocks.x) * blocks.y * block.bytes;
}

std::size_t textureBytes(const TextureDesc& desc) noexcept {
    std::size_t bytes = 0;
    for (std::uint32_t level = 0; level < desc.levels; ++level) {
        bytes += levelBytes(desc, level) * desc.layers;
    }
    return bytes;
}

std::uint32_t maxLevels(glm::uvec2 size) noexcept {
    return static_cast<std::uint32_t>(std::bit_width(std::max(size.x, size.y)));
}

std::string_view nameOf(TextureFormat format) noexcept {
    switch (format) {
        case TextureFormat::kRgba:
            return "RGBA";
        case TextureFormat::kBc1:
        case TextureFormat::kBc1Alpha:
            return "BC1";
        case TextureFormat::kBc3:
            return "BC3";
        case TextureFormat::kBc4:
            return "BC4";
        case TextureFormat::kBc5:
            return "BC5";
        case TextureFormat::kBc6h:
            return "BC6H";
        case TextureFormat::kBc7:
            return "BC7";
        case TextureFormat::kAstc4x4:
            return "ASTC 4x4";
        case TextureFormat::kAstc5x4:
            return "ASTC 5x4";
        case TextureFormat::kAstc5x5:
            return "ASTC 5x5";
        case TextureFormat::kAstc6x5:
            return "ASTC 6x5";
        case TextureFormat::kAstc6x6:
            return "ASTC 6x6";
        case TextureFormat::kAstc8x5:
            return "ASTC 8x5";
        case TextureFormat::kAstc8x6:
            return "ASTC 8x6";
        case TextureFormat::kAstc8x8:
            return "ASTC 8x8";
        case TextureFormat::kAstc10x5:
            return "ASTC 10x5";
        case TextureFormat::kAstc10x6:
            return "ASTC 10x6";
        case TextureFormat::kAstc10x8:
            return "ASTC 10x8";
        case TextureFormat::kAstc10x10:
            return "ASTC 10x10";
        case TextureFormat::kAstc12x10:
            return "ASTC 12x10";
        case TextureFormat::kAstc12x12:
            return "ASTC 12x12";
    }
    return "?";
}

}  // namespace aylo::contract::renderer
