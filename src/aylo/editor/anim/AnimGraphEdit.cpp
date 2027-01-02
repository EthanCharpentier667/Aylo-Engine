/*
** EPITECH PROJECT, 2026
** aylo
** File description:
** AnimGraphEdit
*/

#include "editor/anim/AnimGraphEdit.hpp"

#include <algorithm>
#include <cctype>
#include <cstddef>
#include <cstdint>
#include <exception>
#include <filesystem>
#include <format>
#include <functional>
#include <glm/common.hpp>
#include <glm/ext/vector_float2.hpp>
#include <iterator>
#include <limits>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "core/asset/AssetId.hpp"
#include "plugins/animation/AnimGraph.hpp"
#include "plugins/animation/Animator.hpp"

namespace aylo::editor::anim {
namespace {
namespace animation = plugins::animation;
using animation::AnimGraph;
using animation::Comparison;
using animation::ParameterType;

constexpr std::string_view kMixamoClip = "mixamo.com";  ///< The name Mixamo gives to every clip.
constexpr unsigned kHalfBits = 32;  ///< How far the high half of an id is shifted to fold it on the low one.

/// @return @p base, or `<base> n` from 2, the first @p taken refuses.
template <typename Taken>
std::string firstFree(std::string_view base, const Taken& taken) {
    std::string name{base};
    for (int suffix = 2; taken(name); ++suffix) {
        name = std::format("{} {}", base, suffix);
    }
    return name;
}

/// @return Whether @p type holds a number a blend can follow.
bool isNumber(ParameterType type) { return type == ParameterType::kFloat || type == ParameterType::kInt; }

/// @brief Moves the index @p index down by one when it is past @p removed.
void shiftPast(std::size_t& index, std::size_t removed) {
    if (index > removed) {
        --index;
    }
}

/// @brief Removes the state @p state, its transitions and its place in its layer, with no check.
void eraseState(AnimGraph& graph, std::size_t state) {
    std::erase_if(graph.transitions, [state](const animation::GraphTransition& transition) {
        return transition.to == state || transition.from == std::optional{state};
    });
    for (animation::GraphTransition& transition : graph.transitions) {
        shiftPast(transition.to, state);
        if (transition.from) {
            shiftPast(*transition.from, state);
        }
    }
    for (animation::GraphLayer& layer : graph.layers) {
        std::erase(layer.states, state);
        for (std::size_t& index : layer.states) {
            shiftPast(index, state);
        }
    }
    graph.states.erase(std::next(graph.states.begin(), static_cast<std::ptrdiff_t>(state)));
}

/// @return The name a state playing the clip @p clip of @p file starts with (addClipStates()).
std::string stateNameFor(std::string_view clip, std::string_view file) {
    if (const std::size_t bar = clip.rfind('|'); bar != std::string_view::npos) {
        clip.remove_prefix(bar + 1);
    }
    return clip.empty() || clip == kMixamoClip ? std::filesystem::path{file}.stem().string() : std::string{clip};
}

/// @return Whether a state of the layer @p layer plays the clip @p clip of @p file, alone or in a blend.
bool playsClip(const AnimGraph& graph, std::size_t layer, std::string_view file, std::string_view clip) {
    return std::ranges::any_of(graph.layers.at(layer).states, [&](std::size_t index) {
        const animation::GraphState& state = graph.states.at(index);
        return (state.clip == clip && state.animationsPath == file) ||
               std::ranges::any_of(state.motions, [&](const animation::GraphMotion& motion) {
                   return motion.clip == clip && motion.animationsPath == file;
               });
    });
}

/// @return Whether @p graph is still what the New button wrote.
bool isNewGraph(const AnimGraph& graph) {
    return animation::writeAnimGraph(graph) == animation::writeAnimGraph(animation::readAnimGraph(kNewGraph, ""));
}

/// @return Whether @p name holds "idle", in any case.
bool isIdle(std::string_view name) {
    constexpr std::string_view kIdle = "idle";
    return !std::ranges::search(name, kIdle, {}, [](unsigned char letter) {
                return static_cast<char>(std::tolower(letter));
            }).empty();
}

/// @brief Makes @p condition compare as the type of its parameter allows.
void fitComparison(animation::GraphCondition& condition, ParameterType type) {
    switch (type) {
        case ParameterType::kTrigger:
            condition.comparison = Comparison::kSet;
            condition.value = 0.0F;
            break;
        case ParameterType::kBool:
            if (condition.comparison != Comparison::kEquals && condition.comparison != Comparison::kDiffers) {
                condition.comparison = Comparison::kEquals;
            }
            condition.value = condition.value != 0.0F ? 1.0F : 0.0F;
            break;
        case ParameterType::kInt:
        case ParameterType::kFloat:
            if (condition.comparison == Comparison::kSet) {
                condition.comparison = Comparison::kAbove;
            }
            break;
    }
}
}  // namespace

GraphCheck checked(const AnimGraph& graph) {
    try {
        return GraphCheck{.graph = animation::readAnimGraph(animation::writeAnimGraph(graph), graph.path), .error = {}};
    } catch (const std::exception& error) {
        return GraphCheck{.graph = std::nullopt, .error = error.what()};
    }
}

std::uint32_t nodeIdOf(const animation::GraphState& state) noexcept {
    const std::uint64_t value = state.id.value;
    const auto folded = static_cast<std::uint32_t>(value ^ (value >> kHalfBits));
    return folded == kAnyStateNode ? 0U : folded;
}

std::optional<std::size_t> stateOfNode(const AnimGraph& graph, std::uint32_t node) {
    if (node == kAnyStateNode) {
        return std::nullopt;
    }
    const auto found = std::ranges::find(graph.states, node, nodeIdOf);
    return found != graph.states.end() ? std::optional{static_cast<std::size_t>(found - graph.states.begin())}
                                       : std::nullopt;
}

std::optional<std::uint32_t> nodeAfter(const AnimGraph& before, const AnimGraph& after, std::uint32_t node) {
    if (node == kAnyStateNode || stateOfNode(after, node)) {
        return node;
    }
    const std::optional<std::size_t> index = stateOfNode(before, node);
    if (!index || before.states.size() != after.states.size()) {
        return std::nullopt;
    }
    return nodeIdOf(after.states.at(*index));
}

glm::vec2 placeOf(const AnimGraph& graph, std::size_t state) {
    const animation::GraphState& read = graph.states.at(state);
    if (read.place) {
        return *read.place;
    }
    const std::vector<std::size_t>& layer = graph.layers.at(read.layer).states;
    const auto slot = static_cast<std::size_t>(std::ranges::find(layer, state) - layer.begin());
    const std::size_t column = slot % kLayoutColumns;
    const std::size_t row = slot / kLayoutColumns;
    return glm::vec2{static_cast<float>(column), static_cast<float>(row)} * kLayoutStep;
}

glm::vec2 anyStatePlaceOf(const AnimGraph& graph, std::size_t layer) {
    const animation::GraphLayer& read = graph.layers.at(layer);
    if (read.anyPlace) {
        return *read.anyPlace;
    }
    glm::vec2 corner{std::numeric_limits<float>::max()};
    for (const std::size_t state : read.states) {
        corner = glm::min(corner, placeOf(graph, state));
    }
    return corner - glm::vec2{kAnyStateGap, 0.0F};
}

void placeNodes(AnimGraph& graph, std::size_t layer, std::span<const NodePlace> places) {
    graph.layers.at(layer).anyPlace = anyStatePlaceOf(graph, layer);  // before the states it is measured from move
    for (const NodePlace& moved : places) {
        if (moved.node == kAnyStateNode) {
            graph.layers.at(layer).anyPlace = moved.place;
        } else if (const std::optional<std::size_t> state = stateOfNode(graph, moved.node)) {
            graph.states.at(*state).place = moved.place;
        }
    }
}

std::string uniqueName(const AnimGraph& graph, std::string_view base) {
    return firstFree(base, [&graph](const std::string& name) { return graph.findState(name).has_value(); });
}

std::string uniqueParameterName(const AnimGraph& graph, std::string_view base) {
    return firstFree(base, [&graph](const std::string& name) { return graph.findParameter(name).has_value(); });
}

std::string uniqueLayerName(const AnimGraph& graph, std::string_view base) {
    return firstFree(base, [&graph](const std::string& name) { return graph.findLayer(name).has_value(); });
}

std::size_t addState(AnimGraph& graph, std::size_t layer, glm::vec2 place) {
    animation::GraphState state{.name = uniqueName(graph, "state")};
    state.id = core::asset::AssetId::fromPath(std::filesystem::path{state.name});
    state.layer = layer;
    state.place = place;
    graph.layers.at(layer).states.push_back(graph.states.size());
    graph.states.push_back(std::move(state));
    return graph.states.size() - 1;
}

std::size_t addClipStates(AnimGraph& graph, std::size_t layer, std::string_view file,
                          std::span<const std::string> clips, glm::vec2 place) {
    // The state of a new graph leaves its name to a clip, and is erased once there is another.
    const bool replaces = isNewGraph(graph) && !clips.empty();
    if (replaces) {
        graph.states.front().name.clear();
    }
    std::vector<std::size_t> added;
    for (const std::string& clip : clips) {
        if (playsClip(graph, layer, file, clip)) {
            continue;
        }
        const std::size_t column = added.size() % kLayoutColumns;
        const std::size_t row = added.size() / kLayoutColumns;
        const glm::vec2 slot{static_cast<float>(column), static_cast<float>(row)};
        const std::size_t index = addState(graph, layer, place + (slot * kLayoutStep));
        animation::GraphState& state = graph.states.at(index);
        state.name.clear();  // so that its first name takes no number from a clip named "state"
        state.name = uniqueName(graph, stateNameFor(clip, file));
        state.id = core::asset::AssetId::fromPath(std::filesystem::path{state.name});
        state.clip = clip;
        state.animationsPath = file;
        added.push_back(index);
    }
    if (replaces) {
        const auto idle =
            std::ranges::find_if(added, [&graph](std::size_t index) { return isIdle(graph.states.at(index).clip); });
        setEntryState(graph, idle != added.end() ? *idle : added.front());
        eraseState(graph, 0);
    }
    return added.size();
}

std::string clipAmong(std::span<const std::string> clips, std::string_view clip) {
    return clips.empty() || std::ranges::contains(clips, clip) ? std::string{clip} : clips.front();
}

bool removeState(AnimGraph& graph, std::size_t state) {
    if (graph.layers.at(graph.states.at(state).layer).states.size() <= 1) {
        return false;
    }
    eraseState(graph, state);
    return true;
}

void setEntryState(AnimGraph& graph, std::size_t state) {
    std::vector<std::size_t>& layer = graph.layers.at(graph.states.at(state).layer).states;
    std::erase(layer, state);
    layer.insert(layer.begin(), state);
}

std::string makeBlend(AnimGraph& graph, std::size_t state) {
    const auto axis = std::ranges::find_if(
        graph.parameters, [](const animation::GraphParameter& parameter) { return isNumber(parameter.type); });
    if (axis == graph.parameters.end()) {
        return "A blend follows a float or int parameter: add one first";
    }
    animation::GraphState& blend = graph.states.at(state);
    blend.x = static_cast<std::size_t>(axis - graph.parameters.begin());
    blend.y.reset();
    blend.motions = {animation::GraphMotion{.clip = blend.clip.empty() ? std::string{"Idle"} : blend.clip,
                                            .animationsPath = blend.animationsPath}};
    blend.clip.clear();
    blend.animationsPath.clear();
    return {};
}

void makeSingle(AnimGraph& graph, std::size_t state) {
    animation::GraphState& single = graph.states.at(state);
    if (!single.motions.empty()) {
        single.clip = single.motions.front().clip;
        single.animationsPath = single.motions.front().animationsPath;
    }
    single.x.reset();
    single.y.reset();
    single.motions.clear();
}

std::size_t addTransition(AnimGraph& graph, std::optional<std::size_t> from, std::size_t to) {
    graph.transitions.push_back(
        animation::GraphTransition{.from = from, .to = to, .fade = graph.fade, .exit = 1.0F, .conditions = {}});
    return graph.transitions.size() - 1;
}

void removeTransition(AnimGraph& graph, std::size_t transition) {
    graph.transitions.erase(std::next(graph.transitions.begin(), static_cast<std::ptrdiff_t>(transition)));
}

std::size_t moveTransition(AnimGraph& graph, std::size_t transition, bool earlier) {
    if (earlier ? transition == 0 : transition + 1 >= graph.transitions.size()) {
        return transition;
    }
    const std::size_t other = earlier ? transition - 1 : transition + 1;
    std::swap(graph.transitions.at(transition), graph.transitions.at(other));
    return other;
}

bool addCondition(AnimGraph& graph, std::size_t transition) {
    if (graph.parameters.empty()) {
        return false;
    }
    animation::GraphCondition condition;
    setConditionParameter(condition, graph, 0);
    graph.transitions.at(transition).conditions.push_back(condition);
    return true;
}

void removeCondition(AnimGraph& graph, std::size_t transition, std::size_t condition) {
    animation::GraphTransition& edited = graph.transitions.at(transition);
    edited.conditions.erase(std::next(edited.conditions.begin(), static_cast<std::ptrdiff_t>(condition)));
    if (edited.conditions.empty() && !edited.exit) {
        edited.exit = 1.0F;
    }
}

void setConditionParameter(animation::GraphCondition& condition, const AnimGraph& graph, std::size_t parameter) {
    condition.parameter = parameter;
    fitComparison(condition, graph.parameters.at(parameter).type);
}

std::size_t addParameter(AnimGraph& graph, ParameterType type) {
    animation::GraphParameter parameter{.name = uniqueParameterName(graph, "parameter")};
    parameter.id = core::asset::AssetId::fromPath(std::filesystem::path{parameter.name});
    parameter.type = type;
    graph.parameters.push_back(std::move(parameter));
    return graph.parameters.size() - 1;
}

void setParameterType(AnimGraph& graph, std::size_t parameter, ParameterType type) {
    animation::GraphParameter& edited = graph.parameters.at(parameter);
    edited.type = type;
    if (type == ParameterType::kTrigger) {
        edited.defaultValue = 0.0F;
    } else if (type == ParameterType::kBool) {
        edited.defaultValue = edited.defaultValue != 0.0F ? 1.0F : 0.0F;
    } else if (type == ParameterType::kInt) {
        edited.defaultValue = static_cast<float>(static_cast<int>(edited.defaultValue));
    }
    for (animation::GraphTransition& transition : graph.transitions) {
        for (animation::GraphCondition& condition : transition.conditions) {
            if (condition.parameter == parameter) {
                fitComparison(condition, type);
            }
        }
    }
}

std::string removeParameter(AnimGraph& graph, std::size_t parameter) {
    for (const animation::GraphState& state : graph.states) {
        if (state.x == std::optional{parameter} || state.y == std::optional{parameter}) {
            return std::format("The blend state '{}' follows it: give it another parameter first", state.name);
        }
    }
    for (animation::GraphTransition& transition : graph.transitions) {
        std::erase_if(transition.conditions, [parameter](const animation::GraphCondition& condition) {
            return condition.parameter == parameter;
        });
        for (animation::GraphCondition& condition : transition.conditions) {
            shiftPast(condition.parameter, parameter);
        }
        if (transition.conditions.empty() && !transition.exit) {
            transition.exit = 1.0F;
        }
    }
    for (animation::GraphState& state : graph.states) {
        if (state.x) {
            shiftPast(*state.x, parameter);
        }
        if (state.y) {
            shiftPast(*state.y, parameter);
        }
    }
    graph.parameters.erase(std::next(graph.parameters.begin(), static_cast<std::ptrdiff_t>(parameter)));
    return {};
}

std::size_t addLayer(AnimGraph& graph) {
    animation::GraphLayer layer{.name = uniqueLayerName(graph, "layer")};
    layer.id = core::asset::AssetId::fromPath(std::filesystem::path{layer.name});
    graph.layers.push_back(std::move(layer));
    const std::size_t index = graph.layers.size() - 1;
    addState(graph, index, glm::vec2{0.0F});
    return index;
}

void removeLayer(AnimGraph& graph, std::size_t layer) {
    if (layer == 0 || layer >= graph.layers.size()) {
        return;
    }
    std::vector<std::size_t> states = graph.layers.at(layer).states;
    std::ranges::sort(states, std::greater{});  // the highest first: the lower ones stay put
    for (const std::size_t state : states) {
        eraseState(graph, state);
    }
    graph.layers.erase(std::next(graph.layers.begin(), static_cast<std::ptrdiff_t>(layer)));
    for (animation::GraphState& state : graph.states) {
        shiftPast(state.layer, layer);
    }
}

bool addMaskBone(AnimGraph& graph, std::size_t layer, std::string_view bone, bool subtree) {
    std::vector<std::string>& bones = subtree ? graph.layers.at(layer).subtrees : graph.layers.at(layer).bones;
    if (bone.empty() || std::ranges::find(bones, bone) != bones.end()) {
        return false;
    }
    bones.emplace_back(bone);
    return true;
}

void switchMaskBone(AnimGraph& graph, std::size_t layer, std::size_t index, bool subtree) {
    std::vector<std::string>& bones = subtree ? graph.layers.at(layer).subtrees : graph.layers.at(layer).bones;
    const std::string bone = bones.at(index);
    bones.erase(std::next(bones.begin(), static_cast<std::ptrdiff_t>(index)));
    addMaskBone(graph, layer, bone, !subtree);
}

std::optional<std::size_t> clipSectionOf(const AnimGraph& graph, std::string_view clip) {
    const auto found = std::ranges::find_if(graph.clips, [clip](const animation::GraphClip& section) {
        return section.clip == clip && section.animationsPath.empty();
    });
    return found != graph.clips.end() ? std::optional{static_cast<std::size_t>(found - graph.clips.begin())}
                                      : std::nullopt;
}

std::pair<std::size_t, std::size_t> addMarker(AnimGraph& graph, std::string_view clip, float at,
                                              std::optional<float> to) {
    std::optional<std::size_t> section = clipSectionOf(graph, clip);
    if (!section) {
        graph.clips.push_back(animation::GraphClip{.clip = std::string{clip}, .clipId = animation::clipId(clip)});
        section = graph.clips.size() - 1;
    }
    animation::GraphClip& markers = graph.clips.at(*section);
    const float from = std::clamp(at, 0.0F, 1.0F);
    markers.markers.push_back(animation::GraphMarker{
        .name = "event", .from = from, .to = to ? std::optional{std::clamp(*to, from, 1.0F)} : std::nullopt});
    return {*section, markers.markers.size() - 1};
}

void removeMarker(AnimGraph& graph, std::size_t section, std::size_t marker) {
    std::vector<animation::GraphMarker>& markers = graph.clips.at(section).markers;
    markers.erase(std::next(markers.begin(), static_cast<std::ptrdiff_t>(marker)));
    if (markers.empty()) {
        graph.clips.erase(std::next(graph.clips.begin(), static_cast<std::ptrdiff_t>(section)));
    }
}

void moveMarker(animation::GraphMarker& marker, float by) {
    const float length = marker.to ? *marker.to - marker.from : 0.0F;
    marker.from = std::clamp(marker.from + by, 0.0F, 1.0F - length);
    if (marker.to) {
        marker.to = marker.from + length;
    }
}

}  // namespace aylo::editor::anim
