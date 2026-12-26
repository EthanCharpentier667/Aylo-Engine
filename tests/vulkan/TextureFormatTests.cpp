/*
** EPITECH PROJECT, 2026
** aylo
** File description:
** TextureFormatTests
*/

#include <gtest/gtest.h>

#include <cstdint>
#include <glm/ext/vector_uint2.hpp>
#include <vulkan/vulkan.hpp>
#include <vulkan/vulkan_format_traits.hpp>

#include "aylo/contract/renderer/drawing/Texture.hpp"
#include "render/vulkan/texture/TextureFormat.hpp"

using aylo::contract::renderer::TextureBlock;
using aylo::contract::renderer::TextureEncoding;
using aylo::contract::renderer::TextureFormat;
using aylo::render::vulkan::texture::toVulkanFormat;

TEST(TextureFormat, DecodesColoursAndLeavesDataAsStored) {
    EXPECT_EQ(toVulkanFormat(TextureFormat::kRgba, TextureEncoding::kSrgb), vk::Format::eR8G8B8A8Srgb);
    EXPECT_EQ(toVulkanFormat(TextureFormat::kRgba, TextureEncoding::kLinear), vk::Format::eR8G8B8A8Unorm);
    EXPECT_EQ(toVulkanFormat(TextureFormat::kRgba, TextureEncoding::kHdr), vk::Format::eR32G32B32A32Sfloat);
    EXPECT_EQ(toVulkanFormat(TextureFormat::kBc7, TextureEncoding::kSrgb), vk::Format::eBc7SrgbBlock);
    EXPECT_EQ(toVulkanFormat(TextureFormat::kBc7, TextureEncoding::kLinear), vk::Format::eBc7UnormBlock);
}

TEST(TextureFormat, SaysWhatAFormatCannotHold) {
    EXPECT_EQ(toVulkanFormat(TextureFormat::kBc5, TextureEncoding::kSrgb), vk::Format::eUndefined);
    EXPECT_EQ(toVulkanFormat(TextureFormat::kBc6h, TextureEncoding::kSrgb), vk::Format::eUndefined);
    EXPECT_EQ(toVulkanFormat(TextureFormat::kBc7, TextureEncoding::kHdr), vk::Format::eUndefined);
    EXPECT_EQ(toVulkanFormat(TextureFormat::kBc6h, TextureEncoding::kHdr), vk::Format::eBc6HUfloatBlock);
}

TEST(TextureFormat, HasTheBlocksOfTheContract) {
    // The uploader counts blocks as Vulkan does, the contract as blockOf() does: they must agree on every format.
    for (std::uint8_t number = 0; number <= static_cast<std::uint8_t>(TextureFormat::kAstc12x12); ++number) {
        const auto format = static_cast<TextureFormat>(number);
        for (const TextureEncoding encoding :
             {TextureEncoding::kSrgb, TextureEncoding::kLinear, TextureEncoding::kHdr}) {
            const vk::Format vulkan = toVulkanFormat(format, encoding);
            if (vulkan == vk::Format::eUndefined) {
                continue;
            }
            const auto extent = vk::blockExtent(vulkan);
            const TextureBlock expected{.size = glm::uvec2{extent.at(0), extent.at(1)}, .bytes = vk::blockSize(vulkan)};
            EXPECT_EQ(aylo::contract::renderer::blockOf(format, encoding), expected) << vk::to_string(vulkan);
        }
    }
}
