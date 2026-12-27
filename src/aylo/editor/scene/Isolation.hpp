/*
** EPITECH PROJECT, 2026
** aylo
** File description:
** Isolation
*/

#pragma once

#include <glm/ext/vector_float2.hpp>
#include <glm/ext/vector_float3.hpp>
#include <optional>
#include <string>

#include "SceneCamera.hpp"
#include "aylo/ecs/entity/Entity.hpp"
#include "editor/Export.hpp"
#include "plugins/capsule/Capsule.hpp"

namespace aylo::ecs {
class World;
}  // namespace aylo::ecs

namespace aylo::editor::scene {

/// @brief Where a capsule opened alone is spawned: far from anything a game places, so nothing else is in view, and
/// near enough that a float still places it to a hundredth of a unit.
inline constexpr glm::vec2 kIsolatedOrigin{1.0e5F, 1.0e5F};

/// @brief The same in the 3D world, on its ground (y = 0): a unit is a metre there, so nearer, for a float to place a
/// model to two millimetres.
inline constexpr glm::vec3 kIsolatedOrigin3D{2.0e4F, 0.0F, 2.0e4F};

/// @brief A capsule shown alone, as a prefab is in its own mode: spawned under an anchor at kIsolatedOrigin and
/// kIsolatedOrigin3D, where the editor's preview (IRenderer::setScenePreview()) looks at it, while the game's camera
/// goes on showing the game. The capsule's own values do not change: the anchor holds the offset, so a respawn (an
/// edit) keeps it isolated.
struct Isolation {
    plugins::capsule::CapsuleId capsule;  ///< The capsule shown.
    ecs::Entity anchor;                   ///< Its root's parent, at the isolated origins; despawned with it.
    ecs::Entity root;                     ///< The capsule's root.
};

/// @brief Spawns the capsule @p id alone, under its anchor.
/// @return The isolation, or why the capsule could not be spawned.
[[nodiscard]] AYLO_EDITOR_API std::optional<Isolation> isolate(ecs::World& world, plugins::capsule::CapsuleId id,
                                                               std::string& error);

/// @return Where the capsule's root is in the world (its GlobalTransform2D): what the preview looks at.
[[nodiscard]] AYLO_EDITOR_API glm::vec2 centerOf(const ecs::World& world, const Isolation& isolation);

/// @brief What the tab of an actor sees it through.
struct ActorView {
    SceneCamera camera;  ///< Its camera, in the world: at kIsolatedOrigin or kIsolatedOrigin3D.
    bool framed{false};  ///< Whether it was put in front of the actor: until its models are loaded, it is not.
};

/// @brief Puts @p view in front of the actor @p isolation shows, once: in the 2D world or the 3D one, as the actor is,
/// and far enough to see it whole in 3D. Called each frame until the actor is placed and its models are loaded.
AYLO_EDITOR_API void frameActor(const ecs::World& world, const Isolation& isolation, ActorView& view);

/// @brief Despawns what isolate() spawned: the capsule goes with its anchor.
AYLO_EDITOR_API void endIsolation(ecs::World& world, const Isolation& isolation);

}  // namespace aylo::editor::scene
