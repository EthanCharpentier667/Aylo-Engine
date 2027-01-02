/*
** EPITECH PROJECT, 2026
** aylo
** File description:
** AnimatorSync
*/

#include "plugins/animation/AnimatorSync.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <optional>
#include <span>
#include <vector>

#include "core/asset/AssetId.hpp"
#include "plugins/animation/AnimGraph.hpp"
#include "plugins/animation/Animator.hpp"
#include "plugins/animation/StateMachine.hpp"

namespace aylo::plugins::animation {
namespace {
using core::asset::AssetId;

/// @return The value at @p index of @p values, or @p fallback past its end.
template <typename T>
T valueAt(const std::vector<T>& values, std::size_t index, T fallback) {
    return index < values.size() ? values.at(index) : fallback;
}

/// @return What is left of a crossfade @p fade seconds into @p duration; 0 when none is under way.
float fadeLeft(float fade, float duration) { return duration > 0.0F ? std::max(duration - fade, 0.0F) : 0.0F; }

/// @return How far @p client is from @p server, around the loop of @p length when @p loop.
float offBy(float server, float client, float length, bool loop) {
    float difference = server - client;
    if (loop && length > 0.0F) {
        difference = std::remainder(difference, length);
    }
    return std::abs(difference);
}

/// @return How far a time of @p state may be from the server's: a blend's is a part of its cycle.
float toleranceOf(const GraphState* state, AssetId clip) {
    return state != nullptr && state->isBlend() && clip == AssetId{} ? kSnapCycle : kSnapSeconds;
}

/// @return The state named by @p id in the layer @p layer of @p graph, or none.
std::optional<std::size_t> stateIn(const AnimGraph& graph, std::size_t layer, AssetId id) {
    const std::optional<std::size_t> found = graph.findState(id);
    return found && graph.states.at(*found).layer == layer ? found : std::nullopt;
}

/// @brief Copies the names @p names and their values @p values, as many of each, into @p toNames and @p toValues.
void copyNamed(const std::vector<AssetId>& names, const std::vector<float>& values, std::vector<AssetId>& toNames,
               std::vector<float>& toValues) {
    const auto count = static_cast<std::ptrdiff_t>(std::min(names.size(), values.size()));
    toNames.assign(names.begin(), names.begin() + count);
    toValues.assign(values.begin(), values.begin() + count);
}

/// @brief Makes the base layer of @p animator follow @p sync.
void followBase(Animator& animator, const AnimatorSync& sync, bool fresh, const AnimGraph* graph, float length) {
    const AssetId state = valueAt(sync.states, 0, AssetId{});
    const float time = valueAt(sync.times, 0, 0.0F);
    const float fade = valueAt(sync.fades, 0, 0.0F);
    bool entered = false;
    if (graph != nullptr && !sync.direct && state != animator.state) {
        if (const std::optional<std::size_t> index = stateIn(*graph, 0, state)) {
            enterState(animator, *graph, *index, fade);
            animator.time = time;
            entered = true;
        }
    }
    if (!entered && (sync.clip != animator.clip || sync.animations != animator.animations)) {
        // As engine.animation.play: a crossfade from the clip playing.
        if (fade > 0.0F && animator.clip != AssetId{}) {
            animator.fromAnimations = animator.animations;
            animator.fromClip = animator.clip;
            animator.fromState = animator.state;
            animator.fromTime = animator.time;
            animator.fromSpeed = animator.speed;
            animator.fromLoop = animator.loop;
            animator.fadeDuration = fade;
        } else {
            animator.fadeDuration = 0.0F;
        }
        animator.fade = 0.0F;
        animator.animations = sync.animations;
        animator.clip = sync.clip;
        animator.time = time;
        entered = true;
    }
    animator.state = state;
    animator.direct = sync.direct;
    animator.speed = sync.speed;
    animator.loop = sync.loop;
    animator.playing = sync.playing;
    if (entered || !fresh) {
        return;
    }
    const GraphState* playing = nullptr;
    if (graph != nullptr) {
        if (const std::optional<std::size_t> index = stateIn(*graph, 0, state)) {
            playing = &graph->states.at(*index);
        }
    }
    if (offBy(time, animator.time, length, animator.loop) > toleranceOf(playing, animator.clip)) {
        animator.time = time;
    }
}

/// @brief Makes the layer @p layer (1 or more) of @p animator follow @p sync.
void followLayer(Animator& animator, const AnimatorSync& sync, bool fresh, const AnimGraph& graph, std::size_t layer,
                 float length) {
    const AssetId state = valueAt(sync.states, layer, AssetId{});
    const std::optional<std::size_t> index = stateIn(graph, layer, state);
    if (!index) {
        return;
    }
    const GraphState& followed = graph.states.at(*index);
    const float time = valueAt(sync.times, layer, 0.0F);
    LayerCursor cursor = layerCursor(animator, layer);
    if (cursor.state != state) {
        const float fade = valueAt(sync.fades, layer, 0.0F);
        cursor.fromState = fade > 0.0F ? cursor.state : AssetId{};
        cursor.fromTime = fade > 0.0F ? cursor.time : 0.0F;
        cursor.fade = 0.0F;
        cursor.fadeDuration = fade;
        cursor.state = state;
        cursor.time = time;
    } else if (fresh && offBy(time, cursor.time, length, followed.loop) > toleranceOf(&followed, AssetId{})) {
        cursor.time = time;
    }
    storeLayerCursor(animator, layer, graph.layers.size(), cursor);
}
}  // namespace

AnimatorSync syncOf(const Animator& animator) {
    AnimatorSync sync{.animations = animator.animations,
                      .clip = animator.clip,
                      .speed = animator.speed,
                      .loop = animator.loop,
                      .playing = animator.playing,
                      .direct = animator.direct};
    sync.states.push_back(animator.state);
    sync.times.push_back(animator.time);
    sync.fades.push_back(fadeLeft(animator.fade, animator.fadeDuration));
    for (std::size_t layer = 1; layer <= animator.layerStates.size(); ++layer) {
        const LayerCursor cursor = layerCursor(animator, layer);
        sync.states.push_back(cursor.state);
        sync.times.push_back(cursor.time);
        sync.fades.push_back(fadeLeft(cursor.fade, cursor.fadeDuration));
    }
    copyNamed(animator.parameterNames, animator.parameterValues, sync.parameterNames, sync.parameterValues);
    copyNamed(animator.layerNames, animator.layerWeights, sync.layerNames, sync.layerWeights);
    copyNamed(animator.layerSpeedNames, animator.layerSpeeds, sync.layerSpeedNames, sync.layerSpeeds);
    sync.timeScale = animator.timeScale;
    sync.replacedAnimations = animator.replacedAnimations;
    sync.replacementAnimations = animator.replacementAnimations;
    return sync;
}

bool sameButTimes(const AnimatorSync& left, const AnimatorSync& right) {
    return left.animations == right.animations && left.clip == right.clip && left.speed == right.speed &&
           left.loop == right.loop && left.playing == right.playing && left.direct == right.direct &&
           left.states == right.states && left.fades.size() == right.fades.size() &&
           left.parameterNames == right.parameterNames && left.parameterValues == right.parameterValues &&
           left.layerNames == right.layerNames && left.layerWeights == right.layerWeights &&
           left.layerSpeedNames == right.layerSpeedNames && left.layerSpeeds == right.layerSpeeds &&
           left.timeScale == right.timeScale && left.replacedAnimations == right.replacedAnimations &&
           left.replacementAnimations == right.replacementAnimations;
}

void followSync(Animator& animator, const AnimatorSync& sync, bool fresh, const AnimGraph* graph,
                std::span<const float> lengths) {
    animator.parameterNames = sync.parameterNames;
    animator.parameterValues = sync.parameterValues;
    animator.layerNames = sync.layerNames;
    animator.layerWeights = sync.layerWeights;
    animator.layerSpeedNames = sync.layerSpeedNames;
    animator.layerSpeeds = sync.layerSpeeds;
    animator.timeScale = sync.timeScale;
    animator.replacedAnimations = sync.replacedAnimations;
    animator.replacementAnimations = sync.replacementAnimations;
    const auto lengthOf = [&lengths](std::size_t layer) {
        return layer < lengths.size() ? lengths.subspan(layer, 1).front() : 0.0F;
    };
    followBase(animator, sync, fresh, graph, lengthOf(0));
    if (graph == nullptr) {
        return;
    }
    for (std::size_t layer = 1; layer < graph->layers.size(); ++layer) {
        followLayer(animator, sync, fresh, *graph, layer, lengthOf(layer));
    }
}

}  // namespace aylo::plugins::animation
