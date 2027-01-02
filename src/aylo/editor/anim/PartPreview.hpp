/*
** EPITECH PROJECT, 2027
** aylo
** File description:
** PartPreview
*/

#pragma once

#include <cstddef>
#include <glm/ext/vector_float3.hpp>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "editor/Export.hpp"
#include "editor/anim/AnimationPreview.hpp"
#include "plugins/animation/AnimGraph.hpp"

/// @brief One part of an animation graph played alone on a model, for the Animator panel, with no ImGui, so tests drive
/// it. The Animation panel's preview goes on beside it.
namespace aylo::editor::anim {

/// @brief Where the Animator panel shows its model: far from the game, the Actor tabs and kPreviewOrigin.
inline constexpr glm::vec3 kPartOrigin{-2.0e4F, 0.0F, -2.0e4F};

/// @brief A model that plays one part of a graph: a state, or a transition from one to another.
struct PartPreview {
    AnimationPreview model;                                   ///< At kPartOrigin.
    std::shared_ptr<const plugins::animation::AnimGraph> of;  ///< The graph the part is of; null: none played yet.
    std::size_t state{0};                                     ///< The state of it that plays, or that is left.
    std::optional<std::size_t> transition;                    ///< The transition of it that plays; none: the state.
    float time{0.0F};    ///< Seconds since the start of the picture of a transition (timesOf()).
    bool playing{true};  ///< Whether it plays, or is paused.
};

/// @return The state @p state of @p graph as a graph of its own, with the same parameters: it never leaves it, and
/// plays it on the whole body, in place.
[[nodiscard]] AYLO_EDITOR_API plugins::animation::AnimGraph stateAlone(const plugins::animation::AnimGraph& graph,
                                                                       std::size_t state);

/// @brief Shows the model or the capsule @p file at kPartOrigin.
/// @return The preview, or why it could not be made (@p error).
[[nodiscard]] AYLO_EDITOR_API std::optional<PartPreview> previewPart(ecs::World& world, std::string_view file,
                                                                     std::string& error);

/// @brief Plays the state @p state of @p graph alone on @p preview, from its start; one that plays already goes on, as
/// @p graph has it now, its parameters where they are.
AYLO_EDITOR_API void playState(ecs::World& world, PartPreview& preview,
                               std::shared_ptr<const plugins::animation::AnimGraph> graph, std::size_t state);

/// @return The state the transition @p transition of @p graph is shown from: the one it leaves, or for one from any
/// state, the first of its layer it may leave.
[[nodiscard]] AYLO_EDITOR_API std::size_t leftBy(const plugins::animation::AnimGraph& graph, std::size_t transition);

/// @brief Plays the transition @p transition of @p graph alone on @p preview, over and over: the state it leaves, the
/// crossfade, the state it enters. Its conditions do not count. One that plays already goes on, as @p graph has it now.
AYLO_EDITOR_API void playTransition(ecs::World& world, PartPreview& preview,
                                    std::shared_ptr<const plugins::animation::AnimGraph> graph, std::size_t transition);

/// @brief The picture of a transition, in seconds from its start.
struct TransitionTimes {
    float leaves{0.0F};  ///< When the crossfade starts.
    float fade{0.0F};    ///< How long it lasts.
    float length{0.0F};  ///< When the picture ends, and starts again.
};

/// @return Those of the transition @p preview plays: it leaves its state at the part of the clip its `exit` says.
[[nodiscard]] AYLO_EDITOR_API TransitionTimes timesOf(ecs::World& world, const PartPreview& preview);

/// @brief Goes on for a frame of @p seconds: paused or not, a transition posed where its time is, and a state that does
/// not loop again from its start once it ended.
AYLO_EDITOR_API void updatePart(ecs::World& world, PartPreview& preview, float seconds);

/// @return The weight of each motion of the blend @p preview plays, now; empty when it plays none.
[[nodiscard]] AYLO_EDITOR_API std::vector<float> weightsOf(const ecs::World& world, const PartPreview& preview);

/// @brief The values of a blend's axis worth trying.
struct AxisRange {
    float min{0.0F};  ///< Where its first motion plays alone.
    float max{0.0F};  ///< Where its last does.
};

/// @return From the first motion of @p blend to the last on its first axis, or on its second (@p second); one unit wide
/// at least.
[[nodiscard]] AYLO_EDITOR_API AxisRange rangeOf(const plugins::animation::GraphState& blend, bool second) noexcept;

}  // namespace aylo::editor::anim
