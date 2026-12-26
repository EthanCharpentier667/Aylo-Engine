/*
** EPITECH PROJECT, 2026
** aylo
** File description:
** TextureFormat
*/

#pragma once

#include <vulkan/vulkan.hpp>

#include "aylo/contract/renderer/drawing/Texture.hpp"
#include "render/vulkan/Export.hpp"

namespace aylo::render::vulkan::texture {

/// @return The Vulkan format of a texture stored as @p format whose pixels hold @p encoding: the sRGB one for colours,
/// so they are read linear. eUndefined for a format that cannot hold them (BC6H is HDR only, and the only compressed
/// one that is; BC4 and BC5 are data only).
[[nodiscard]] AYLO_RENDER_VULKAN_API vk::Format toVulkanFormat(contract::renderer::TextureFormat format,
                                                               contract::renderer::TextureEncoding encoding) noexcept;

}  // namespace aylo::render::vulkan::texture
