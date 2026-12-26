/*
** EPITECH PROJECT, 2026
** aylo
** File description:
** LightClusters
*/

#include "LightClusters.hpp"

#include <cstddef>
#include <cstdint>
#include <format>
#include <vulkan/vulkan_raii.hpp>

#include "light_clusters.comp.h"
#include "render/vulkan/core/Device.hpp"
#include "render/vulkan/memory/Allocator.hpp"
#include "render/vulkan/memory/Buffer.hpp"
#include "render/vulkan/pipeline/PipelineLayout.hpp"
#include "render/vulkan/pipeline/ShaderCache.hpp"
#include "render/vulkan/rendering/LightClusterGrid.hpp"
#include "render/vulkan/rendering/StaticMeshPass.hpp"

namespace aylo::render::vulkan::rendering {

namespace {

/// @brief Threads of a workgroup: local_size_x of light_clusters.comp, one per cluster.
constexpr std::uint32_t kWorkgroupSize = 64;
static_assert(kLightClusterCount % kWorkgroupSize == 0, "Every thread has its cluster");

/// @brief The bytes of the clusters of a frame's pictures.
constexpr vk::DeviceSize kBufferSize =
    vk::DeviceSize{kLightClusterPictures} * kLightClusterCount * kLightClusterWords * sizeof(std::uint32_t);

}  // namespace

LightClusters::LightClusters(const core::Device& device, const memory::Allocator& allocator,
                             pipeline::ShaderCache& shaders, const pipeline::PipelineLayout& layout,
                             const vk::raii::PipelineCache* cache, std::size_t framesInFlight)
    : _pipeline{device, shaders.get("light_clusters.comp", aylo_shader_light_clusters_comp), layout, nullptr, cache} {
    device.setName(*_pipeline.getPipeline(), "Light clusters pipeline");
    _buffers.reserve(framesInFlight);
    for (std::size_t frame = 0; frame < framesInFlight; ++frame) {
        const memory::Buffer& buffer = _buffers.emplace_back(
            allocator, kBufferSize, vk::BufferUsageFlagBits::eStorageBuffer, memory::Allocator::MemoryAccess::kGpuOnly);
        device.setName(*buffer.getBuffer(), std::format("Frame {} light clusters", frame));
    }
}

void LightClusters::record(const vk::raii::CommandBuffer& commandBuffer, vk::DescriptorSet set) const {
    _pipeline.bind(commandBuffer);
    commandBuffer.bindDescriptorSets(vk::PipelineBindPoint::eCompute, *_pipeline.getLayout().getLayout(), kMeshDrawSet,
                                     set, {});
    commandBuffer.dispatch(kLightClusterCount / kWorkgroupSize, 1, 1);
    const vk::MemoryBarrier2 written{
        vk::PipelineStageFlagBits2::eComputeShader, vk::AccessFlagBits2::eShaderStorageWrite,
        vk::PipelineStageFlagBits2::eFragmentShader, vk::AccessFlagBits2::eShaderStorageRead};
    commandBuffer.pipelineBarrier2(vk::DependencyInfo{}.setMemoryBarriers(written));
}

}  // namespace aylo::render::vulkan::rendering
