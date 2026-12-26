/*
** EPITECH PROJECT, 2026
** aylo
** File description:
** MeshDrawOrder
*/

#pragma once

#include <cstdint>
#include <glm/ext/vector_float3.hpp>
#include <optional>
#include <span>
#include <vector>

#include "aylo/contract/renderer/drawing/StaticMesh.hpp"
#include "aylo/contract/renderer/view/Frustum3D.hpp"
#include "render/vulkan/Export.hpp"

namespace aylo::render::vulkan::rendering {

/// @brief Where a picture of the 3D world is seen from, to sort its blended draws.
struct MeshViewpoint {
    glm::vec3 position{0.0F};                              ///< The camera, in the world.
    glm::vec3 forward{0.0F, 0.0F, -1.0F};                  ///< Where it looks, unit.
    bool perspective{true};                                ///< Farther is by distance (perspective) or along forward.
    std::optional<contract::renderer::Frustum3D> frustum;  ///< What it shows; none: every draw is drawn.
};

/// @brief One draw to order: where it is and whether it is blended.
struct MeshDrawKey {
    std::optional<contract::renderer::StaticMeshBounds> box;  ///< Its box, in the world; none: always drawn.
    glm::vec3 center{0.0F};                                   ///< The centre of its box, in the world.
    bool transparent{false};                                  ///< Blended: drawn after the opaque ones, back to front.
};

/// @return Whether something in @p box may be seen in @p frustum: false only when both are given and the box is
/// outside.
[[nodiscard]] AYLO_RENDER_VULKAN_API bool isSeen(const std::optional<contract::renderer::StaticMeshBounds>& box,
                                                 const std::optional<contract::renderer::Frustum3D>& frustum) noexcept;

/// @brief Fills @p order with the indices of @p draws in the order they are drawn: the opaque ones first, in their
/// order, then the blended ones from the farthest from @p viewpoint to the nearest (by distance for a perspective, by
/// depth along its forward for an orthographic camera); equal ones keep their order. The draws whose box is out of the
/// viewpoint's frustum are left out. @p order is reused, so a frame allocates nothing once it is big enough.
AYLO_RENDER_VULKAN_API void orderMeshDraws(std::span<const MeshDrawKey> draws, const MeshViewpoint& viewpoint,
                                           std::vector<std::uint32_t>& order);

}  // namespace aylo::render::vulkan::rendering
