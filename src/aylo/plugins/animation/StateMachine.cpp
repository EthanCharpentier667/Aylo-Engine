/*
** EPITECH PROJECT, 2026
** aylo
** File description:
** StateMachine
*/

#include "plugins/animation/StateMachine.hpp"

#include <algorithm>
#include <cstddef>
#include <glm/ext/vector_float2.hpp>
#include <optional>
#include <vector>

#include "core/asset/AssetId.hpp"
#include "plugins/animation/AnimGraph.hpp"
#include "plugins/animation/Animator.hpp"
#include "plugins/animation/BlendSpace.hpp"

namespace aylo::plugins::animation {
namespace {
/// @return The value of @p values at the place of @p name in @p names, or @p fallback when it has none.
float namedValue(const std::vector<core::asset::AssetId>& names, const std::vector<float>& values,
                 core::asset::AssetId name, float fallback) {
    const auto slot = static_cast<std::size_t>(std::ranges::find(names, name) - names.begin());
    return slot < names.size() && slot < values.size() ? values.at(slot) : fallback;
}

/// @brief Sets the value of @p name to @p value in the lists @p names and @p values, one place each; lists of
/// different lengths are cut to the shorter one first when the name is new.
void setNamedValue(std::vector<core::asset::AssetId>& names, std::vector<float>& values, core::asset::AssetId name,
                   float value) {
    const auto slot = static_cast<std::size_t>(std::ranges::find(names, name) - names.begin());
    if (slot < names.size() && slot < values.size()) {
        values.at(slot) = value;
        return;
    }
    names.resize(std::min(names.size(), values.size()));
    values.resize(names.size());
    names.push_back(name);
    values.push_back(value);
}

/// @return Whether @p condition holds on @p animator.
bool holds(const Animator& animator, const AnimGraph& graph, const GraphCondition& condition) {
    const float value = parameterValue(animator, graph.parameters.at(condition.parameter));
    switch (condition.comparison) {
        case Comparison::kSet:
            return value != 0.0F;
        case Comparison::kAbove:
            return value > condition.value;
        case Comparison::kBelow:
            return value < condition.value;
        case Comparison::kAtLeast:
            return value >= condition.value;
        case Comparison::kAtMost:
            return value <= condition.value;
        case Comparison::kEquals:
            return value == condition.value;
        case Comparison::kDiffers:
            return value != condition.value;
    }
    return false;
}

/// @return Whether @p transition may pass now, from the state @p state, the clip at @p progress of its length.
bool passes(const Animator& animator, const AnimGraph& graph, const GraphTransition& transition, std::size_t state,
            float progress) {
    if (transition.from ? *transition.from != state : transition.to == state) {
        return false;
    }
    if (transition.exit && progress < *transition.exit) {
        return false;
    }
    return std::ranges::all_of(transition.conditions,
                               [&](const GraphCondition& condition) { return holds(animator, graph, condition); });
}

/// @return How far into its clip @p time is: 0 at its start, 1 at its end; 1 for a clip of no length.
float progressOf(float time, std::optional<float> duration) {
    if (!duration || *duration <= 0.0F) {
        return 1.0F;
    }
    return std::clamp(time / *duration, 0.0F, 1.0F);
}

/// @return The first transition of @p graph into the layer @p layer that may pass now from @p state, @p progress
/// into it; its triggers are consumed. None while the animator is frozen.
std::optional<std::size_t> passing(Animator& animator, const AnimGraph& graph, std::size_t layer, std::size_t state,
                                   float progress) {
    if (animator.timeScale <= 0.0F) {
        return std::nullopt;
    }
    for (const GraphTransition& transition : graph.transitions) {
        if (graph.states.at(transition.to).layer != layer || !passes(animator, graph, transition, state, progress)) {
            continue;
        }
        for (const GraphCondition& condition : transition.conditions) {
            const GraphParameter& parameter = graph.parameters.at(condition.parameter);
            if (parameter.type == ParameterType::kTrigger) {
                setParameter(animator, parameter.id, 0.0F);
            }
        }
        return static_cast<std::size_t>(&transition - graph.transitions.data());
    }
    return std::nullopt;
}

/// @return The value at @p slot of @p values, or @p fallback past its end.
template <typename T>
T slotValue(const std::vector<T>& values, std::size_t slot, T fallback) {
    return slot < values.size() ? values.at(slot) : fallback;
}

/// @brief Writes @p value at @p slot of @p values, which gets @p size slots.
template <typename T>
void storeSlot(std::vector<T>& values, std::size_t size, std::size_t slot, T value) {
    values.resize(size);
    values.at(slot) = value;
}
}  // namespace

float parameterValue(const Animator& animator, const GraphParameter& parameter) {
    return namedValue(animator.parameterNames, animator.parameterValues, parameter.id, parameter.defaultValue);
}

std::vector<float> motionWeights(const Animator& animator, const AnimGraph& graph, const GraphState& blend) {
    if (!blend.x) {
        return {};
    }
    const float x = parameterValue(animator, graph.parameters.at(*blend.x));
    if (!blend.y) {
        std::vector<float> positions;
        positions.reserve(blend.motions.size());
        for (const GraphMotion& motion : blend.motions) {
            positions.push_back(motion.x);
        }
        return blendWeights1D(positions, x);
    }
    std::vector<glm::vec2> points;
    points.reserve(blend.motions.size());
    for (const GraphMotion& motion : blend.motions) {
        points.emplace_back(motion.x, motion.y);
    }
    return blendWeights2D(points, blend.triangulation, {x, parameterValue(animator, graph.parameters.at(*blend.y))});
}

void setParameter(Animator& animator, core::asset::AssetId name, float value) {
    setNamedValue(animator.parameterNames, animator.parameterValues, name, value);
}

void enterState(Animator& animator, const AnimGraph& graph, std::size_t state, float fade) {
    const GraphState& entered = graph.states.at(state);
    // A blend state plays no clip of its own: it is faded out as a blend, by its state.
    const std::optional<std::size_t> left = graph.findState(animator.state);
    const bool fromBlend = animator.clip == core::asset::AssetId{} && left && graph.states.at(*left).isBlend();
    if (fade > 0.0F && (animator.clip != core::asset::AssetId{} || fromBlend)) {
        animator.fromAnimations = animator.animations;
        animator.fromClip = animator.clip;
        animator.fromState = animator.state;
        animator.fromTime = animator.time;
        animator.fromSpeed = animator.speed;
        animator.fromLoop = animator.loop;
        animator.fade = 0.0F;
        animator.fadeDuration = fade;
    } else {
        animator.fade = 0.0F;
        animator.fadeDuration = 0.0F;
    }
    animator.state = entered.id;
    animator.animations = entered.animations;
    animator.clip = entered.clipId;
    animator.loop = entered.loop;
    animator.speed = entered.speed;
    animator.time = 0.0F;
    animator.playing = true;
}

LayerCursor layerCursor(const Animator& animator, std::size_t layer) {
    const std::size_t slot = layer - 1;
    return LayerCursor{.state = slotValue(animator.layerStates, slot, core::asset::AssetId{}),
                       .time = slotValue(animator.layerTimes, slot, 0.0F),
                       .fromState = slotValue(animator.layerFromStates, slot, core::asset::AssetId{}),
                       .fromTime = slotValue(animator.layerFromTimes, slot, 0.0F),
                       .fade = slotValue(animator.layerFades, slot, 0.0F),
                       .fadeDuration = slotValue(animator.layerFadeDurations, slot, 0.0F)};
}

void storeLayerCursor(Animator& animator, std::size_t layer, std::size_t layers, const LayerCursor& cursor) {
    const std::size_t size = layers - 1;
    const std::size_t slot = layer - 1;
    storeSlot(animator.layerStates, size, slot, cursor.state);
    storeSlot(animator.layerTimes, size, slot, cursor.time);
    storeSlot(animator.layerFromStates, size, slot, cursor.fromState);
    storeSlot(animator.layerFromTimes, size, slot, cursor.fromTime);
    storeSlot(animator.layerFades, size, slot, cursor.fade);
    storeSlot(animator.layerFadeDurations, size, slot, cursor.fadeDuration);
}

float layerWeight(const Animator& animator, const AnimGraph& graph, std::size_t layer) {
    const GraphLayer& read = graph.layers.at(layer);
    return std::clamp(namedValue(animator.layerNames, animator.layerWeights, read.id, read.weight), 0.0F, 1.0F);
}

void setLayerWeight(Animator& animator, core::asset::AssetId name, float weight) {
    setNamedValue(animator.layerNames, animator.layerWeights, name, weight);
}

float layerSpeed(const Animator& animator, const AnimGraph& graph, std::size_t layer) {
    return namedValue(animator.layerSpeedNames, animator.layerSpeeds, graph.layers.at(layer).id, 1.0F);
}

void setLayerSpeed(Animator& animator, core::asset::AssetId name, float speed) {
    setNamedValue(animator.layerSpeedNames, animator.layerSpeeds, name, speed);
}

std::optional<std::size_t> stepLayer(Animator& animator, const AnimGraph& graph, std::size_t layer, LayerCursor& cursor,
                                     std::optional<float> duration) {
    const std::optional<std::size_t> current = graph.findState(cursor.state);
    std::optional<std::size_t> entered;
    float fade = 0.0F;
    if (!current || graph.states.at(*current).layer != layer) {
        entered = graph.layers.at(layer).states.front();
    } else if (const std::optional<std::size_t> transition =
                   passing(animator, graph, layer, *current, progressOf(cursor.time, duration))) {
        entered = graph.transitions.at(*transition).to;
        fade = graph.transitions.at(*transition).fade;
    }
    if (!entered) {
        return std::nullopt;
    }
    if (fade > 0.0F) {
        cursor.fromState = cursor.state;
        cursor.fromTime = cursor.time;
    } else {
        cursor.fromState = core::asset::AssetId{};
        cursor.fromTime = 0.0F;
    }
    cursor.fade = 0.0F;
    cursor.fadeDuration = fade;
    cursor.state = graph.states.at(*entered).id;
    cursor.time = 0.0F;
    return entered;
}

std::optional<std::size_t> stepGraph(Animator& animator, const AnimGraph& graph, std::optional<float> duration) {
    const std::optional<std::size_t> current = graph.findState(animator.state);
    if (!current || graph.states.at(*current).layer != 0) {
        enterState(animator, graph, 0, 0.0F);
        return 0;
    }
    const GraphState& state = graph.states.at(*current);
    if (animator.clip != state.clipId || animator.animations != state.animations) {
        enterState(animator, graph, *current, graph.fade);
        return current;
    }
    const std::optional<std::size_t> transition =
        passing(animator, graph, 0, *current, progressOf(animator.time, duration));
    if (!transition) {
        return std::nullopt;
    }
    const GraphTransition& passed = graph.transitions.at(*transition);
    enterState(animator, graph, passed.to, passed.fade);
    return passed.to;
}

}  // namespace aylo::plugins::animation
