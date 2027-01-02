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

/// @brief A model that plays one part of a graph.
struct PartPreview {
    AnimationPreview model;                                   ///< At kPartOrigin.
    std::shared_ptr<const plugins::animation::AnimGraph> of;  ///< The graph the part is of; null: none played yet.
    std::size_t state{0};                                     ///< The state of it that plays.
    bool playing{true};                                       ///< Whether it plays, or is paused.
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

/// @brief Goes on for a frame: paused or not, and again from its start once a state that does not loop ended.
AYLO_EDITOR_API void updatePart(ecs::World& world, const PartPreview& preview);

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
