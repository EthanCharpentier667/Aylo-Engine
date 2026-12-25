/*
** EPITECH PROJECT, 2026
** aylo
** File description:
** TextureFormat
*/

#include "render/vulkan/texture/TextureFormat.hpp"

#include <vulkan/vulkan.hpp>

#include "aylo/contract/renderer/drawing/Texture.hpp"

namespace aylo::render::vulkan::texture {

using contract::renderer::TextureEncoding;
using contract::renderer::TextureFormat;

namespace {

/// @brief A format's two versions.
struct Versions {
    vk::Format colors = vk::Format::eUndefined;  ///< Decoded from sRGB when read.
    vk::Format data = vk::Format::eUndefined;    ///< Read as stored.
};

/// @return The versions of @p format, for the pixels that are not HDR.
Versions versionsOf(TextureFormat format) noexcept {
    switch (format) {
        case TextureFormat::kRgba:
            return {.colors = vk::Format::eR8G8B8A8Srgb, .data = vk::Format::eR8G8B8A8Unorm};
        case TextureFormat::kBc1:
            return {.colors = vk::Format::eBc1RgbSrgbBlock, .data = vk::Format::eBc1RgbUnormBlock};
        case TextureFormat::kBc1Alpha:
            return {.colors = vk::Format::eBc1RgbaSrgbBlock, .data = vk::Format::eBc1RgbaUnormBlock};
        case TextureFormat::kBc3:
            return {.colors = vk::Format::eBc3SrgbBlock, .data = vk::Format::eBc3UnormBlock};
        case TextureFormat::kBc4:
            return {.data = vk::Format::eBc4UnormBlock};
        case TextureFormat::kBc5:
            return {.data = vk::Format::eBc5UnormBlock};
        case TextureFormat::kBc6h:
            return {};
        case TextureFormat::kBc7:
            return {.colors = vk::Format::eBc7SrgbBlock, .data = vk::Format::eBc7UnormBlock};
        case TextureFormat::kAstc4x4:
            return {.colors = vk::Format::eAstc4x4SrgbBlock, .data = vk::Format::eAstc4x4UnormBlock};
        case TextureFormat::kAstc5x4:
            return {.colors = vk::Format::eAstc5x4SrgbBlock, .data = vk::Format::eAstc5x4UnormBlock};
        case TextureFormat::kAstc5x5:
            return {.colors = vk::Format::eAstc5x5SrgbBlock, .data = vk::Format::eAstc5x5UnormBlock};
        case TextureFormat::kAstc6x5:
            return {.colors = vk::Format::eAstc6x5SrgbBlock, .data = vk::Format::eAstc6x5UnormBlock};
        case TextureFormat::kAstc6x6:
            return {.colors = vk::Format::eAstc6x6SrgbBlock, .data = vk::Format::eAstc6x6UnormBlock};
        case TextureFormat::kAstc8x5:
            return {.colors = vk::Format::eAstc8x5SrgbBlock, .data = vk::Format::eAstc8x5UnormBlock};
        case TextureFormat::kAstc8x6:
            return {.colors = vk::Format::eAstc8x6SrgbBlock, .data = vk::Format::eAstc8x6UnormBlock};
        case TextureFormat::kAstc8x8:
            return {.colors = vk::Format::eAstc8x8SrgbBlock, .data = vk::Format::eAstc8x8UnormBlock};
        case TextureFormat::kAstc10x5:
            return {.colors = vk::Format::eAstc10x5SrgbBlock, .data = vk::Format::eAstc10x5UnormBlock};
        case TextureFormat::kAstc10x6:
            return {.colors = vk::Format::eAstc10x6SrgbBlock, .data = vk::Format::eAstc10x6UnormBlock};
        case TextureFormat::kAstc10x8:
            return {.colors = vk::Format::eAstc10x8SrgbBlock, .data = vk::Format::eAstc10x8UnormBlock};
        case TextureFormat::kAstc10x10:
            return {.colors = vk::Format::eAstc10x10SrgbBlock, .data = vk::Format::eAstc10x10UnormBlock};
        case TextureFormat::kAstc12x10:
            return {.colors = vk::Format::eAstc12x10SrgbBlock, .data = vk::Format::eAstc12x10UnormBlock};
        case TextureFormat::kAstc12x12:
            return {.colors = vk::Format::eAstc12x12SrgbBlock, .data = vk::Format::eAstc12x12UnormBlock};
    }
    return {};
}

}  // namespace

vk::Format toVulkanFormat(TextureFormat format, TextureEncoding encoding) noexcept {
    if (encoding == TextureEncoding::kHdr) {
        switch (format) {
            case TextureFormat::kRgba:
                return vk::Format::eR32G32B32A32Sfloat;
            case TextureFormat::kBc6h:
                return vk::Format::eBc6HUfloatBlock;
            default:
                return vk::Format::eUndefined;
        }
    }
    const Versions versions = versionsOf(format);
    return encoding == TextureEncoding::kSrgb ? versions.colors : versions.data;
}

}  // namespace aylo::render::vulkan::texture
