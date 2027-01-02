/*
** EPITECH PROJECT, 2027
** aylo
** File description:
** PartPreview
*/

#include "PartPreview.hpp"

#include <algorithm>
#include <cstddef>
#include <exception>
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
    animation::AnimGraph alone;
    alone.path = graph.path;
    alone.parameters = graph.parameters;
    alone.states.push_back(graph.states.at(state));
    alone.states.front().layer = 0;
    alone.states.front().rootMotion = false;
    alone.layers.push_back(graph.layers.front());
    alone.layers.front().states = {0};
    return alone;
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
    if (preview.of == graph && preview.state == state) {
        return;
    }
    const bool sameFile = preview.of != nullptr && preview.of->path == graph->path;
    runPart(world, preview, stateAlone(*graph, state), !sameFile || preview.state != state, sameFile);
    preview.of = std::move(graph);
    preview.state = state;
}

void updatePart(ecs::World& world, const PartPreview& preview) {
    animation::Animator* animator = animatorOf(world, preview);
    if (animator == nullptr) {
        return;
    }
    if (preview.playing && !animator->playing && !animator->loop) {
        animator->time = 0.0F;
    }
    animator->playing = preview.playing;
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
