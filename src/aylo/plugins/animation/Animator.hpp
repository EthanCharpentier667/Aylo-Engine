/*
** EPITECH PROJECT, 2026
** aylo
** File description:
** Animator
*/

#pragma once

#include <glm/ext/matrix_float4x4.hpp>
#include <glm/ext/vector_float3.hpp>
#include <memory>
#include <span>
#include <string>
#include <string_view>
#include <type_traits>
#include <vector>

#include "aylo/ecs/component/ComponentTraits.hpp"
#include "aylo/ecs/entity/Entity.hpp"
#include "aylo/ecs/event/EventTraits.hpp"
#include "aylo/ecs/type/String.hpp"
#include "core/asset/AssetId.hpp"
#include "plugins/AssetIdReflection.hpp"  // IWYU pragma: keep
#include "plugins/animation/AnimGraph.hpp"
#include "plugins/animation/Bone.hpp"
#include "plugins/animation/Export.hpp"
#include "plugins/animation/Markers.hpp"
#include "plugins/animation/Pose.hpp"

namespace aylo::model {
struct Animations;
}  // namespace aylo::model

namespace aylo::plugins::animation {

class AnimationAssets;
struct AnimGraph;

/// @brief Plays a clip on the skeleton of its entity's model, with a crossfade from the clip it played before: the
/// component ("aylo.Animator") the AnimationPlugin turns into an AnimatorPose each frame, on both sides.
///
/// @details Only plain values, all reflected, as SpriteAnimator: a server can replicate which clip plays, and each
/// process advances the time on its own, so the server and the clients compute the same pose. The skeleton is the
/// model's file: the entity's MeshRenderer draws that pose with the same file's skin. A clip comes from `animations`
/// (another file of the same rig, as a Mixamo animation), or from the skeleton's file when it is none. A clip that does
/// not loop stops on its last key: `playing` turns false and an AnimatorFinished event is sent.
/// @code
/// commands.spawn()
///     .add(aylo::plugins::animation::Animator{.skeleton = assets->load("models/hero.glb"),
///                                             .clip = aylo::plugins::animation::clipId("Idle")});
/// @endcode
struct Animator {
    core::asset::AssetId skeleton;    ///< The model file whose skeleton moves (AnimationAssets::load()).
    core::asset::AssetId animations;  ///< The file of the clip; none: the skeleton's.
    core::asset::AssetId clip;        ///< clipId() of the clip's name; none: the rest pose.
    float time = 0.0F;    ///< Seconds into the clip; a looping clip keeps it within its duration. In a blend state of a
                          ///< graph, the part of the cycle played, 0 to 1.
    float speed = 1.0F;   ///< Multiplies the time of the base layer: 2 plays twice as fast, 0 freezes, below 0
                          ///< backward. A state of the graph writes its own when it is entered.
    bool loop = true;     ///< Whether the clip starts again at its end.
    bool playing = true;  ///< False: the time stands still, the pose stays.
    core::asset::AssetId fromAnimations;  ///< The file of the clip faded out; none: the skeleton's.
    core::asset::AssetId fromClip;        ///< clipId() of the clip faded out; none: the rest pose.
    float fromTime = 0.0F;                ///< Seconds into the clip faded out (the part of its cycle, for a blend).
    float fromSpeed = 1.0F;               ///< The `speed` the clip faded out played at.
    bool fromLoop = true;                 ///< Whether the clip faded out loops; false: it stops on its last pose.
    float fade = 0.0F;                    ///< Seconds since the crossfade started.
    float fadeDuration = 0.0F;            ///< How long the crossfade lasts; 0: none under way.
    core::asset::AssetId graph;           ///< Its .animgraph (AnimGraphAssets); none: no state machine.
    core::asset::AssetId state;           ///< The graph's current state, the id of its name.
    bool direct = false;                  ///< True: play() or crossfade() rule, the graph waits.
    std::vector<core::asset::AssetId> parameterNames;  ///< The parameters scripts set, the ids of their names.
    std::vector<float> parameterValues;  ///< Their values, in the same order; a bool or trigger is 0 or 1.
    core::asset::AssetId fromState;      ///< The graph's state faded out: a blend state is faded out as a blend.
    /// The bones that get an entity of their own (aylo.Bone), boneId() of their names: what a game attaches to or
    /// turns.
    std::vector<core::asset::AssetId> exposedBones;
    // The layers of the graph above the base one, one slot each in the graph's order (slot 0: its second layer).
    std::vector<core::asset::AssetId> layerStates;  ///< Each layer's current state, the id of its name.
    std::vector<float> layerTimes;  ///< Seconds into each layer's clip (the part of its cycle, for a blend).
    std::vector<core::asset::AssetId> layerFromStates;  ///< Each layer's state faded out; none: no fade.
    std::vector<float> layerFromTimes;                  ///< Seconds into each layer's state faded out.
    std::vector<float> layerFades;                      ///< Seconds since each layer's crossfade started.
    std::vector<float> layerFadeDurations;              ///< How long each layer's crossfade lasts; 0: none under way.
    std::vector<core::asset::AssetId> layerNames;  ///< The layers whose weight a script set, the ids of their names.
    std::vector<float> layerWeights;               ///< Their weights, 0 to 1, in the same order.
    /// The layers whose speed a script set, the ids of their names; the base one counts.
    std::vector<core::asset::AssetId> layerSpeedNames;
    std::vector<float> layerSpeeds;  ///< What multiplies the speed of each one's states, in the same order.
    /// Multiplies the time of the whole animator, every layer and crossfade: 0.5 is slow motion, 0 (or less) freezes
    /// the pose, and the graph passes no transition until it moves again. The graph never writes it.
    float timeScale = 1.0F;
    /// True: on a server, the AnimationPlugin gives the entity an AnimatorSync, so the clients' animators follow this
    /// one (and the entity is replicated). False: each side animates it on its own.
    bool replicate = true;
    /// True: the AnimationPlugin moves the entity's Transform3D by its root motion (aylo.RootMotion). False: a script
    /// moves it, with moveAndSlide or a body, so it stops at walls.
    bool applyRootMotion = true;
    /// The files whose clips another file's play in place of, in the states and motions of the graph, every layer
    /// included: engine.animation.replaceAnimations().
    std::vector<core::asset::AssetId> replacedAnimations;
    std::vector<core::asset::AssetId> replacementAnimations;  ///< The file each plays instead, in the same order.
};
AYLO_ECS_COMPONENT(Animator, "aylo.Animator", skeleton, animations, clip, time, speed, loop, playing, fromAnimations,
                   fromClip, fromTime, fromSpeed, fromLoop, fade, fadeDuration, graph, state, direct, parameterNames,
                   parameterValues, fromState, exposedBones, layerStates, layerTimes, layerFromStates, layerFromTimes,
                   layerFades, layerFadeDurations, layerNames, layerWeights, layerSpeedNames, layerSpeeds, timeScale,
                   replicate, applyRootMotion, replacedAnimations, replacementAnimations);

/// @return The file whose clip @p animator plays for a state of its graph that names @p file (none: the skeleton's):
/// the one that replaces it, or that file.
[[nodiscard]] AYLO_PLUGIN_ANIMATION_API core::asset::AssetId playedFile(const Animator& animator,
                                                                        core::asset::AssetId file);

/// @brief How far the root bone moved the entity in the last frame ("aylo.RootMotion", both sides, not replicated):
/// written by the AnimationPlugin while its animator is in a state with `rootMotion`, zero otherwise.
/// @details In the entity's own axes (the model's space), along the ground: the root's vertical motion and tilt stay in
/// the pose. The pose keeps the root where the state started, so the model does not run away from its entity.
struct RootMotion {
    glm::vec3 translation{0.0F};  ///< Its move in the frame, in the entity's axes; y is always 0.
    float yaw = 0.0F;             ///< Its turn in the frame around the entity's up axis (y), in radians.
};
AYLO_ECS_COMPONENT(RootMotion, "aylo.RootMotion", translation, yaw);

/// @brief A clip bound to the skeleton of an animator, kept between frames.
struct BoundAnimatorClip {
    core::asset::AssetId animations;                ///< Its file.
    core::asset::AssetId clip;                      ///< clipId() of its name.
    std::shared_ptr<const model::Animations> file;  ///< Keeps the clip alive.
    BoundClip bound;                                ///< Its tracks, bound to the skeleton.
};

/// @brief A bone of an Animator's `exposedBones` and its entity.
struct ExposedBone {
    core::asset::AssetId name;  ///< boneId() of its name.
    ecs::Entity entity;         ///< Its entity, child of the animated one.
    bool alive = false;         ///< Whether the entity was seen alive yet (its spawn is applied after the system).
};

/// @brief The pose of an Animator, computed by the AnimationPlugin on both sides ("aylo.AnimatorPose"): added to the
/// entity the first frame its skeleton is loaded, and read by the mesh plugin to draw the model in it.
///
/// @details Nothing in it is reflected or replicated: each process computes it from the Animator.
struct AnimatorPose {
    std::shared_ptr<const model::Animations> skeleton;  ///< The skeleton's file.
    Pose local;                                         ///< Each bone relative to its parent.
    std::vector<glm::mat4> model;                       ///< Each bone in the model's space.
    std::vector<glm::mat4> joints;                      ///< Each bone's joint matrix, for the renderer.
    /// @brief The clips bound, those playing and faded out; each on the heap, so a blend binding more never moves
    /// the ones already bound, and the pose still copies and moves without throwing, as a component must. A copy of
    /// the pose shares them: a bound clip never changes.
    std::vector<std::shared_ptr<const BoundAnimatorClip>> clips;
    Pose from;                   ///< Scratch: the pose of the clip faded out.
    Pose motion;                 ///< Scratch: the pose of one clip of a blend.
    Pose layer;                  ///< Scratch: the pose of a layer.
    Pose layerFrom;              ///< Scratch: the pose of a layer's state faded out.
    Pose reference;              ///< Scratch: the first key of an additive layer's clips.
    std::vector<float> mask;     ///< Scratch: a layer's weight on each bone.
    std::vector<float> lengths;  ///< How long each layer's time runs (a clip's seconds, 1 for a blend); 0: nothing.
    float syncAge = 0.0F;        ///< On a server: seconds since the AnimatorSync's times were written.
    std::vector<std::string> rootWarned;        ///< The root names reported missing, once each.
    std::vector<float> followedTimes;           ///< On a client: the times of the last AnimatorSync followed.
    std::vector<core::asset::AssetId> boneIds;  ///< boneId() of each bone's name, in the skeleton's order.
    std::vector<ExposedBone> exposed;           ///< The bones of `exposedBones` that have their entity.
    std::vector<core::asset::AssetId> missing;  ///< The names of `exposedBones` the skeleton lacks, reported once.
};
AYLO_ECS_COMPONENT(AnimatorPose, "aylo.AnimatorPose");
// Checked here too: libc++ and libstdc++ differ on which containers move without throwing.
static_assert(std::is_nothrow_move_constructible_v<AnimatorPose>);

/// @brief A clip that does not loop reached its end: sent once, by the AnimationPlugin, in the PostUpdate that saw it.
/// Not "aylo.AnimationFinished", which is the sprite animator's.
struct AnimatorFinished {
    ecs::Entity entity;         ///< The entity whose Animator played it.
    core::asset::AssetId clip;  ///< clipId() of its name.
};
AYLO_ECS_EVENT(AnimatorFinished, "aylo.AnimatorFinished", entity, clip);

/// @brief A frame passed a marker of a clip of an animator's graph (a `[clip]` section): sent by the AnimationPlugin
/// in the PostUpdate that passed it, on the sides the marker names, in the order the markers were passed.
struct AnimationMarker {
    ecs::Entity entity;         ///< The entity whose Animator played the clip.
    core::asset::AssetId clip;  ///< clipId() of its name.
    ecs::String name;           ///< The marker's name.
    ecs::String phase;          ///< "instant", "begin" (an interval entered) or "end" (an interval left).
};
AYLO_ECS_EVENT(AnimationMarker, "aylo.AnimationMarker", entity, clip, name, phase);

/// @return The id of the clip named @p name, as a script writes it (`clip = "Walk"`).
[[nodiscard]] AYLO_PLUGIN_ANIMATION_API core::asset::AssetId clipId(std::string_view name);

/// @brief A marker an animator passed in a call of animate().
struct MarkerHit {
    core::asset::AssetId clip;  ///< clipId() of its clip.
    std::string name;           ///< Its name.
    MarkerPhase phase{MarkerPhase::kInstant};
    MarkerSide side{MarkerSide::kBoth};  ///< Who hears it.
};

/// @brief What animate() did.
struct AnimateResult {
    bool finished = false;              ///< A clip that does not loop reached its end in this call.
    std::vector<MarkerHit> markers;     ///< The markers passed, in order: the base layer's, then each other layer's.
    RootMotion rootMotion;              ///< How far the root moved the entity in this call.
    bool movesRoot = false;             ///< Whether the animator is in a state with root motion.
    std::vector<std::string> warnings;  ///< Clips not found or bones missing, each said once per animator.
};

/// @brief Advances @p animator by @p delta seconds and computes its pose into @p pose.
/// @details The seconds are first multiplied by the animator's `timeScale`, so every layer and crossfade slows down
/// alike. Nothing changes until the skeleton's file is loaded. A clip whose file is not loaded yet, or that its file
/// does not have, leaves the bones at rest. In a blend state of @p graph, the clips of its motions play together,
/// weighted by the graph's parameters, their cycles kept in step (`time` is then the part of the cycle played). A
/// crossfade blends from the clip faded out to the current one over
/// `fadeDuration` seconds of the frame's time, then forgets the clip faded out.
/// With @p graph, and unless the animator is `direct`, the graph's state machine picks the clip first (stepGraph()).
/// Then each other layer of @p graph steps its own state machine and puts its pose over the ones below, on the bones
/// of its mask, by its weight (layerWeight()), even while the animator is `direct`.
/// @p overrides turn bones toward the rotations scripts gave them (aylo.Bone), after the clips and before the model
/// space and the joints are computed; a bone the skeleton lacks is skipped.
AYLO_PLUGIN_ANIMATION_API AnimateResult animate(Animator& animator, AnimatorPose& pose, AnimationAssets& assets,
                                                float delta, const AnimGraph* graph = nullptr,
                                                std::span<const BoneOverride> overrides = {});

/// @brief Computes into @p pose the rest pose of @p animator's skeleton, turned by @p overrides, once its file is
/// loaded; the animator itself does not move.
AYLO_PLUGIN_ANIMATION_API void poseAtRest(const Animator& animator, AnimatorPose& pose, AnimationAssets& assets,
                                          std::span<const BoneOverride> overrides = {});

}  // namespace aylo::plugins::animation
