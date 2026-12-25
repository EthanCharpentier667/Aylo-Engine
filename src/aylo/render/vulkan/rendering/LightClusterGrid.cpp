/*
** EPITECH PROJECT, 2026
** aylo
** File description:
** LightClusterGrid
*/

#include "LightClusterGrid.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <glm/ext/vector_float4.hpp>
#include <glm/ext/vector_uint4.hpp>
#include <variant>

#include "aylo/contract/renderer/view/View3D.hpp"
#include "render/vulkan/rendering/FrameUniforms.hpp"

namespace aylo::render::vulkan::rendering {

namespace {

/// @brief A perspective's second slice starts no nearer than this part of its farthest distance: a near plane close to
/// the camera would otherwise take most slices for its first centimetres.
constexpr float kFirstSliceOfFar = 0.0005F;

}  // namespace

void setLightClusters(FrameUniforms& uniforms, const contract::renderer::Projection3D& projection,
                      std::uint32_t picture) noexcept {
    uniforms.clusterGrid = glm::uvec4{kLightClusterGrid, picture * kLightClusterCount * kLightClusterWords};
    constexpr auto kSlices = static_cast<float>(kLightClusterGrid.z);
    constexpr float kLeastDepth = 1e-4F;
    if (const auto* const perspective = std::get_if<contract::renderer::Perspective>(&projection)) {
        const float near = std::max(perspective->nearPlane, kLeastDepth);
        const float far = std::max(perspective->farPlane, near * 1.01F);
        const float start = std::max(near, far * kFirstSliceOfFar);
        uniforms.clusterDepth = glm::vec4{near, start, kSlices / std::log(far / start), far};
    } else if (const auto* const orthographic = std::get_if<contract::renderer::Orthographic3D>(&projection)) {
        const float near = orthographic->nearPlane;
        const float far = std::max(orthographic->farPlane, near + kLeastDepth);
        uniforms.clusterDepth = glm::vec4{near, near, kSlices / (far - near), far};
    }
}

}  // namespace aylo::render::vulkan::rendering
