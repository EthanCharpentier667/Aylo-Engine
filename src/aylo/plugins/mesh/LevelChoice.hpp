/*
** EPITECH PROJECT, 2026
** aylo
** File description:
** LevelChoice
*/

#pragma once

#include <cstddef>
#include <glm/ext/vector_float3.hpp>
#include <span>
#include <unordered_map>

#include "aylo/contract/renderer/view/View3D.hpp"
#include "aylo/ecs/entity/Entity.hpp"
#include "aylo/ecs/resource/ResourceTraits.hpp"
#include "plugins/mesh/Export.hpp"

namespace aylo::plugins::mesh {

/// @brief How much bigger than the size it left a more detailed level at a model must get to go back to it, so one that
/// stays around that size does not blink between the two.
inline constexpr float kLevelHysteresis = 1.1F;

/// @return The size under which the level after @p level is drawn when neither the file nor the entity says: 0.3, then
/// a third of it at each level.
[[nodiscard]] AYLO_PLUGIN_MESH_API float defaultLevelSize(std::size_t level) noexcept;

/// @return The share of the height of @p view that something @p length long at @p center takes: 1 when it goes from the
/// bottom to the top, infinite around the camera of a perspective view.
[[nodiscard]] AYLO_PLUGIN_MESH_API float sizeInView(const contract::renderer::View3D& view, const glm::vec3& center,
                                                    float length) noexcept;

/// @return The level to draw a model of size @p size (sizeInView()) at: 0 for the model itself, up to @p lower, its
/// number of lower levels; or @p lower + 1 for nothing.
/// @param sizes Per level, the size under which the next one is drawn; a missing one is the default. After the last
/// level, nothing is drawn under a given size, and there is no default.
/// @param previous The level it was drawn at: a more detailed one is taken only kLevelHysteresis past its size.
[[nodiscard]] AYLO_PLUGIN_MESH_API std::size_t chooseLevel(float size, std::span<const float> sizes, std::size_t lower,
                                                           std::size_t previous) noexcept;

/// @brief The level each model was drawn at in the last frame, for chooseLevel(), as a resource only the MeshPlugin
/// uses; one that is not listed was drawn at 0.
/// @details Its moves are declared noexcept: MSVC's std::unordered_map may throw when moved, and a resource must not.
struct DrawnLevels {
    DrawnLevels() = default;
    ~DrawnLevels() = default;
    DrawnLevels(const DrawnLevels& other) = delete;
    DrawnLevels& operator=(const DrawnLevels& other) = delete;
    DrawnLevels(DrawnLevels&& other) noexcept = default;
    DrawnLevels& operator=(DrawnLevels&& other) noexcept = default;

    std::unordered_map<ecs::Entity, std::size_t> levels;  ///< By entity.
};

AYLO_ECS_RESOURCE(DrawnLevels, "aylo.DrawnMeshLevels");
}  // namespace aylo::plugins::mesh
