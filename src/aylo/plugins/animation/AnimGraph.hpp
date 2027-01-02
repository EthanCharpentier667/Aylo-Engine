/*
** EPITECH PROJECT, 2026
** aylo
** File description:
** AnimGraph
*/

#pragma once

#include <cstddef>
#include <cstdint>
#include <glm/ext/vector_float2.hpp>
#include <glm/ext/vector_float3.hpp>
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
    kAtLeast,  ///< Greater than or equal to the value.
    kAtMost,   ///< Less than or equal to the value.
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
    std::size_t layer = 0;             ///< The layer it belongs to, its index in AnimGraph::layers.
    bool rootMotion = false;           ///< Whether its root bone's motion moves the entity (base layer only).
    std::optional<glm::vec2> place;    ///< Where the editor's Animator panel draws it; none: laid out there.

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

/// @brief How a layer puts its pose over the layers below it.
enum class LayerMode : std::uint8_t {
    kOverride,  ///< Its pose replaces theirs, by its weight.
    kAdditive,  ///< What its clips do on top of their first key is added to their pose, by its weight.
};

/// @brief The name of the layer every graph has, made of the states before the first `[layer]`.
inline constexpr std::string_view kBaseLayer = "base";

/// @brief A layer: a state machine of its own over the layers before it, on the bones of its mask.
struct GraphLayer {
    std::string name;                      ///< Its name, unique in the graph; kBaseLayer for the first.
    core::asset::AssetId id;               ///< AssetId::fromPath() of the name, as Animator::layerNames holds it.
    LayerMode mode{LayerMode::kOverride};  ///< How its pose goes over the ones below.
    float weight = 1.0F;                   ///< Its weight while no script set it, 0 to 1.
    std::vector<std::string> subtrees;     ///< The mask: these bones and every bone under them.
    std::vector<std::string> bones;        ///< The mask: these bones alone. Both empty: every bone.
    std::vector<std::size_t> states;    ///< Its states, indices in AnimGraph::states, in the file's order; never empty.
    std::optional<glm::vec2> anyPlace;  ///< Where the editor's Animator panel draws its "Any state"; none: there.
};

/// @brief Which sides of the network hear a marker.
enum class MarkerSide : std::uint8_t {
    kBoth,    ///< The server and the clients.
    kServer,  ///< The server only: hit windows, gameplay.
    kClient,  ///< The clients only: sounds, particles.
};

/// @brief A marker of a clip: an instant (`to` none) or an interval, in parts of the clip (0 its start, 1 its end).
struct GraphMarker {
    std::string name;                    ///< Its name, as scripts read it in AnimationMarker::name.
    float from = 0.0F;                   ///< Where it is, or where the interval begins.
    std::optional<float> to;             ///< Where the interval ends; none: an instant.
    MarkerSide side{MarkerSide::kBoth};  ///< Who hears it.
};

/// @brief The markers of one clip, from a `[clip]` section.
struct GraphClip {
    std::string clip;                  ///< The clip's name.
    core::asset::AssetId clipId;       ///< clipId() of it.
    std::string animationsPath;        ///< Its file; empty: the clip of that name in any file.
    core::asset::AssetId animations;   ///< AssetId::fromPath() of the file; none when empty.
    std::vector<GraphMarker> markers;  ///< In the file's order.
};

/// @brief What a body of a ragdoll may do, seen from the body it hangs from.
enum class RagdollJoint : std::uint8_t {
    kCone,   ///< Swing every way within a cone, and twist: a neck, a shoulder, a hip.
    kHinge,  ///< Turn around one axis: a knee, an elbow.
    kFixed,  ///< Nothing.
};

/// @brief One body of a ragdoll: the bone it moves, its capsule from the bone to its tip, and the joint that hangs it
/// from the body of its nearest ancestor. The angles are in degrees, from the skeleton's rest pose.
struct GraphRagdollBody {
    std::string bone;                         ///< The bone it moves, unique in the section.
    core::asset::AssetId boneId;              ///< boneId() of it.
    std::string tip;                          ///< The bone its capsule reaches; empty: the bone's first child.
    float radius = 0.06F;                     ///< Of the capsule, in metres.
    float mass = 3.0F;                        ///< In kilograms.
    RagdollJoint joint{RagdollJoint::kCone};  ///< How it hangs; unused by the root body.
    float swing = 45.0F;                      ///< kCone: how far it leans from the rest pose, 0 to 180.
    float twist = 20.0F;                      ///< kCone: how far it turns on itself, each way, 0 to 180.
    glm::vec3 axis{1.0F, 0.0F, 0.0F};         ///< kHinge: what it turns around, in the bone's axes.
    float min = 0.0F;                         ///< kHinge: the least angle, -180 to 0.
    float max = 0.0F;                         ///< kHinge: the greatest angle, 0 to 180.
};

/// @brief An animation graph, read from a `.animgraph` file (docs/animation/format.md): parameters, states and the
/// transitions between them, in layers. The first state is where an animator starts; the first state of each other
/// layer is where it starts.
struct AYLO_PLUGIN_ANIMATION_API AnimGraph {
    std::string path;                          ///< Its file, from the assets.
    float fade = 0.2F;                         ///< The crossfade into a state the graph goes back to (resume).
    std::string root;                          ///< The bone whose motion is root motion; empty: the first root bone.
    std::vector<GraphParameter> parameters;    ///< In the file's order.
    std::vector<GraphState> states;            ///< In the file's order; never empty.
    std::vector<GraphTransition> transitions;  ///< In the file's order, which is their priority.
    std::vector<GraphLayer> layers;            ///< The base layer first, then the `[layer]` sections in order.
    std::vector<GraphClip> clips;              ///< The markers of clips, from the `[clip]` sections.
    std::vector<GraphRagdollBody> ragdoll;     ///< The bodies of the `[ragdoll]` section; empty: none.

    /// @return The index of the state whose id is @p id, or none.
    [[nodiscard]] std::optional<std::size_t> findState(core::asset::AssetId id) const;
    /// @return The index of the state named @p name, or none.
    [[nodiscard]] std::optional<std::size_t> findState(std::string_view name) const;
    /// @return The index of the layer named @p name, or none.
    [[nodiscard]] std::optional<std::size_t> findLayer(std::string_view name) const;
    /// @return The markers of the clip @p clip of the file @p file, or null when it has none.
    [[nodiscard]] const GraphClip* findClip(core::asset::AssetId file, core::asset::AssetId clip) const;
    /// @return The index of the parameter named @p name, or none.
    [[nodiscard]] std::optional<std::size_t> findParameter(std::string_view name) const;
};

/// @brief Reads an animation graph from @p text, the content of the file @p path.
/// @throws exceptions::AnimGraphException Naming @p path, the line and the column, when the text is not a graph.
[[nodiscard]] AYLO_PLUGIN_ANIMATION_API AnimGraph readAnimGraph(std::string_view text, std::string_view path);

/// @brief Writes @p graph as the text of a `.animgraph` file, which readAnimGraph() reads back to the same graph.
/// @details Its sections come in this order: the header, the parameters, the states of each layer after its `[layer]`,
/// the transitions in their order, the clips, then the ragdoll. A value equal to its default is left out. Comments and
/// the order of a hand-written file are not kept.
[[nodiscard]] AYLO_PLUGIN_ANIMATION_API std::string writeAnimGraph(const AnimGraph& graph);

}  // namespace aylo::plugins::animation
