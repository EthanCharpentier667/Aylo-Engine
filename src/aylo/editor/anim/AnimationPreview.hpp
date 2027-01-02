/*
** EPITECH PROJECT, 2026
** aylo
** File description:
** AnimationPreview
*/

#pragma once

#include <cstddef>
#include <glm/ext/vector_float3.hpp>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "aylo/ecs/entity/Entity.hpp"
#include "core/asset/AssetId.hpp"
#include "editor/Export.hpp"
#include "plugins/animation/AnimGraph.hpp"

namespace aylo::ecs {
class World;
}  // namespace aylo::ecs

namespace aylo::plugins::animation {
struct Animator;
}  // namespace aylo::plugins::animation

namespace aylo::editor::anim {

/// @brief Where the Animation panel shows its model: far from anything a game places and from the prefab mode's
/// kIsolatedOrigin3D, so nothing else is in view of its camera, and as near as it is, so a float places it as well.
inline constexpr glm::vec3 kPreviewOrigin{-2.0e4F, 0.0F, 2.0e4F};

/// @brief The clips of a file, or why they could not be read.
struct FileClips {
    std::vector<std::string> names;  ///< In the file's order.
    std::string error;               ///< Why there is none; empty when the file was read.
};

/// @return The clips of the file @p path (glTF, FBX) of the assets, read now if it was not.
[[nodiscard]] AYLO_EDITOR_API FileClips clipsOf(ecs::World& world, std::string_view path);

/// @brief The clips of another file than the model's, offered with its own: a character's animations are often apart.
struct AddedClips {
    std::string file;                ///< The file, from the assets folder.
    std::vector<std::string> names;  ///< Its clips, in the file's order.
};

/// @brief A model shown alone in the Animation panel, its clips played on demand: a model file, or the animated entity
/// of a capsule, spawned under an anchor at kPreviewOrigin.
/// @details Pure data and world edits, no ImGui, so tests drive it. The preview writes the animator's clip, time,
/// speed, loop and playing; a graph the capsule's animator has waits (`direct`).
struct AnimationPreview {
    std::string source;              ///< The file shown, from the assets folder.
    ecs::Entity anchor;              ///< At kPreviewOrigin; despawned with what is shown.
    ecs::Entity animated;            ///< The entity whose aylo.Animator plays; null: none was found.
    std::vector<std::string> clips;  ///< The clips of the animator's skeleton, in the file's order.
    std::vector<AddedClips> added;   ///< The clips of the other files offered (addClips()).
    std::string clip;                ///< The clip played; empty: the rest pose.
    std::string clipFile;            ///< The file of the clip played; empty: the skeleton's.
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

/// @brief Offers the clips of the file @p path on the model shown; one offered already is left as it is.
/// @return Why it cannot (not read, no clip, or none that moves a bone the model has); empty when it can.
AYLO_EDITOR_API std::string addClips(ecs::World& world, AnimationPreview& preview, std::string_view path);

/// @brief Offers the clips of the files the graph @p graph names, those that fit the model shown (addClips()).
AYLO_EDITOR_API void addGraphClips(ecs::World& world, AnimationPreview& preview,
                                   const plugins::animation::AnimGraph& graph);

/// @return The graph the animator of the model shown runs or waits with, or null: a capsule may give it one.
[[nodiscard]] AYLO_EDITOR_API const plugins::animation::AnimGraph* graphOf(ecs::World& world,
                                                                           const AnimationPreview& preview);

/// @brief Plays the clip @p name of the file @p file (empty: the model's own) from its start, looping as @p loop says,
/// at @p speed; the animator's graph waits.
AYLO_EDITOR_API void playClip(ecs::World& world, AnimationPreview& preview, std::string_view name, bool loop,
                              float speed, std::string_view file = {});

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

/// @return The length in seconds of the clip @p name a graph plays from the file @p file (none: the skeleton's of
/// @p animator), or from the one that replaces it in @p animator; 0: not read, or it has no such clip.
[[nodiscard]] AYLO_EDITOR_API float clipLength(ecs::World& world, const plugins::animation::Animator& animator,
                                               core::asset::AssetId file, std::string_view name);

/// @brief Where a layer of a graph the preview runs is, for the Animator panel to light it.
struct GraphCursor {
    std::optional<std::size_t> state;      ///< The state it plays, its index; none: none the graph has yet.
    float part = -1.0F;                    ///< How far into it, 0 to 1; below 0: not known (its clip not read).
    std::optional<std::size_t> fromState;  ///< The state it fades out of; none: no fade under way.
};

/// @brief Makes the preview's animator run the graph @p graph from its first state, with its parameters' defaults:
/// the Animator panel's preview. A clip played after it (playClip()) makes the graph wait again.
AYLO_EDITOR_API void runGraph(ecs::World& world, const AnimationPreview& preview, core::asset::AssetId graph);

/// @brief Stops the graph the preview's animator runs: it holds the rest pose, its graph none.
AYLO_EDITOR_API void stopGraph(ecs::World& world, const AnimationPreview& preview);

/// @return Whether the preview's animator runs the graph @p graph (and no clip of its own).
[[nodiscard]] AYLO_EDITOR_API bool runsGraph(const ecs::World& world, const AnimationPreview& preview,
                                             core::asset::AssetId graph);

/// @brief Sets the parameter @p parameter of the graph the preview runs to @p value (a trigger: 1 fires it).
AYLO_EDITOR_API void setGraphParameter(ecs::World& world, const AnimationPreview& preview,
                                       const plugins::animation::GraphParameter& parameter, float value);

/// @return The value of @p parameter in the preview's animator: what was set, or its default.
[[nodiscard]] AYLO_EDITOR_API float graphParameter(const ecs::World& world, const AnimationPreview& preview,
                                                   const plugins::animation::GraphParameter& parameter);

/// @return Where the layer @p layer of @p graph, which @p animator runs, is: the preview's, or a game entity's while
/// it plays.
[[nodiscard]] AYLO_EDITOR_API GraphCursor cursorOf(ecs::World& world, const plugins::animation::Animator& animator,
                                                   const plugins::animation::AnimGraph& graph, std::size_t layer);

/// @return Where the layer @p layer of @p graph, which the preview runs, is.
[[nodiscard]] AYLO_EDITOR_API GraphCursor cursorOf(ecs::World& world, const AnimationPreview& preview,
                                                   const plugins::animation::AnimGraph& graph, std::size_t layer);

}  // namespace aylo::editor::anim
