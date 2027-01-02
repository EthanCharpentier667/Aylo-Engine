/*
** EPITECH PROJECT, 2026
** aylo
** File description:
** AnimatorSync
*/

#pragma once

#include <span>
#include <vector>

#include "aylo/ecs/component/ComponentTraits.hpp"
#include "core/asset/AssetId.hpp"
#include "plugins/AssetIdReflection.hpp"  // IWYU pragma: keep
#include "plugins/animation/Export.hpp"

namespace aylo::plugins::animation {

struct Animator;
struct AnimGraph;

/// @brief What the server says an Animator plays ("aylo.AnimatorSync", replicated on every change): the AnimationPlugin
/// writes it on the server and each client's animator follows it (decision A12 of docs/animation/design.md).
///
/// @details The server writes it when a state, a clip, a parameter, a weight, a speed or a file replaced changes, and
/// the times once a second (kResyncSeconds): between those, its bytes do not change, so a snapshot does not send it
/// again. A client runs the same graph on the same parameters, and snaps to it when it diverges: another state, or a
/// time too far off. No bone pose crosses the network.
struct AnimatorSync {
    core::asset::AssetId animations;           ///< The base layer's clip file, as Animator::animations.
    core::asset::AssetId clip;                 ///< The base layer's clip, as Animator::clip.
    float speed = 1.0F;                        ///< As Animator::speed.
    bool loop = true;                          ///< As Animator::loop.
    bool playing = true;                       ///< As Animator::playing.
    bool direct = false;                       ///< As Animator::direct.
    std::vector<core::asset::AssetId> states;  ///< The base layer's state, then each other layer's.
    std::vector<float>
        times;  ///< The time of each, when written: seconds into the clip, or the part of a blend's cycle.
    std::vector<float> fades;                           ///< The crossfade of each still to run when written; 0: none.
    std::vector<core::asset::AssetId> parameterNames;   ///< As Animator::parameterNames.
    std::vector<float> parameterValues;                 ///< As Animator::parameterValues.
    std::vector<core::asset::AssetId> layerNames;       ///< As Animator::layerNames.
    std::vector<float> layerWeights;                    ///< As Animator::layerWeights.
    std::vector<core::asset::AssetId> layerSpeedNames;  ///< As Animator::layerSpeedNames.
    std::vector<float> layerSpeeds;                     ///< As Animator::layerSpeeds.
    float timeScale = 1.0F;                             ///< As Animator::timeScale.
    std::vector<core::asset::AssetId> replacedAnimations;     ///< As Animator::replacedAnimations.
    std::vector<core::asset::AssetId> replacementAnimations;  ///< As Animator::replacementAnimations.

    bool operator==(const AnimatorSync&) const = default;
};
AYLO_ECS_COMPONENT(AnimatorSync, "aylo.AnimatorSync", animations, clip, speed, loop, playing, direct, states, times,
                   fades, parameterNames, parameterValues, layerNames, layerWeights, layerSpeedNames, layerSpeeds,
                   timeScale, replacedAnimations, replacementAnimations);

/// @brief How often the server writes the times of a sync that did not change otherwise, in seconds.
inline constexpr float kResyncSeconds = 1.0F;

/// @brief How far a client's time may be from the server's before it snaps to it: seconds into a clip, or the part of
/// a blend's cycle.
inline constexpr float kSnapSeconds = 0.2F;
inline constexpr float kSnapCycle = 0.15F;  ///< The same, for the part of a blend's cycle.

/// @return What @p animator plays now, as the server writes it.
[[nodiscard]] AYLO_PLUGIN_ANIMATION_API AnimatorSync syncOf(const Animator& animator);

/// @return Whether @p left and @p right say the same thing but for their times.
[[nodiscard]] AYLO_PLUGIN_ANIMATION_API bool sameButTimes(const AnimatorSync& left, const AnimatorSync& right);

/// @brief Makes @p animator, a client's, follow @p sync, the server's, through @p graph (null: none).
/// @details The parameters, weights, speeds and clip settings are copied. A layer in another state enters the server's,
/// crossfaded over what is left of the server's fade, at the server's time. A layer in the same state snaps to the
/// server's time when @p fresh (the server wrote new times since the last call) and it is off by more than
/// kSnapSeconds (kSnapCycle in a blend), measured around the loop of @p lengths (each layer's length, as
/// AnimatorPose::lengths; 0: not known).
AYLO_PLUGIN_ANIMATION_API void followSync(Animator& animator, const AnimatorSync& sync, bool fresh,
                                          const AnimGraph* graph, std::span<const float> lengths);

}  // namespace aylo::plugins::animation
