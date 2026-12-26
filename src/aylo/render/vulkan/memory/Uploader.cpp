/*
** EPITECH PROJECT, 2026
** aylo
** File description:
** Uploader
*/

#include "Uploader.hpp"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <exception>
#include <format>
#include <iostream>
#include <span>
#include <stdexcept>
#include <vector>
#include <vulkan/vulkan_format_traits.hpp>
#include <vulkan/vulkan_raii.hpp>

#include "Allocator.hpp"
#include "Buffer.hpp"
#include "Image.hpp"
#include "render/vulkan/core/Device.hpp"
#include "render/vulkan/rendering/DynamicRendering.hpp"

namespace aylo::render::vulkan::memory {

namespace {

/// @brief Stages that may use an uploaded buffer after its copy: vertex and index fetching, the shaders, and another
/// copy into it (two uploads to the same buffer in one batch must not run in any order).
constexpr vk::PipelineStageFlags2 kAfterCopyStages =
    vk::PipelineStageFlagBits2::eVertexAttributeInput | vk::PipelineStageFlagBits2::eIndexInput |
    vk::PipelineStageFlagBits2::eVertexShader | vk::PipelineStageFlagBits2::eFragmentShader |
    vk::PipelineStageFlagBits2::eComputeShader | vk::PipelineStageFlagBits2::eCopy;

/// @brief How those stages may use it: read as vertices, indices, uniforms or storage, or written by a copy.
constexpr vk::AccessFlags2 kAfterCopyAccesses =
    vk::AccessFlagBits2::eVertexAttributeRead | vk::AccessFlagBits2::eIndexRead | vk::AccessFlagBits2::eUniformRead |
    vk::AccessFlagBits2::eShaderStorageRead | vk::AccessFlagBits2::eTransferWrite;

/// @brief Before an image's copy: its contents are discarded (UNDEFINED), and the copy writes it.
constexpr rendering::ImageTransition kToTransferDst{
    .oldLayout = vk::ImageLayout::eUndefined,
    .newLayout = vk::ImageLayout::eTransferDstOptimal,
    .srcStage = vk::PipelineStageFlagBits2::eNone,
    .srcAccess = vk::AccessFlagBits2::eNone,
    .dstStage = vk::PipelineStageFlagBits2::eCopy,
    .dstAccess = vk::AccessFlagBits2::eTransferWrite,
};

/// @brief After an image's copy: the vertex, fragment and compute shaders of every later submission sample it.
constexpr rendering::ImageTransition kTransferDstToShaderRead{
    .oldLayout = vk::ImageLayout::eTransferDstOptimal,
    .newLayout = vk::ImageLayout::eShaderReadOnlyOptimal,
    .srcStage = vk::PipelineStageFlagBits2::eCopy,
    .srcAccess = vk::AccessFlagBits2::eTransferWrite,
    .dstStage = vk::PipelineStageFlagBits2::eVertexShader | vk::PipelineStageFlagBits2::eFragmentShader |
                vk::PipelineStageFlagBits2::eComputeShader,
    .dstAccess = vk::AccessFlagBits2::eShaderSampledRead,
};

/// @brief Where each level of an image is in the texels to upload.
struct LevelCopies {
    std::vector<vk::BufferImageCopy> regions;  ///< One a level, every layer.
    vk::DeviceSize size = 0;                   ///< Bytes of all of them.
};

/// @return The copies of every level of @p image from texels tightly packed, the largest level first.
LevelCopies copiesOf(const Image& image) {
    const std::array<std::uint8_t, 3> block = vk::blockExtent(image.getFormat());
    const vk::DeviceSize blockBytes = vk::blockSize(image.getFormat());
    const vk::Extent2D extent = image.getExtent();
    LevelCopies copies;
    copies.regions.reserve(image.getMipLevels());
    for (std::uint32_t level = 0; level < image.getMipLevels(); ++level) {
        const std::uint32_t width = std::max(1U, extent.width >> level);
        const std::uint32_t height = std::max(1U, extent.height >> level);
        copies.regions.push_back(vk::BufferImageCopy{}
                                     .setBufferOffset(copies.size)
                                     .setImageSubresource(vk::ImageSubresourceLayers{vk::ImageAspectFlagBits::eColor,
                                                                                     level, 0, image.getLayers()})
                                     .setImageExtent(vk::Extent3D{width, height, 1}));
        const vk::DeviceSize across = (width + block.at(0) - 1U) / block.at(0);
        const vk::DeviceSize down = (height + block.at(1) - 1U) / block.at(1);
        copies.size += across * down * blockBytes * image.getLayers();
    }
    return copies;
}

}  // namespace

Uploader::Uploader(const core::Device& device, const Allocator& allocator)
    : _device{&device},
      _allocator{&allocator},
      _commandPool{device, device.getGraphicsQueue().family},
      _commandBuffer{_commandPool.allocate()},
      _fence{device} {
    device.setName(*_commandPool.getPool(), "Upload command pool");
    device.setName(*_commandBuffer.getCommandBuffer(), "Upload command buffer");
    device.setName(*_fence.getFence(), "Upload fence");
}

Uploader::~Uploader() {
    try {
        flush();
    } catch (const std::exception& error) {
        std::cerr << "[Uploader] Pending uploads failed at destruction: " << error.what() << '\n';
    }
}

void Uploader::upload(std::span<const std::byte> data, Buffer& destination, vk::DeviceSize offset) {
    if (data.empty()) {
        return;
    }
    if (offset > destination.getSize() || data.size() > destination.getSize() - offset) {
        throw std::out_of_range(
            std::format("Uploader: upload out of range: {} + {} > {}", offset, data.size(), destination.getSize()));
    }
    if (destination.isHostVisible()) {
        destination.write(data, offset);
        return;
    }

    Buffer& staging = _stagingBuffers.emplace_back(*_allocator, data.size(), vk::BufferUsageFlagBits::eTransferSrc,
                                                   Allocator::MemoryAccess::kStaging);
    _device->setName(*staging.getBuffer(), "Staging buffer");
    staging.write(data);

    beginRecording();
    const vk::raii::CommandBuffer& commandBuffer = _commandBuffer.getCommandBuffer();
    commandBuffer.copyBuffer(*staging.getBuffer(), *destination.getBuffer(),
                             vk::BufferCopy{}.setSrcOffset(0).setDstOffset(offset).setSize(data.size()));
    const auto barrier = vk::BufferMemoryBarrier2{}
                             .setSrcStageMask(vk::PipelineStageFlagBits2::eCopy)
                             .setSrcAccessMask(vk::AccessFlagBits2::eTransferWrite)
                             .setDstStageMask(kAfterCopyStages)
                             .setDstAccessMask(kAfterCopyAccesses)
                             .setSrcQueueFamilyIndex(vk::QueueFamilyIgnored)
                             .setDstQueueFamilyIndex(vk::QueueFamilyIgnored)
                             .setBuffer(*destination.getBuffer())
                             .setOffset(offset)
                             .setSize(data.size());
    commandBuffer.pipelineBarrier2(vk::DependencyInfo{}.setBufferMemoryBarriers(barrier));
}

void Uploader::upload(std::span<const std::byte> texels, Image& destination) {
    const vk::Extent2D extent = destination.getExtent();
    const LevelCopies copies = copiesOf(destination);
    if (texels.size() != copies.size) {
        throw std::invalid_argument(std::format("Uploader: {} bytes for a {}x{} {} image of {} bytes", texels.size(),
                                                extent.width, extent.height, vk::to_string(destination.getFormat()),
                                                copies.size));
    }

    Buffer& staging = _stagingBuffers.emplace_back(*_allocator, copies.size, vk::BufferUsageFlagBits::eTransferSrc,
                                                   Allocator::MemoryAccess::kStaging);
    _device->setName(*staging.getBuffer(), "Staging buffer");
    staging.write(texels);

    beginRecording();
    const vk::raii::CommandBuffer& commandBuffer = _commandBuffer.getCommandBuffer();
    const vk::Image image = *destination.getImage();
    rendering::transitionImage(commandBuffer, image, kToTransferDst);
    commandBuffer.copyBufferToImage(*staging.getBuffer(), image, vk::ImageLayout::eTransferDstOptimal, copies.regions);
    rendering::transitionImage(commandBuffer, image, kTransferDstToShaderRead);
}

void Uploader::flush() {
    if (!_recording) {
        return;
    }
    _commandBuffer.end();
    _recording = false;

    const vk::CommandBufferSubmitInfo commandBufferInfo{*_commandBuffer.getCommandBuffer()};
    _device->getGraphicsQueue().handle.submit2(vk::SubmitInfo2{}.setCommandBufferInfos(commandBufferInfo),
                                               *_fence.getFence());
    _fence.wait();
    _fence.reset();
    _stagingBuffers.clear();
    _commandPool.reset();
}

void Uploader::beginRecording() {
    if (!_recording) {
        _commandBuffer.begin();
        _recording = true;
    }
}

}  // namespace aylo::render::vulkan::memory
