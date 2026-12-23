/*
** EPITECH PROJECT, 2026
** aylo
** File description:
** StateMachine
*/

#include "plugins/animation/StateMachine.hpp"

#include <algorithm>
#include <cstddef>
#include <optional>

#include "core/asset/AssetId.hpp"
#include "plugins/animation/AnimGraph.hpp"
#include "plugins/animation/Animator.hpp"

namespace aylo::plugins::animation {
namespace {
/// @return The index of @p name in the animator's parameters, or none.
std::optional<std::size_t> slotOf(const Animator& animator, core::asset::AssetId name) {
    const auto found = std::ranges::find(animator.parameterNames, name);
    if (found == animator.parameterNames.end()) {
        return std::nullopt;
    }
    const auto slot = static_cast<std::size_t>(found - animator.parameterNames.begin());
    return slot < animator.parameterValues.size() ? std::optional{slot} : std::nullopt;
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

/// @return How far into its clip @p animator is: 0 at its start, 1 at its end; 1 for a clip of no length.
float progressOf(const Animator& animator, std::optional<float> duration) {
    if (!duration || *duration <= 0.0F) {
        return 1.0F;
    }
    return std::clamp(animator.time / *duration, 0.0F, 1.0F);
}
}  // namespace

float parameterValue(const Animator& animator, const GraphParameter& parameter) {
    const std::optional<std::size_t> slot = slotOf(animator, parameter.id);
    return slot ? animator.parameterValues.at(*slot) : parameter.defaultValue;
}

void setParameter(Animator& animator, core::asset::AssetId name, float value) {
    if (const std::optional<std::size_t> slot = slotOf(animator, name)) {
        animator.parameterValues.at(*slot) = value;
        return;
    }
    animator.parameterNames.resize(std::min(animator.parameterNames.size(), animator.parameterValues.size()));
    animator.parameterValues.resize(animator.parameterNames.size());
    animator.parameterNames.push_back(name);
    animator.parameterValues.push_back(value);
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

std::optional<std::size_t> stepGraph(Animator& animator, const AnimGraph& graph, std::optional<float> duration) {
    const std::optional<std::size_t> current = graph.findState(animator.state);
    if (!current) {
        enterState(animator, graph, 0, 0.0F);
        return 0;
    }
    const GraphState& state = graph.states.at(*current);
    if (animator.clip != state.clipId || animator.animations != state.animations) {
        enterState(animator, graph, *current, graph.fade);
        return current;
    }
    const float progress = progressOf(animator, duration);
    for (const GraphTransition& transition : graph.transitions) {
        if (!passes(animator, graph, transition, *current, progress)) {
            continue;
        }
        for (const GraphCondition& condition : transition.conditions) {
            const GraphParameter& parameter = graph.parameters.at(condition.parameter);
            if (parameter.type == ParameterType::kTrigger) {
                setParameter(animator, parameter.id, 0.0F);
            }
        }
        enterState(animator, graph, transition.to, transition.fade);
        return transition.to;
    }
    return std::nullopt;
}

}  // namespace aylo::plugins::animation
