/*
** EPITECH PROJECT, 2026
** aylo
** File description:
** StateMachine
*/

#pragma once

#include <cstddef>
#include <optional>
#include <vector>

#include "core/asset/AssetId.hpp"
#include "plugins/animation/AnimGraph.hpp"
#include "plugins/animation/Animator.hpp"
#include "plugins/animation/Export.hpp"

/// @file
/// @brief The state machine of an animation graph, run on an Animator's plain values: no ECS, both sides.

namespace aylo::plugins::animation {

/// @return The value of @p parameter in @p animator: what a script set, or the graph's default.
[[nodiscard]] AYLO_PLUGIN_ANIMATION_API float parameterValue(const Animator& animator, const GraphParameter& parameter);

/// @return The weight of each motion of @p blend, a blend state of @p graph, at the values of @p animator's parameters:
/// they sum to 1; empty for a state that blends nothing.
[[nodiscard]] AYLO_PLUGIN_ANIMATION_API std::vector<float> motionWeights(const Animator& animator,
                                                                         const AnimGraph& graph,
                                                                         const GraphState& blend);

/// @brief Sets the parameter whose name has the id @p name to @p value in @p animator.
AYLO_PLUGIN_ANIMATION_API void setParameter(Animator& animator, core::asset::AssetId name, float value);

/// @brief Makes @p animator play the state @p state of @p graph from its start, faded in over @p fade seconds from
/// what it played (a blend state is faded out as a blend). A blend state plays no clip of its own: the animator's
/// `clip` and `animations` become none.
AYLO_PLUGIN_ANIMATION_API void enterState(Animator& animator, const AnimGraph& graph, std::size_t state, float fade);

/// @brief Where a layer above the base one is: its slot of the Animator's `layer*` lists, copied out.
struct LayerCursor {
    core::asset::AssetId state;      ///< Its current state; none or unknown: it enters its first state.
    float time = 0.0F;               ///< Seconds into its clip (the part of the cycle, in a blend state).
    core::asset::AssetId fromState;  ///< Its state faded out.
    float fromTime = 0.0F;           ///< Seconds into the state faded out.
    float fade = 0.0F;               ///< Seconds since the crossfade started.
    float fadeDuration = 0.0F;       ///< How long the crossfade lasts; 0: none under way.
};

/// @return The cursor of the layer @p layer (1 or more) of @p animator; a slot it lacks reads as a new layer.
[[nodiscard]] AYLO_PLUGIN_ANIMATION_API LayerCursor layerCursor(const Animator& animator, std::size_t layer);

/// @brief Writes @p cursor into the slot of the layer @p layer (1 or more) of @p animator, whose graph has @p layers
/// layers: the lists get one slot per layer above the base.
AYLO_PLUGIN_ANIMATION_API void storeLayerCursor(Animator& animator, std::size_t layer, std::size_t layers,
                                                const LayerCursor& cursor);

/// @return The weight of the layer @p layer of @p graph in @p animator, 0 to 1: what a script set, or the graph's.
[[nodiscard]] AYLO_PLUGIN_ANIMATION_API float layerWeight(const Animator& animator, const AnimGraph& graph,
                                                          std::size_t layer);

/// @brief Sets the weight of the layer whose name has the id @p name to @p weight in @p animator.
AYLO_PLUGIN_ANIMATION_API void setLayerWeight(Animator& animator, core::asset::AssetId name, float weight);

/// @return What multiplies the speed of the states of the layer @p layer of @p graph in @p animator (0: the base one):
/// what a script set, or 1.
[[nodiscard]] AYLO_PLUGIN_ANIMATION_API float layerSpeed(const Animator& animator, const AnimGraph& graph,
                                                         std::size_t layer);

/// @brief Sets what multiplies the speed of the layer whose name has the id @p name to @p speed in @p animator.
AYLO_PLUGIN_ANIMATION_API void setLayerSpeed(Animator& animator, core::asset::AssetId name, float speed);

/// @brief One step of the layer @p layer (1 or more) of @p graph, at @p cursor, whose state lasts @p duration (none:
/// not known yet), as stepGraph() does for the base layer.
/// @return The state entered in this step, or none.
AYLO_PLUGIN_ANIMATION_API std::optional<std::size_t> stepLayer(Animator& animator, const AnimGraph& graph,
                                                               std::size_t layer, LayerCursor& cursor,
                                                               std::optional<float> duration);

/// @brief One step of @p graph on @p animator, whose clip lasts @p duration seconds (none: not known yet).
/// @details It enters the first state when the animator is in none the graph knows (a new animator, or a state a
/// reload removed); it goes back to its state's clip, faded over AnimGraph::fade, when the animator plays another
/// (after resume, or a reload that changed the clip); else it passes the first transition, in the file's order, whose
/// exit time is reached and whose conditions all hold, and consumes the triggers it tested. One transition at most, and
/// none while the animator's `timeScale` freezes it: its triggers wait.
/// @return The state entered in this step, or none.
AYLO_PLUGIN_ANIMATION_API std::optional<std::size_t> stepGraph(Animator& animator, const AnimGraph& graph,
                                                               std::optional<float> duration);

}  // namespace aylo::plugins::animation
