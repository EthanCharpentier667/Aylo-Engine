/*
** EPITECH PROJECT, 2027
** aylo
** File description:
** PartPreview
*/

#include "PartPreview.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <exception>
#include <initializer_list>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "aylo/ecs/component/Components.hpp"
#include "aylo/ecs/entity/Entity.hpp"
#include "aylo/ecs/resource/Resources.hpp"
#include "aylo/ecs/world/World.hpp"
#include "core/asset/AssetId.hpp"
#include "editor/anim/AnimationPreview.hpp"
#include "plugins/animation/AnimGraph.hpp"
#include "plugins/animation/AnimGraphAssets.hpp"
#include "plugins/animation/AnimationAssets.hpp"
#include "plugins/animation/Animator.hpp"
#include "plugins/animation/StateMachine.hpp"
#include "plugins/capsule/format/CapsuleText.hpp"
#include "plugins/transform/Transform.hpp"

namespace aylo::editor::anim {

namespace animation = plugins::animation;

namespace {
/// The name the part played has among the graphs of the game: of no file, as no asset's path starts so.
constexpr std::string_view kPartGraph = "~editor/part.animgraph";
constexpr float kAround = 0.7F;  ///< Seconds of the picture of a transition before its crossfade, and after it.

/// @return The animator of @p preview, to write; null if it is gone.
animation::Animator* animatorOf(ecs::World& world, const PartPreview& preview) {
    if (!world.isAlive(preview.model.animated)) {
        return nullptr;
    }
    auto animator = world.getComponents().getMut<animation::Animator>(preview.model.animated);
    return animator ? &*animator : nullptr;
}

/// @brief Asks for the files the states of @p graph play, which it names by path.
void askForFiles(ecs::World& world, const animation::AnimGraph& graph) {
    auto assets = world.getResources().getMut<animation::AnimationAssets>();
    const auto ask = [&](const std::string& path) {
        if (path.empty() || !assets) {
            return;
        }
        try {
            static_cast<void>(assets->load(path));
        } catch (const std::exception&) {  // two paths of the same id: the animator warns when it plays it
            return;
        }
    };
    for (const animation::GraphState& state : graph.states) {
        ask(state.animationsPath);
        for (const animation::GraphMotion& motion : state.motions) {
            ask(motion.animationsPath);
        }
    }
}

/// @return A graph of the states @p states of @p graph, in the base layer and in place, which passes no transition.
animation::AnimGraph statesAlone(const animation::AnimGraph& graph, std::initializer_list<std::size_t> states) {
    animation::AnimGraph alone;
    alone.path = graph.path;
    alone.parameters = graph.parameters;
    alone.layers.push_back(graph.layers.front());
    alone.layers.front().states.clear();
    for (const std::size_t state : states) {
        alone.layers.front().states.push_back(alone.states.size());
        alone.states.push_back(graph.states.at(state));
        alone.states.back().layer = 0;
        alone.states.back().rootMotion = false;
    }
    return alone;
}

/// @brief How the time of an animator runs in a state.
struct Pace {
    float unit{0.0F};  ///< Its time at the end of the state: the seconds of its clip, 1 for a blend; 0: it plays none.
    float rate{0.0F};  ///< The parts of the state played in a second.
};

/// @return The pace of @p animator in the state @p state of @p graph, its blend as the parameters have it.
Pace paceOf(ecs::World& world, const animation::Animator& animator, const animation::AnimGraph& graph,
            const animation::GraphState& state) {
    float seconds = 0.0F;
    if (state.isBlend()) {
        const std::vector<float> weights = animation::motionWeights(animator, graph, state);
        for (std::size_t motion = 0; motion < weights.size(); ++motion) {
            const animation::GraphMotion& read = state.motions.at(motion);
            seconds += weights.at(motion) * clipLength(world, animator, read.animations, read.clip);
        }
    } else {
        seconds = clipLength(world, animator, state.animations, state.clip);
    }
    if (seconds <= 0.0F) {
        return Pace{};
    }
    return Pace{.unit = state.isBlend() ? 1.0F : seconds, .rate = state.speed / seconds};
}

/// @return The time of an animator @p part into @p state, whose pace is @p pace: around again if it loops.
float timeAt(const animation::GraphState& state, const Pace& pace, float part) {
    return pace.unit * (state.loop ? part - std::floor(part) : std::clamp(part, 0.0F, 1.0F));
}

/// @return The part of the state @p transition leaves, whose pace is @p pace, at which its picture starts, the
/// crossfade
/// @p leaves seconds in.
float startOf(const animation::GraphTransition& transition, const Pace& pace, float leaves) {
    // Never a hair below 0: a state that loops would start at its end.
    return transition.exit ? std::max(0.0F, *transition.exit - (leaves * pace.rate)) : 0.0F;
}

/// @brief Poses the model of @p preview as the transition it plays has it at its time: every value of the animator
/// comes from that time, so it is the same played, or looked for by hand.
void poseTransition(ecs::World& world, const PartPreview& preview) {
    animation::Animator* animator = animatorOf(world, preview);
    if (animator == nullptr || !preview.transition) {
        return;
    }
    const animation::GraphTransition& transition = preview.of->transitions.at(*preview.transition);
    const animation::GraphState& left = preview.of->states.at(preview.state);
    const animation::GraphState& entered = preview.of->states.at(transition.to);
    const TransitionTimes times = timesOf(world, preview);
    const Pace leaving = paceOf(world, *animator, *preview.of, left);
    const float leftAt =
        timeAt(left, leaving, startOf(transition, leaving, times.leaves) + (preview.time * leaving.rate));
    const Pace entering = paceOf(world, *animator, *preview.of, entered);
    const float since = preview.time - times.leaves;
    const bool fades = since >= 0.0F && since < times.fade;
    const animation::GraphState& current = since < 0.0F ? left : entered;
    animator->state = current.id;
    animator->animations = current.animations;
    animator->clip = current.clipId;
    animator->loop = current.loop;
    animator->speed = current.speed;
    animator->time = since < 0.0F ? leftAt : timeAt(entered, entering, since * entering.rate);
    animator->fromState = fades ? left.id : core::asset::AssetId{};
    animator->fromAnimations = fades ? left.animations : core::asset::AssetId{};
    animator->fromClip = fades ? left.clipId : core::asset::AssetId{};
    animator->fromTime = fades ? leftAt : 0.0F;
    animator->fromLoop = left.loop;
    animator->fade = fades ? since : 0.0F;
    animator->fadeDuration = fades ? times.fade : 0.0F;
    animator->playing = false;
    animator->timeScale = 0.0F;  // what moves is the time above
}

/// @brief Makes @p preview run @p part, a graph made for it: from its start (@p restart), its parameters kept if they
/// are those of the same file, or from where it is.
void runPart(ecs::World& world, const PartPreview& preview, animation::AnimGraph part, bool restart, bool sameFile) {
    askForFiles(world, part);
    core::asset::AssetId id;
    {
        auto graphs = world.getResources().getMut<animation::AnimGraphAssets>();
        if (!graphs) {
            return;
        }
        id = graphs->load(kPartGraph);
        static_cast<void>(graphs->replace(id, std::move(part)));
    }
    if (!restart && runsGraph(world, preview.model, id)) {
        return;
    }
    std::vector<core::asset::AssetId> names;
    std::vector<float> values;
    if (const animation::Animator* animator = animatorOf(world, preview); animator != nullptr && sameFile) {
        names = animator->parameterNames;
        values = animator->parameterValues;
    }
    runGraph(world, preview.model, id);
    if (animation::Animator* animator = animatorOf(world, preview)) {
        animator->parameterNames = std::move(names);
        animator->parameterValues = std::move(values);
    }
}
}  // namespace

animation::AnimGraph stateAlone(const animation::AnimGraph& graph, std::size_t state) {
    return statesAlone(graph, {state});
}

std::optional<PartPreview> previewPart(ecs::World& world, std::string_view file, std::string& error) {
    std::optional<AnimationPreview> model = plugins::capsule::format::isCapsuleFile(std::string{file})
                                                ? previewCapsule(world, file, error)
                                                : previewModel(world, file, error);
    if (!model) {
        return std::nullopt;
    }
    if (auto place = world.getComponents().getMut<plugins::transform::Transform3D>(model->anchor)) {
        place->position = kPartOrigin;
    }
    return PartPreview{.model = std::move(*model), .of = nullptr};
}

void playState(ecs::World& world, PartPreview& preview, std::shared_ptr<const animation::AnimGraph> graph,
               std::size_t state) {
    if (preview.of == graph && preview.state == state && !preview.transition) {
        return;
    }
    const bool sameFile = preview.of != nullptr && preview.of->path == graph->path;
    runPart(world, preview, stateAlone(*graph, state), !sameFile || preview.state != state || preview.transition,
            sameFile);
    preview.of = std::move(graph);
    preview.state = state;
    preview.transition.reset();
}

std::size_t leftBy(const animation::AnimGraph& graph, std::size_t transition) {
    const animation::GraphTransition& shown = graph.transitions.at(transition);
    if (shown.from) {
        return *shown.from;
    }
    const std::vector<std::size_t>& states = graph.layers.at(graph.states.at(shown.to).layer).states;
    const auto other = std::ranges::find_if(states, [&](std::size_t state) { return state != shown.to; });
    return other != states.end() ? *other : shown.to;
}

void playTransition(ecs::World& world, PartPreview& preview, std::shared_ptr<const animation::AnimGraph> graph,
                    std::size_t transition) {
    if (preview.of == graph && preview.transition == transition) {
        return;
    }
    const std::size_t left = leftBy(*graph, transition);
    const std::size_t entered = graph->transitions.at(transition).to;
    const bool sameFile = preview.of != nullptr && preview.of->path == graph->path;
    runPart(world, preview, left == entered ? statesAlone(*graph, {left}) : statesAlone(*graph, {left, entered}), false,
            sameFile);
    if (!sameFile || preview.transition != transition) {
        preview.time = 0.0F;
    }
    preview.of = std::move(graph);
    preview.state = left;
    preview.transition = transition;
}

TransitionTimes timesOf(ecs::World& world, const PartPreview& preview) {
    const animation::Animator* animator = animatorOf(world, preview);
    if (animator == nullptr || preview.of == nullptr || !preview.transition) {
        return TransitionTimes{};
    }
    const animation::GraphTransition& transition = preview.of->transitions.at(*preview.transition);
    const Pace pace = paceOf(world, *animator, *preview.of, preview.of->states.at(preview.state));
    float leaves = kAround;
    if (transition.exit && pace.rate > 0.0F) {  // not before the start of the state
        leaves = std::min(leaves, *transition.exit / pace.rate);
    }
    return TransitionTimes{.leaves = leaves, .fade = transition.fade, .length = leaves + transition.fade + kAround};
}

void updatePart(ecs::World& world, PartPreview& preview, float seconds) {
    animation::Animator* animator = animatorOf(world, preview);
    if (animator == nullptr) {
        return;
    }
    if (preview.transition) {
        const float length = timesOf(world, preview).length;
        preview.time = std::clamp(preview.time, 0.0F, length);
        if (preview.playing) {
            preview.time = std::fmod(preview.time + seconds, length);
        }
        poseTransition(world, preview);
        return;
    }
    if (preview.playing && !animator->playing && !animator->loop) {
        animator->time = 0.0F;
    }
    animator->playing = preview.playing;
    animator->timeScale = 1.0F;
}

std::vector<float> weightsOf(const ecs::World& world, const PartPreview& preview) {
    const auto* animator = world.isAlive(preview.model.animated)
                               ? world.getComponents().get<animation::Animator>(preview.model.animated)
                               : nullptr;
    if (animator == nullptr || preview.of == nullptr) {
        return {};
    }
    return animation::motionWeights(*animator, *preview.of, preview.of->states.at(preview.state));
}

AxisRange rangeOf(const animation::GraphState& blend, bool second) noexcept {
    if (blend.motions.empty()) {
        return AxisRange{.min = 0.0F, .max = 1.0F};
    }
    const auto place = second ? &animation::GraphMotion::y : &animation::GraphMotion::x;
    const auto [first, last] = std::ranges::minmax_element(blend.motions, {}, place);
    const AxisRange range{.min = (*first).*place, .max = (*last).*place};
    return range.max - range.min > 1e-3F ? range : AxisRange{.min = range.min, .max = range.min + 1.0F};
}

}  // namespace aylo::editor::anim
