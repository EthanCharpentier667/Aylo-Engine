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
#include <vulkan/vulkan_raii.hpp>

#include "aylo/contract/renderer/drawing/StaticMesh.hpp"
#include "aylo/contract/renderer/view/Frustum3D.hpp"
#include "render/vulkan/Export.hpp"

namespace aylo::render::vulkan::rendering {

/// @brief Where a picture of the 3D world is seen from: what it shows, and how to sort its blended draws.
struct MeshViewpoint {
    glm::vec3 position{0.0F};                              ///< The camera, in the world.
    glm::vec3 forward{0.0F, 0.0F, -1.0F};                  ///< Where it looks, unit.
    bool perspective{true};                                ///< Farther is by distance (perspective) or along forward.
    std::optional<contract::renderer::Frustum3D> frustum;  ///< What it shows; none: every draw is drawn.
};

/// @brief What a draw binds: the draws that bind the same are the instances of one call.
struct MeshBinding {
    const void* mesh = nullptr;      ///< Its mesh.
    std::uint32_t part{0};           ///< Which of its parts.
    const void* pipeline = nullptr;  ///< Its game material's pipeline; null: the built-in one of the part.
    vk::DescriptorSet material;      ///< Its game material's set.

    [[nodiscard]] bool operator==(const MeshBinding& other) const noexcept = default;
};

/// @brief One draw to order.
struct MeshDrawKey {
    std::optional<contract::renderer::StaticMeshBounds> box;  ///< Its box, in the world; none: always drawn.
    glm::vec3 center{0.0F};                                   ///< The centre of its box, in the world.
    bool transparent{false};                                  ///< Blended: drawn after the opaque ones, back to front.
    bool castsShadow{true};                                   ///< Whether it is drawn into the shadow maps.
    bool keepsPlace{false};  ///< Opaque: drawn after all those before it and before all those after it, as what it
                             ///< looks like depends on them (a background drawn without the depth test).
    std::uint32_t layer{0};  ///< The pass of its model: 0 the model, 1 its material's next pass... Drawn in order.
    MeshBinding binding;     ///< What it binds.
};

/// @brief One instanced call: `count` draws whose indices start at `first` in the list it was made with.
struct MeshBatch {
    std::uint32_t first{0};  ///< Its first instance.
    std::uint32_t count{0};  ///< How many.

    [[nodiscard]] bool operator==(const MeshBatch& other) const noexcept = default;
};

/// @return Whether something in @p box may be seen in @p frustum: false only when both are given and the box is
/// outside.
[[nodiscard]] AYLO_RENDER_VULKAN_API bool isSeen(const std::optional<contract::renderer::StaticMeshBounds>& box,
                                                 const std::optional<contract::renderer::Frustum3D>& frustum) noexcept;

/// @brief The indices of a frame's draws, in an order every picture of it starts from.
struct MeshDrawOrder {
    /// The opaque draws, those of one binding next to each other, in the order the bindings came. The depth test makes
    /// their order free, but for a layer, which is drawn after the ones below it, and a draw that keeps its place.
    std::vector<std::uint32_t> opaque;
    std::vector<std::uint32_t> blended;  ///< The blended draws, as they came.
};

/// @brief Orders @p draws into @p order, reused from one frame to the next. Once per frame.
AYLO_RENDER_VULKAN_API void orderMeshDraws(std::span<const MeshDrawKey> draws, MeshDrawOrder& order);

/// @brief Makes the calls of a picture seen from @p viewpoint: the opaque draws in @p order, then the blended ones from
/// the farthest to the nearest (by distance for a perspective, by depth along its forward for an orthographic camera;
/// equal ones keep their order), without those out of its frustum. Draws that follow each other with one binding are
/// one call. The draws' indices are added to @p instances, and @p batches is replaced by the calls into it.
AYLO_RENDER_VULKAN_API void batchPicture(std::span<const MeshDrawKey> draws, const MeshDrawOrder& order,
                                         const MeshViewpoint& viewpoint, std::vector<std::uint32_t>& instances,
                                         std::vector<MeshBatch>& batches);

/// @brief Makes the calls of a shadow map that covers @p covered, as batchPicture(): the opaque draws that cast
/// shadows.
AYLO_RENDER_VULKAN_API void batchCasters(std::span<const MeshDrawKey> draws, const MeshDrawOrder& order,
                                         const contract::renderer::Frustum3D& covered,
                                         std::vector<std::uint32_t>& instances, std::vector<MeshBatch>& batches);

}  // namespace aylo::render::vulkan::rendering
