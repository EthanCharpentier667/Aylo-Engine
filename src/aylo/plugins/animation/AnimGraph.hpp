/*
** EPITECH PROJECT, 2026
** aylo
** File description:
** AnimGraph
*/

#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "core/asset/AssetId.hpp"
#include "plugins/animation/BlendSpace.hpp"
#include "plugins/animation/Export.hpp"

namespace aylo::plugins::animation {

/// @brief The extension of the animation graph files.
inline constexpr std::string_view kAnimGraphExtension = ".animgraph";

/// @brief What a parameter of a graph holds. Every value is stored as a float: a bool or a trigger is 0 or 1.
enum class ParameterType : std::uint8_t {
    kFloat,    ///< Any number.
    kInt,      ///< A whole number.
    kBool,     ///< true (1) or false (0).
    kTrigger,  ///< Set by a script, consumed by the first transition it lets through.
};

/// @brief A parameter a game feeds the graph with.
struct GraphParameter {
    std::string name;           ///< Its name, unique in the graph.
    core::asset::AssetId id;    ///< AssetId::fromPath() of the name, as Animator::parameterNames holds it.
    ParameterType type{};       ///< What it holds.
    float defaultValue = 0.0F;  ///< Its value while no script set it.
};

/// @brief How a condition compares its parameter.
enum class Comparison : std::uint8_t {
    kSet,      ///< A trigger is set.
    kAbove,    ///< Greater than the value.
    kBelow,    ///< Less than the value.
    kEquals,   ///< Equal to the value.
    kDiffers,  ///< Not equal to the value.
};

/// @brief One test of a transition on a parameter.
struct GraphCondition {
    std::size_t parameter = 0;                ///< Its index in AnimGraph::parameters.
    Comparison comparison{Comparison::kSet};  ///< How it compares.
    float value = 0.0F;                       ///< What it compares with; unused by kSet.
};

/// @brief One clip of a blend state, at its place on the blend's axes.
struct GraphMotion {
    std::string clip;                 ///< The clip's name.
    core::asset::AssetId clipId;      ///< clipId() of it.
    std::string animationsPath;       ///< The clip's file; empty: the animator's skeleton's.
    core::asset::AssetId animations;  ///< AssetId::fromPath() of the file; none when empty.
    float x = 0.0F;                   ///< Where it plays alone on the first axis.
    float y = 0.0F;                   ///< Where it plays alone on the second axis; 0 in a 1D blend.
};

/// @brief A state: one clip, or a blend of several by one or two parameters, played while the graph is in it.
struct GraphState {
    std::string name;                  ///< Its name, unique in the graph.
    core::asset::AssetId id;           ///< AssetId::fromPath() of the name, as Animator::state holds it.
    std::string clip;                  ///< The clip's name; empty: the rest pose.
    core::asset::AssetId clipId;       ///< clipId() of it; none when empty.
    std::string animationsPath;        ///< The clip's file; empty: the animator's skeleton's.
    core::asset::AssetId animations;   ///< AssetId::fromPath() of the file; none when empty.
    float speed = 1.0F;                ///< The animator's speed in this state.
    bool loop = true;                  ///< Whether the clip loops.
    std::optional<std::size_t> x;      ///< The parameter of a blend's first axis, its index; none: one clip.
    std::optional<std::size_t> y;      ///< The parameter of a 2D blend's second axis; none: 1D.
    std::vector<GraphMotion> motions;  ///< A blend's clips, in the file's order.
    Triangulation triangulation;       ///< A 2D blend's triangles and edges, indices into motions.

    /// @return Whether it blends several clips (it has an `x` parameter).
    [[nodiscard]] bool isBlend() const noexcept { return x.has_value(); }
};

/// @brief A way from one state to another.
struct GraphTransition {
    std::optional<std::size_t> from;         ///< The state it leaves, its index; none: any state but `to`.
    std::size_t to = 0;                      ///< The state it enters, its index.
    float fade = 0.0F;                       ///< Seconds of crossfade.
    std::optional<float> exit;               ///< The part of the clip played before it may pass (1: its end).
    std::vector<GraphCondition> conditions;  ///< All must hold.
    std::size_t line = 0;                    ///< Its line in the file, for messages.
};

/// @brief An animation graph, read from a `.animgraph` file (docs/animation/format.md): parameters, states and the
/// transitions between them. The first state is where an animator starts.
struct AYLO_PLUGIN_ANIMATION_API AnimGraph {
    std::string path;                          ///< Its file, from the assets.
    float fade = 0.2F;                         ///< The crossfade into a state the graph goes back to (resume).
    std::vector<GraphParameter> parameters;    ///< In the file's order.
    std::vector<GraphState> states;            ///< In the file's order; never empty.
    std::vector<GraphTransition> transitions;  ///< In the file's order, which is their priority.

    /// @return The index of the state whose id is @p id, or none.
    [[nodiscard]] std::optional<std::size_t> findState(core::asset::AssetId id) const;
    /// @return The index of the state named @p name, or none.
    [[nodiscard]] std::optional<std::size_t> findState(std::string_view name) const;
    /// @return The index of the parameter named @p name, or none.
    [[nodiscard]] std::optional<std::size_t> findParameter(std::string_view name) const;
};

/// @brief Reads an animation graph from @p text, the content of the file @p path.
/// @throws exceptions::AnimGraphException Naming @p path, the line and the column, when the text is not a graph.
[[nodiscard]] AYLO_PLUGIN_ANIMATION_API AnimGraph readAnimGraph(std::string_view text, std::string_view path);

}  // namespace aylo::plugins::animation
