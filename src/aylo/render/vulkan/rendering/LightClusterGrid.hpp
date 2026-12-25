/*
** EPITECH PROJECT, 2026
** aylo
** File description:
** LightClusterGrid
*/

#ifndef AYLO_RENDER_VULKAN_RENDERING_LIGHTCLUSTERGRID_HPP
#define AYLO_RENDER_VULKAN_RENDERING_LIGHTCLUSTERGRID_HPP

#include <cstddef>
#include <cstdint>
#include <glm/ext/vector_uint3.hpp>

#include "aylo/contract/renderer/drawing/Light3D.hpp"
#include "aylo/contract/renderer/view/View3D.hpp"
#include "render/vulkan/Export.hpp"
#include "render/vulkan/rendering/FrameUniforms.hpp"

namespace aylo::render::vulkan::rendering {

/// @brief The clusters of a picture: tiles across and down the screen, then slices of depth.
inline constexpr glm::uvec3 kLightClusterGrid{16, 9, 24};
/// @brief The clusters of a picture.
inline constexpr std::uint32_t kLightClusterCount = kLightClusterGrid.x * kLightClusterGrid.y * kLightClusterGrid.z;
/// @brief The words of a cluster, one bit per light: AYLO_CLUSTER_WORDS of the shaders ABI's common.glsl.
inline constexpr std::uint32_t kLightClusterWords = 8;
/// @brief The pictures of the 3D world a frame draws at most, each with its clusters: the scene and the preview.
inline constexpr std::uint32_t kLightClusterPictures = 2;

static_assert(std::size_t{kLightClusterWords} * 32 == contract::renderer::kMaxLights3D,
              "A cluster has one bit per light");

/// @brief Sets how @p uniforms' picture is cut in clusters: picture number @p picture of its frame (below
/// kLightClusterPictures), seen through @p projection.
/// @details The slices get deeper with the distance for a perspective, as what they show gets smaller, and are all as
/// deep for an orthographic projection.
AYLO_RENDER_VULKAN_API void setLightClusters(FrameUniforms& uniforms,
                                             const contract::renderer::Projection3D& projection,
                                             std::uint32_t picture) noexcept;

}  // namespace aylo::render::vulkan::rendering

#endif  // AYLO_RENDER_VULKAN_RENDERING_LIGHTCLUSTERGRID_HPP
