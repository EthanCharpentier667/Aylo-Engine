/*
** EPITECH PROJECT, 2026
** aylo
** File description:
** World3DFormat
*/

#pragma once

#include <cstdint>
#include <vulkan/vulkan.hpp>

#include "render/vulkan/Export.hpp"

namespace aylo::render::vulkan::rendering {

/// @brief The format of the 3D world's depth buffer: supported as a depth attachment by every desktop GPU.
inline constexpr vk::Format kWorld3DDepthFormat = vk::Format::eD32Sfloat;

/// @brief What the 3D world is drawn into: every pipeline of its scope (the sky, the models, the lines) must be made
/// for the same.
struct World3DFormat {
    vk::Format color = vk::Format::eUndefined;                      ///< The scene's images.
    vk::Format depth = kWorld3DDepthFormat;                         ///< The depth buffer.
    vk::SampleCountFlagBits samples = vk::SampleCountFlagBits::e1;  ///< Samples per pixel (MSAA); 1: none.
};

/// @return The sample count to draw with when @p wanted are asked for and @p supported can be drawn into: 1, 2 or 4,
/// the highest supported that is not above @p wanted.
[[nodiscard]] AYLO_RENDER_VULKAN_API vk::SampleCountFlagBits chooseSampleCount(std::uint32_t wanted,
                                                                               vk::SampleCountFlags supported) noexcept;

}  // namespace aylo::render::vulkan::rendering
