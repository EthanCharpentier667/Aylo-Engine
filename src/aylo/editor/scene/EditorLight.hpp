/*
** EPITECH PROJECT, 2026
** aylo
** File description:
** EditorLight
*/

#pragma once

#include <cstdint>
#include <glm/ext/vector_float3.hpp>
#include <optional>

#include "aylo/contract/renderer/view/ScenePreview.hpp"
#include "aylo/ecs/entity/Entity.hpp"
#include "editor/Export.hpp"

namespace aylo::ecs {
class World;
}  // namespace aylo::ecs

namespace aylo::editor::scene {

/// @brief When the editor lights what its panels show instead of the world's own lights.
enum class EditorLightMode : std::uint8_t {
    kAuto,    ///< While the world has no light of its own: without one, what is lit is black.
    kAlways,  ///< Whatever lights the world has.
    kNever,   ///< Never: the panels show the light of the game.
};

/// @brief The editor's own light, a sun and an ambient light: for the Scene panel, the Actor tabs and the Animation
/// panel, never for the game nor for the picture of one of its cameras.
struct AYLO_EDITOR_API EditorLight {
    EditorLightMode mode{EditorLightMode::kAuto};  ///< When it is used.
    float heading{35.0F};                          ///< Where the sun is around the vertical axis, in degrees.
    float height{50.0F};                           ///< How high it is over the horizon, in degrees: 90 is the zenith.
    glm::vec3 color{1.0F, 0.97F, 0.92F};           ///< The sun's colour, linear.
    float intensity{2.5F};                         ///< The sun's intensity, in lux.
    glm::vec3 ambient{0.3F, 0.32F, 0.36F};         ///< The light that reaches every surface, linear.
    bool shadows{true};                            ///< Whether the sun casts shadows.

    [[nodiscard]] bool operator==(const EditorLight& other) const = default;
    /// @return It, as the renderer takes it.
    [[nodiscard]] contract::renderer::PreviewLighting lighting() const;
};

/// @return Whether something lights what a panel shows of the 3D world: a directional Light3D or an Environment3D that
/// gives light, wherever they are, or another Light3D near what is shown.
/// @param actor The anchor of an actor shown alone, which only the lights under it are near; nothing: the scene.
/// @param isolated For the scene: the anchor of an actor shown alone, whose lights are far from it; nothing: none is.
[[nodiscard]] AYLO_EDITOR_API bool isLit(const ecs::World& world, std::optional<ecs::Entity> actor,
                                         std::optional<ecs::Entity> isolated = std::nullopt);

/// @return What lights a panel's picture of the 3D world instead of the world's lights; nothing: they do. The
/// parameters are isLit()'s.
[[nodiscard]] AYLO_EDITOR_API std::optional<contract::renderer::PreviewLighting> lightingOf(
    const EditorLight& light, const ecs::World& world, std::optional<ecs::Entity> actor,
    std::optional<ecs::Entity> isolated = std::nullopt);

}  // namespace aylo::editor::scene
