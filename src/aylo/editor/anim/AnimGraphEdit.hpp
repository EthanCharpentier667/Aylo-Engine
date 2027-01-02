/*
** EPITECH PROJECT, 2026
** aylo
** File description:
** AnimGraphEdit
*/

#pragma once

#include <cstddef>
#include <cstdint>
#include <glm/ext/vector_float2.hpp>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>

#include "editor/Export.hpp"
#include "plugins/animation/AnimGraph.hpp"

/// @brief The edits the Animator panel makes to an animation graph, with no ImGui, so tests drive them.
/// @details An edit changes the graph's lists and keeps their indices right (a transition's states, a layer's states,
/// a condition's parameter); the names and ids it does not fix are made again by checked(), which writes the graph
/// and reads it back as the game would. The panel shows only what checked() accepted, and its message otherwise.
namespace aylo::editor::anim {

/// @brief The id of the "Any state" node of a layer, which the transitions from `*` leave.
inline constexpr std::uint32_t kAnyStateNode = 0xFFFFFFFFU;

/// @brief Where a state with no place is drawn: in rows of kLayoutColumns, this far apart.
inline constexpr glm::vec2 kLayoutStep{220.0F, 110.0F};
inline constexpr std::size_t kLayoutColumns = 4;  ///< How many states a row of the layout holds.

/// @brief The graph an edit gave, as the game reads it, or why it cannot be.
struct GraphCheck {
    std::optional<plugins::animation::AnimGraph> graph;  ///< Read back from its text; none: refused.
    std::string error;                                   ///< Why it was refused; "": it was not.
};

/// @return @p graph written and read back: its ids, triangulations and defaults made again; or the reader's message.
[[nodiscard]] AYLO_EDITOR_API GraphCheck checked(const plugins::animation::AnimGraph& graph);

/// @return The node id of the state @p state in a node graph: never kAnyStateNode, the same for the same name.
[[nodiscard]] AYLO_EDITOR_API std::uint32_t nodeIdOf(const plugins::animation::GraphState& state) noexcept;

/// @return The index of the state whose node id is @p node, or none (the Any state node, or a state since removed).
[[nodiscard]] AYLO_EDITOR_API std::optional<std::size_t> stateOfNode(const plugins::animation::AnimGraph& graph,
                                                                     std::uint32_t node);

/// @return The node that stands for @p node of @p before once the graph became @p after: itself while its state is
/// there; else, when the graph has as many states, the one in its place, which was given another name. None: it is
/// gone.
[[nodiscard]] AYLO_EDITOR_API std::optional<std::uint32_t> nodeAfter(const plugins::animation::AnimGraph& before,
                                                                     const plugins::animation::AnimGraph& after,
                                                                     std::uint32_t node);

/// @return Where the state @p state is drawn: its place, or its slot in the layout of its layer.
[[nodiscard]] AYLO_EDITOR_API glm::vec2 placeOf(const plugins::animation::AnimGraph& graph, std::size_t state);

/// @brief How far left of its layer's states an "Any state" node with no place is drawn.
inline constexpr float kAnyStateGap = 220.0F;

/// @return Where the "Any state" node of the layer @p layer is drawn: its place, or left of the states of the layer.
[[nodiscard]] AYLO_EDITOR_API glm::vec2 anyStatePlaceOf(const plugins::animation::AnimGraph& graph, std::size_t layer);

/// @brief A node of a layer and where it is put.
struct NodePlace {
    std::uint32_t node = 0;  ///< nodeIdOf() of a state, or kAnyStateNode.
    glm::vec2 place{0.0F};   ///< Its top-left corner.
};

/// @brief Puts the nodes of @p places, of the layer @p layer, where they say. "Any state" keeps the place it had when
/// only states move: with none of its own, it would follow them.
AYLO_EDITOR_API void placeNodes(plugins::animation::AnimGraph& graph, std::size_t layer,
                                std::span<const NodePlace> places);

/// @return @p base, or `<base> 2`, `<base> 3`... the first that no state (or parameter, @p parameter; or layer,
/// @p layer) of @p graph has.
[[nodiscard]] AYLO_EDITOR_API std::string uniqueName(const plugins::animation::AnimGraph& graph, std::string_view base);
[[nodiscard]] AYLO_EDITOR_API std::string uniqueParameterName(const plugins::animation::AnimGraph& graph,
                                                              std::string_view base);
[[nodiscard]] AYLO_EDITOR_API std::string uniqueLayerName(const plugins::animation::AnimGraph& graph,
                                                          std::string_view base);

/// @brief Adds a state playing the rest pose to the layer @p layer, at @p place.
/// @return Its index.
AYLO_EDITOR_API std::size_t addState(plugins::animation::AnimGraph& graph, std::size_t layer, glm::vec2 place);

/// @brief What the New button writes in a file: a state playing the model's own "Idle".
inline constexpr std::string_view kNewGraph = R"([state name="idle" clip="Idle"])";

/// @brief Adds a state to the layer @p layer for each clip of @p clips, the clips of the file @p file (a path in the
/// assets), in rows from @p place. A clip of that file the layer plays already gets none, so a file dropped again only
/// adds its new clips.
/// @details A state is named after its clip, without the armature Blender's FBX export puts before it
/// (`Armature|Walk`), or after the file for the clips that Mixamo all names `mixamo.com`. A graph still as kNewGraph
/// wrote it loses its one state, and starts in the first clip whose name holds "idle", or in the first one.
/// @return How many states were added.
AYLO_EDITOR_API std::size_t addClipStates(plugins::animation::AnimGraph& graph, std::size_t layer,
                                          std::string_view file, std::span<const std::string> clips, glm::vec2 place);

/// @return The clip to play once the file is one with @p clips: @p clip when the file has it (or when @p clips is
/// empty: not known), else its first.
[[nodiscard]] AYLO_EDITOR_API std::string clipAmong(std::span<const std::string> clips, std::string_view clip);

/// @brief Removes the state @p state and the transitions that leave or enter it.
/// @return False, and nothing changed, when it is the last state of its layer: a layer has one at least.
AYLO_EDITOR_API bool removeState(plugins::animation::AnimGraph& graph, std::size_t state);

/// @brief Makes @p state the first of its layer: the one an animator enters first.
AYLO_EDITOR_API void setEntryState(plugins::animation::AnimGraph& graph, std::size_t state);

/// @brief Makes the state @p state blend its clip along the first float or int parameter: one motion, its clip.
/// @return Why it cannot, when the graph has no such parameter; "": done.
AYLO_EDITOR_API std::string makeBlend(plugins::animation::AnimGraph& graph, std::size_t state);

/// @brief Makes the blend state @p state play one clip again: its first motion's.
AYLO_EDITOR_API void makeSingle(plugins::animation::AnimGraph& graph, std::size_t state);

/// @brief Adds a transition from @p from (none: any state) to @p to, passing at the end of the clip (`exit` 1).
/// @return Its index.
AYLO_EDITOR_API std::size_t addTransition(plugins::animation::AnimGraph& graph, std::optional<std::size_t> from,
                                          std::size_t to);

/// @brief Removes the transition @p transition.
AYLO_EDITOR_API void removeTransition(plugins::animation::AnimGraph& graph, std::size_t transition);

/// @brief Swaps the transition @p transition with the one before it (@p earlier) or after it: their priority.
/// @return The transition's new index; itself at an end of the list.
AYLO_EDITOR_API std::size_t moveTransition(plugins::animation::AnimGraph& graph, std::size_t transition, bool earlier);

/// @brief Adds a condition on the first parameter to the transition @p transition, comparing as its type allows.
/// @return False when the graph has no parameter.
AYLO_EDITOR_API bool addCondition(plugins::animation::AnimGraph& graph, std::size_t transition);

/// @brief Removes the condition @p condition of @p transition; one left with none passes at the end of the clip.
AYLO_EDITOR_API void removeCondition(plugins::animation::AnimGraph& graph, std::size_t transition,
                                     std::size_t condition);

/// @brief Makes @p condition test the parameter @p parameter, comparing as its type allows.
AYLO_EDITOR_API void setConditionParameter(plugins::animation::GraphCondition& condition,
                                           const plugins::animation::AnimGraph& graph, std::size_t parameter);

/// @brief Adds a parameter of type @p type.
/// @return Its index.
AYLO_EDITOR_API std::size_t addParameter(plugins::animation::AnimGraph& graph, plugins::animation::ParameterType type);

/// @brief Gives the parameter @p parameter the type @p type: its default and the conditions on it follow.
AYLO_EDITOR_API void setParameterType(plugins::animation::AnimGraph& graph, std::size_t parameter,
                                      plugins::animation::ParameterType type);

/// @brief Removes the parameter @p parameter and the conditions on it.
/// @return Why it cannot, when a blend state follows it; "": done.
AYLO_EDITOR_API std::string removeParameter(plugins::animation::AnimGraph& graph, std::size_t parameter);

/// @brief Adds a layer over the others, with one state.
/// @return Its index.
AYLO_EDITOR_API std::size_t addLayer(plugins::animation::AnimGraph& graph);

/// @brief Removes the layer @p layer (not the base one, 0), its states and their transitions.
AYLO_EDITOR_API void removeLayer(plugins::animation::AnimGraph& graph, std::size_t layer);

/// @brief Adds the bone @p bone to the mask of the layer @p layer, with the bones under it when @p subtree.
/// @return False, and nothing changed, when the name is empty or the mask has it already that way.
AYLO_EDITOR_API bool addMaskBone(plugins::animation::AnimGraph& graph, std::size_t layer, std::string_view bone,
                                 bool subtree);

/// @brief Makes the bone @p index of the mask of the layer @p layer, one of its `subtree` ones (@p subtree) or of its
/// `bone` ones, one of the others: with or without the bones under it.
AYLO_EDITOR_API void switchMaskBone(plugins::animation::AnimGraph& graph, std::size_t layer, std::size_t index,
                                    bool subtree);

/// @return The index of the `[clip]` section of the clip @p clip that names no file (the clip of that name in any
/// file, as the editor places markers), or none.
[[nodiscard]] AYLO_EDITOR_API std::optional<std::size_t> clipSectionOf(const plugins::animation::AnimGraph& graph,
                                                                       std::string_view clip);

/// @brief Adds a marker named "event" to the clip @p clip at @p at (a part of it, 0 to 1), an interval to @p to when
/// given; its `[clip]` section is made if it has none.
/// @return The index of the section and of the marker in it.
AYLO_EDITOR_API std::pair<std::size_t, std::size_t> addMarker(plugins::animation::AnimGraph& graph,
                                                              std::string_view clip, float at,
                                                              std::optional<float> to = std::nullopt);

/// @brief Removes the marker @p marker of the section @p section, and the section once it has none.
AYLO_EDITOR_API void removeMarker(plugins::animation::AnimGraph& graph, std::size_t section, std::size_t marker);

/// @brief Moves @p marker by @p by (parts of the clip), kept within the clip: an interval keeps its length.
AYLO_EDITOR_API void moveMarker(plugins::animation::GraphMarker& marker, float by);

}  // namespace aylo::editor::anim
