/*
** EPITECH PROJECT, 2026
** aylo
** File description:
** LightClusters
*/

#ifndef AYLO_RENDER_VULKAN_RENDERING_LIGHTCLUSTERS_HPP
#define AYLO_RENDER_VULKAN_RENDERING_LIGHTCLUSTERS_HPP

#include <cstddef>
#include <vector>
#include <vulkan/vulkan_raii.hpp>

#include "render/vulkan/Export.hpp"
#include "render/vulkan/core/Device.hpp"
#include "render/vulkan/memory/Allocator.hpp"
#include "render/vulkan/memory/Buffer.hpp"
#include "render/vulkan/pipeline/ComputePipeline.hpp"
#include "render/vulkan/pipeline/PipelineLayout.hpp"
#include "render/vulkan/pipeline/ShaderCache.hpp"

namespace aylo::render::vulkan::rendering {

/// @brief Sorts the frame's lights by the part of the picture they reach (clustered forward shading), so that a lit
/// pixel only goes through those of its own part.
///
/// @details What the camera sees is cut in clusters (LightClusterGrid.hpp): shaders/light_clusters.comp writes, for
/// each, one bit per light of the frame. It reads the frame's uniforms (set 0) and its lights, and writes its clusters,
/// both in the set of the mesh draws (kMeshDrawSet) the lit shaders read them from.
/// @warning Destroy it before the Device and the Allocator.
class AYLO_RENDER_VULKAN_API LightClusters {
  public:
    /// @param layout The static mesh layout (sets 0 to 3); must outlive this object.
    /// @throws vk::SystemError If the pipeline or a buffer cannot be created.
    LightClusters(const core::Device& device, const memory::Allocator& allocator, pipeline::ShaderCache& shaders,
                  const pipeline::PipelineLayout& layout, const vk::raii::PipelineCache* cache,
                  std::size_t framesInFlight);
    ~LightClusters() = default;
    LightClusters(const LightClusters&) = delete;
    LightClusters& operator=(const LightClusters&) = delete;
    LightClusters(LightClusters&&) = delete;
    LightClusters& operator=(LightClusters&&) = delete;

    /// @return The clusters of frame @p frameIndex, of all its pictures.
    /// @throws std::out_of_range If @p frameIndex is not lower than the number of frames in flight.
    [[nodiscard]] const memory::Buffer& getBuffer(std::size_t frameIndex) const { return _buffers.at(frameIndex); }

    /// @brief Records the pass that fills the clusters of one picture, before its rendering scope, ready to be read by
    /// its shaders. Set 0 must be bound for compute, with the picture's uniforms (setLightClusters()).
    /// @param set The frame's set of mesh draws, with its lights and getBuffer().
    void record(const vk::raii::CommandBuffer& commandBuffer, vk::DescriptorSet set) const;

  private:
    pipeline::ComputePipeline _pipeline;   ///< shaders/light_clusters.comp.
    std::vector<memory::Buffer> _buffers;  ///< One per frame in flight, only the GPU's.
};

}  // namespace aylo::render::vulkan::rendering

#endif  // AYLO_RENDER_VULKAN_RENDERING_LIGHTCLUSTERS_HPP
