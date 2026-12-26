/*
** EPITECH PROJECT, 2026
** aylo
** File description:
** Image
*/

#pragma once

#include <cstdint>
#include <vk_mem_alloc_raii.hpp>
#include <vulkan/vulkan_raii.hpp>

#include "Allocator.hpp"
#include "render/vulkan/Export.hpp"
#include "render/vulkan/core/Device.hpp"

namespace aylo::render::vulkan::memory {

/// @brief What an Image has besides one level of one layer.
struct ImageShape {
    std::uint32_t mipLevels = 1;  ///< Each half the one before.
    /// Samples per texel: more than 1 to be drawn into with MSAA and resolved, never sampled.
    vk::SampleCountFlagBits samples = vk::SampleCountFlagBits::e1;
    std::uint32_t layers = 1;  ///< Images of the same size: an array's, or the six faces of a cube.
    bool cube = false;         ///< Whether createView() makes cube views of it: 6 layers, a square extent.
};

/// @brief A 2D image, its memory and a view of it, allocated by the Allocator: textures, render targets...
///
/// @details One mip level and one layer unless asked for more (ImageShape), the color aspect (the depth aspect for a
/// depth format, a depth buffer), in device local memory (MemoryAccess::kGpuOnly). It starts in the UNDEFINED layout:
/// fill a texture with Uploader::upload(), which leaves it ready to be sampled.
/// @warning Destroy it before the Allocator and the Device, and only once the GPU is done with it (see
/// core::DeletionQueue).
class AYLO_RENDER_VULKAN_API Image {
  public:
    /// @param device Creates the view; must outlive the image.
    /// @param allocator Allocates the image and its memory; must outlive the image.
    /// @param extent Its size, in texels; neither side 0.
    /// @param format Its texel format, e.g. eR8G8B8A8Srgb.
    /// @param usage How it is used: eSampled, eColorAttachment... plus eTransferDst to receive an upload.
    /// @param shape Its mip levels, samples and layers.
    /// @throws std::invalid_argument If a side of @p extent is 0, or @p shape has no level or no layer.
    /// @throws vk::SystemError If the image, its memory or its view cannot be created.
    Image(const core::Device& device, const Allocator& allocator, vk::Extent2D extent, vk::Format format,
          vk::ImageUsageFlags usage, const ImageShape& shape = {});
    ~Image() = default;
    Image(const Image&) = delete;
    Image& operator=(const Image&) = delete;
    Image(Image&&) noexcept = default;
    Image& operator=(Image&&) noexcept = default;

    /// @return The Vulkan image and its allocation; *getImage() is the vk::Image to copy into or transition.
    [[nodiscard]] const vma::raii::Image& getImage() const noexcept { return _image; }
    /// @return The 2D view of its first layer, every level: to bind in a descriptor or use as an attachment.
    [[nodiscard]] const vk::raii::ImageView& getImageView() const noexcept { return _view; }
    /// @return A new view of every layer and level: e2DArray, or eCube for a cube (ImageShape::cube).
    /// @throws vk::SystemError If the view cannot be created.
    [[nodiscard]] vk::raii::ImageView createLayeredView(const core::Device& device, vk::ImageViewType type) const;
    /// @return Its size, in texels.
    [[nodiscard]] vk::Extent2D getExtent() const noexcept { return _extent; }
    /// @return Its texel format.
    [[nodiscard]] vk::Format getFormat() const noexcept { return _format; }
    /// @return Its mip levels.
    [[nodiscard]] std::uint32_t getMipLevels() const noexcept { return _mipLevels; }
    /// @return Its layers.
    [[nodiscard]] std::uint32_t getLayers() const noexcept { return _layers; }

  private:
    // The view is declared after the image, so it is destroyed before it.
    vma::raii::Image _image;    ///< The image and its memory, freed on destruction.
    vk::raii::ImageView _view;  ///< The view of its first layer.
    vk::Extent2D _extent;       ///< In texels.
    vk::Format _format;         ///< Texel format.
    std::uint32_t _mipLevels;   ///< Mip levels, 1 or more.
    std::uint32_t _layers;      ///< Layers, 1 or more.
};

}  // namespace aylo::render::vulkan::memory
