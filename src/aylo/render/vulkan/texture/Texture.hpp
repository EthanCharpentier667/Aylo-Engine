/*
** EPITECH PROJECT, 2026
** aylo
** File description:
** Texture
*/

#pragma once

#include <vulkan/vulkan_raii.hpp>

#include "aylo/contract/renderer/drawing/Texture.hpp"
#include "render/vulkan/memory/Image.hpp"

namespace aylo::render::vulkan::texture {

/// @brief A texture of the renderer, behind a contract::renderer::TextureId: its image, how it is sampled,
/// and the descriptor set that hands both to the shaders.
struct Texture {
    memory::Image image;                   ///< In SHADER_READ_ONLY_OPTIMAL once uploaded.
    contract::renderer::TextureDesc desc;  ///< Its size, format, filter and repeat mode (the sampler to use).
    vk::raii::DescriptorSet set;           ///< Set 1: its first layer and its sampler, at binding 0.
    vk::raii::ImageView array{nullptr};    ///< Every layer, for a `sampler2DArray`; none if it is kFlat.
    vk::raii::ImageView cube{nullptr};     ///< The six faces, for a `samplerCube`; none unless it is kCube.

    /// @return How a sampler of @p layout reads it: its first layer for `sampler2D`, null if it cannot.
    [[nodiscard]] vk::ImageView viewAs(contract::renderer::TextureLayout layout) const noexcept {
        switch (layout) {
            case contract::renderer::TextureLayout::kFlat:
                return *image.getImageView();
            case contract::renderer::TextureLayout::kArray:
                return *array;
            case contract::renderer::TextureLayout::kCube:
                return *cube;
        }
        return {};
    }
};

}  // namespace aylo::render::vulkan::texture
