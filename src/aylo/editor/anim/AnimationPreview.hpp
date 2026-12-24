/*
** EPITECH PROJECT, 2026
** aylo
** File description:
** AnimationPreview
*/

#pragma once

#include <glm/ext/vector_float3.hpp>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "aylo/ecs/entity/Entity.hpp"
#include "editor/Export.hpp"

namespace aylo::ecs {
class World;
}  // namespace aylo::ecs

namespace aylo::editor::anim {

/// @brief Where the Animation panel shows its model: far from anything a game places and from the prefab mode's
/// kIsolatedOrigin, so nothing else is in view of its camera.
inline constexpr glm::vec3 kPreviewOrigin{-1.0e5F, 0.0F, 1.0e5F};

/// @brief A model shown alone in the Animation panel, its clips played on demand: a model file, or the animated entity
/// of a capsule, spawned under an anchor at kPreviewOrigin.
/// @details Pure data and world edits, no ImGui, so tests drive it. The preview writes the animator's clip, time,
/// speed, loop and playing; a graph the capsule's animator has waits (`direct`).
struct AnimationPreview {
    std::string source;              ///< The file shown, from the assets folder.
    ecs::Entity anchor;              ///< At kPreviewOrigin; despawned with what is shown.
    ecs::Entity animated;            ///< The entity whose aylo.Animator plays; null: none was found.
    std::vector<std::string> clips;  ///< The clips of the animator's skeleton, in the file's order.
    std::string clip;                ///< The clip played; empty: the rest pose.
};

/// @brief Shows the model file @p path (glTF, FBX): an entity with its mesh and an animator of its skeleton.
/// @return The preview, or why it could not be made (@p error).
[[nodiscard]] AYLO_EDITOR_API std::optional<AnimationPreview> previewModel(ecs::World& world, std::string_view path,
                                                                           std::string& error);

/// @brief Shows the capsule file @p path: spawned under the anchor, its first entity with an aylo.Animator plays.
/// @return The preview, or why it could not be made (@p error): no such capsule, or one with no animator.
[[nodiscard]] AYLO_EDITOR_API std::optional<AnimationPreview> previewCapsule(ecs::World& world, std::string_view path,
                                                                             std::string& error);

/// @brief Despawns what the preview spawned.
AYLO_EDITOR_API void endPreview(ecs::World& world, const AnimationPreview& preview);

/// @return Whether the preview's entities are still there (Stop despawns what Play spawned).
[[nodiscard]] AYLO_EDITOR_API bool isAlive(const ecs::World& world, const AnimationPreview& preview);

/// @brief Fills the preview's clips from its skeleton's file, read now if it was not.
/// @return Why the file could not be read; empty when it was.
AYLO_EDITOR_API std::string readClips(ecs::World& world, AnimationPreview& preview);

/// @brief Plays the clip @p name from its start, looping as @p loop says, at @p speed; the animator's graph waits.
AYLO_EDITOR_API void playClip(ecs::World& world, AnimationPreview& preview, std::string_view name, bool loop,
                              float speed);

/// @brief Pauses (@p playing false) or plays on.
AYLO_EDITOR_API void setPlaying(ecs::World& world, const AnimationPreview& preview, bool playing);

/// @brief Puts the clip at @p seconds.
AYLO_EDITOR_API void scrub(ecs::World& world, const AnimationPreview& preview, float seconds);

/// @brief Sets how fast the clip plays (1: its speed) and whether it loops.
AYLO_EDITOR_API void setPace(ecs::World& world, const AnimationPreview& preview, float speed, bool loop);

/// @return The seconds into the clip played; 0 with none.
[[nodiscard]] AYLO_EDITOR_API float timeOf(const ecs::World& world, const AnimationPreview& preview);

/// @return Whether the clip plays (not paused).
[[nodiscard]] AYLO_EDITOR_API bool isPlaying(const ecs::World& world, const AnimationPreview& preview);

/// @return The length of the clip played, in seconds; 0 with none.
[[nodiscard]] AYLO_EDITOR_API float lengthOf(ecs::World& world, const AnimationPreview& preview);

}  // namespace aylo::editor::anim
