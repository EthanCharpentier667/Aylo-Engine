/*
** EPITECH PROJECT, 2026
** aylo
** File description:
** Image
*/

#include "Image.hpp"

#include <cstdint>
#include <stdexcept>
#include <vk_mem_alloc_raii.hpp>
#include <vulkan/vulkan_raii.hpp>

#include "Allocator.hpp"
#include "render/vulkan/core/Device.hpp"

namespace aylo::render::vulkan::memory {

namespace {

/// @return A 2D image of @p extent, after checking it.
/// @throws std::invalid_argument If a side of @p extent is 0, which Vulkan does not allow.
vma::raii::Image createImage(const Allocator& allocator, vk::Extent2D extent, vk::Format format,
                             vk::ImageUsageFlags usage, std::uint32_t mipLevels, vk::SampleCountFlagBits samples) {
    if (extent.width == 0 || extent.height == 0) {
        throw std::invalid_argument("Image extent must not be 0");
    }
    if (mipLevels == 0) {
        throw std::invalid_argument("Image must have a mip level");
    }
    return allocator.createImage(vk::ImageCreateInfo{}
                                     .setImageType(vk::ImageType::e2D)
                                     .setFormat(format)
                                     .setExtent(vk::Extent3D{extent, 1})
                                     .setMipLevels(mipLevels)
                                     .setArrayLayers(1)
                                     .setSamples(samples)
                                     .setTiling(vk::ImageTiling::eOptimal)
                                     .setUsage(usage)
                                     .setSharingMode(vk::SharingMode::eExclusive)
                                     .setInitialLayout(vk::ImageLayout::eUndefined));
}

/// @return The aspect a view of an image of @p format sees: depth for the depth formats, color otherwise.
vk::ImageAspectFlags aspectOf(vk::Format format) {
    switch (format) {
        case vk::Format::eD16Unorm:
        case vk::Format::eD32Sfloat:
        case vk::Format::eX8D24UnormPack32:
            return vk::ImageAspectFlagBits::eDepth;
        default:
            return vk::ImageAspectFlagBits::eColor;
    }
}

/// @return A view of every texel of @p image, of the aspect its format has.
vk::raii::ImageView createView(const core::Device& device, vk::Image image, vk::Format format,
                               std::uint32_t mipLevels) {
    return vk::raii::ImageView{
        device.getDevice(), vk::ImageViewCreateInfo{}
                                .setImage(image)
                                .setViewType(vk::ImageViewType::e2D)
                                .setFormat(format)
                                .setSubresourceRange(vk::ImageSubresourceRange{aspectOf(format), 0, mipLevels, 0, 1})};
}

}  // namespace

Image::Image(const core::Device& device, const Allocator& allocator, vk::Extent2D extent, vk::Format format,
             vk::ImageUsageFlags usage, std::uint32_t mipLevels, vk::SampleCountFlagBits samples)
    : _image{createImage(allocator, extent, format, usage, mipLevels, samples)},
      _view{createView(device, *_image, format, mipLevels)},
      _extent{extent},
      _format{format},
      _mipLevels{mipLevels} {}

}  // namespace aylo::render::vulkan::memory
