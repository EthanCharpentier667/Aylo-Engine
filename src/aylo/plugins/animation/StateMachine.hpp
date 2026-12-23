/*
** EPITECH PROJECT, 2026
** aylo
** File description:
** StateMachine
*/

#pragma once

#include <cstddef>
#include <optional>

#include "core/asset/AssetId.hpp"
#include "plugins/animation/AnimGraph.hpp"
#include "plugins/animation/Animator.hpp"
#include "plugins/animation/Export.hpp"

/// @file
/// @brief The state machine of an animation graph, run on an Animator's plain values: no ECS, both sides.

namespace aylo::plugins::animation {

/// @return The value of @p parameter in @p animator: what a script set, or the graph's default.
[[nodiscard]] AYLO_PLUGIN_ANIMATION_API float parameterValue(const Animator& animator, const GraphParameter& parameter);

/// @brief Sets the parameter whose name has the id @p name to @p value in @p animator.
AYLO_PLUGIN_ANIMATION_API void setParameter(Animator& animator, core::asset::AssetId name, float value);

/// @brief Makes @p animator play the state @p state of @p graph from its start, faded in over @p fade seconds from
/// what it played (a blend state is faded out as a blend). A blend state plays no clip of its own: the animator's
/// `clip` and `animations` become none.
AYLO_PLUGIN_ANIMATION_API void enterState(Animator& animator, const AnimGraph& graph, std::size_t state, float fade);

/// @brief One step of @p graph on @p animator, whose clip lasts @p duration seconds (none: not known yet).
/// @details It enters the first state when the animator is in none the graph knows (a new animator, or a state a
/// reload removed); it goes back to its state's clip, faded over AnimGraph::fade, when the animator plays another
/// (after resume, or a reload that changed the clip); else it passes the first transition, in the file's order, whose
/// exit time is reached and whose conditions all hold, and consumes the triggers it tested. One transition at most.
/// @return The state entered in this step, or none.
AYLO_PLUGIN_ANIMATION_API std::optional<std::size_t> stepGraph(Animator& animator, const AnimGraph& graph,
                                                               std::optional<float> duration);

}  // namespace aylo::plugins::animation
