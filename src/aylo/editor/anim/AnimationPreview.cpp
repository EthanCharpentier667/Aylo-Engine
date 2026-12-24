/*
** EPITECH PROJECT, 2026
** aylo
** File description:
** AnimationPreview
*/

#include "AnimationPreview.hpp"

#include <algorithm>
#include <cstddef>
#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <utility>

#include "aylo/ecs/command/Commands.hpp"
#include "aylo/ecs/component/ComponentInfo.hpp"
#include "aylo/ecs/component/ComponentTraits.hpp"
#include "aylo/ecs/component/Components.hpp"
#include "aylo/ecs/entity/Entity.hpp"
#include "aylo/ecs/entity/Name.hpp"
#include "aylo/ecs/hierarchy/Parent.hpp"
#include "aylo/ecs/resource/Resources.hpp"
#include "aylo/ecs/type/String.hpp"
#include "aylo/ecs/world/World.hpp"
#include "aylo/model/Clip.hpp"
#include "core/asset/AssetId.hpp"
#include "plugins/animation/AnimGraph.hpp"
#include "plugins/animation/AnimationAssets.hpp"
#include "plugins/animation/Animator.hpp"
#include "plugins/animation/StateMachine.hpp"
#include "plugins/capsule/Capsule.hpp"
#include "plugins/capsule/CapsuleSpawn.hpp"
#include "plugins/capsule/Capsules.hpp"
#include "plugins/capsule/exceptions/CapsuleException.hpp"
#include "plugins/mesh/MeshAssets.hpp"
#include "plugins/mesh/MeshRenderer.hpp"
#include "plugins/transform/Transform.hpp"

namespace aylo::editor::anim {

namespace animation = plugins::animation;

namespace {
/// @return A new anchor at kPreviewOrigin, named so the Hierarchy says what it is.
ecs::Entity spawnAnchor(ecs::Commands& commands) {
    return commands.spawn()
        .add(plugins::transform::Transform3D{.position = kPreviewOrigin})
        .add(ecs::Name{.value = ecs::String{"Animation preview"}})
        .getEntity();
}

/// @return Whether @p entity is @p ancestor or under it.
bool isUnder(const ecs::World& world, ecs::Entity entity, ecs::Entity ancestor) {
    const ecs::Components& components = world.getComponents();
    for (ecs::Entity at = entity; at != ecs::Entity{};) {
        if (at == ancestor) {
            return true;
        }
        const auto* parent = components.get<ecs::Parent>(at);
        at = parent != nullptr ? parent->entity : ecs::Entity{};
    }
    return false;
}

/// @return The first entity under @p anchor with an Animator; null if none.
ecs::Entity animatedUnder(const ecs::World& world, ecs::Entity anchor) {
    const ecs::Components& components = world.getComponents();
    const std::optional<ecs::ComponentId> id = components.find(ecs::ComponentTraits<animation::Animator>::kName);
    const auto* pool = id ? components.findPool(*id) : nullptr;
    if (pool == nullptr) {
        return {};
    }
    for (const ecs::Entity entity : pool->getEntities()) {
        if (isUnder(world, entity, anchor)) {
            return entity;
        }
    }
    return {};
}

/// @return The preview's animator, to write; null if its entity has none any more.
animation::Animator* animatorOf(ecs::World& world, const AnimationPreview& preview) {
    if (preview.animated == ecs::Entity{} || !world.isAlive(preview.animated)) {
        return nullptr;
    }
    auto animator = world.getComponents().getMut<animation::Animator>(preview.animated);
    return animator ? &*animator : nullptr;
}

/// @return The length in seconds of the clip of the graph state @p state, from @p animator's files; 0: not read.
float clipLength(ecs::World& world, const animation::Animator& animator, const animation::GraphState& state) {
    auto assets = world.getResources().getMut<animation::AnimationAssets>();
    if (!assets || state.clip.empty()) {
        return 0.0F;
    }
    const core::asset::AssetId file = state.animations != core::asset::AssetId{} ? state.animations : animator.skeleton;
    const animation::AnimationAssets::Entry* entry = assets->read(file);
    if (entry == nullptr || entry->animations == nullptr) {
        return 0.0F;
    }
    for (const model::Clip& clip : entry->animations->clips) {
        if (clip.name == state.clip) {
            return clip.duration;
        }
    }
    return 0.0F;
}
}  // namespace

std::optional<AnimationPreview> previewModel(ecs::World& world, std::string_view path, std::string& error) {
    auto meshes = world.getResources().getMut<plugins::mesh::MeshAssets>();
    auto animations = world.getResources().getMut<animation::AnimationAssets>();
    if (!animations) {
        error = "The game does not use the aylo.Animation plugin";
        return std::nullopt;
    }
    const std::filesystem::path file{path};
    AnimationPreview preview{.source = std::string{path}};
    ecs::Commands commands{world};
    preview.anchor = spawnAnchor(commands);
    ecs::Commands::EntityCommands model = commands.spawn();
    model.add(plugins::transform::Transform3D{})
        .add(ecs::Parent{.entity = preview.anchor})
        .add(ecs::Name{.value = ecs::String{file.stem().string()}})
        .add(animation::Animator{.skeleton = animations->load(file)});
    if (meshes) {
        model.add(plugins::mesh::MeshRenderer{.mesh = meshes->load(file)});
    }
    preview.animated = model.getEntity();
    commands.flush();
    if (std::string failed = readClips(world, preview); !failed.empty()) {
        endPreview(world, preview);
        error = std::move(failed);
        return std::nullopt;
    }
    return preview;
}

std::optional<AnimationPreview> previewCapsule(ecs::World& world, std::string_view path, std::string& error) {
    const auto* capsules = world.getResources().get<plugins::capsule::Capsules>();
    const plugins::capsule::Capsule* capsule = capsules != nullptr ? capsules->find(path) : nullptr;
    if (capsule == nullptr) {
        error = std::string{"No capsule '"} + std::string{path} + "'";
        return std::nullopt;
    }
    AnimationPreview preview{.source = std::string{path}};
    try {
        ecs::Commands commands{world};
        preview.anchor = spawnAnchor(commands);
        static_cast<void>(plugins::capsule::spawnCapsule(commands, *capsules, capsule->getId())
                              .add(ecs::Parent{.entity = preview.anchor}));
        commands.flush();
    } catch (const plugins::capsule::exceptions::CapsuleException& failure) {
        endPreview(world, preview);
        error = failure.what();
        return std::nullopt;
    }
    preview.animated = animatedUnder(world, preview.anchor);
    if (preview.animated == ecs::Entity{}) {
        endPreview(world, preview);
        error = std::string{"'"} + std::string{path} + "' has no aylo.Animator";
        return std::nullopt;
    }
    if (std::string failed = readClips(world, preview); !failed.empty()) {
        endPreview(world, preview);
        error = std::move(failed);
        return std::nullopt;
    }
    return preview;
}

void endPreview(ecs::World& world, const AnimationPreview& preview) {
    if (preview.anchor != ecs::Entity{} && world.isAlive(preview.anchor)) {
        static_cast<void>(world.despawn(preview.anchor));
    }
}

bool isAlive(const ecs::World& world, const AnimationPreview& preview) {
    return world.isAlive(preview.anchor) && world.isAlive(preview.animated);
}

std::string readClips(ecs::World& world, AnimationPreview& preview) {
    preview.clips.clear();
    auto assets = world.getResources().getMut<animation::AnimationAssets>();
    const animation::Animator* animator = animatorOf(world, preview);
    if (!assets || animator == nullptr) {
        return "The preview has no animator";
    }
    const animation::AnimationAssets::Entry* entry = assets->read(animator->skeleton);
    if (entry == nullptr || entry->animations == nullptr) {
        return entry != nullptr && !entry->error.empty() ? entry->error : "The model has no skeleton to animate";
    }
    for (const model::Clip& clip : entry->animations->clips) {
        preview.clips.push_back(clip.name);
    }
    return {};
}

void playClip(ecs::World& world, AnimationPreview& preview, std::string_view name, bool loop, float speed) {
    animation::Animator* animator = animatorOf(world, preview);
    if (animator == nullptr) {
        return;
    }
    preview.clip = std::string{name};
    animator->animations = core::asset::AssetId{};
    animator->clip = animation::clipId(name);
    animator->time = 0.0F;
    animator->loop = loop;
    animator->speed = speed;
    animator->playing = true;
    animator->fadeDuration = 0.0F;
    animator->fade = 0.0F;
    animator->direct = true;
}

void setPlaying(ecs::World& world, const AnimationPreview& preview, bool playing) {
    if (animation::Animator* animator = animatorOf(world, preview)) {
        animator->playing = playing;
    }
}

void scrub(ecs::World& world, const AnimationPreview& preview, float seconds) {
    if (animation::Animator* animator = animatorOf(world, preview)) {
        animator->time = seconds;
    }
}

void setPace(ecs::World& world, const AnimationPreview& preview, float speed, bool loop) {
    if (animation::Animator* animator = animatorOf(world, preview)) {
        animator->speed = speed;
        animator->loop = loop;
    }
}

float timeOf(const ecs::World& world, const AnimationPreview& preview) {
    const auto* animator =
        world.isAlive(preview.animated) ? world.getComponents().get<animation::Animator>(preview.animated) : nullptr;
    return animator != nullptr ? animator->time : 0.0F;
}

bool isPlaying(const ecs::World& world, const AnimationPreview& preview) {
    const auto* animator =
        world.isAlive(preview.animated) ? world.getComponents().get<animation::Animator>(preview.animated) : nullptr;
    return animator != nullptr && animator->playing;
}

float lengthOf(ecs::World& world, const AnimationPreview& preview) {
    auto assets = world.getResources().getMut<animation::AnimationAssets>();
    const auto* animator =
        world.isAlive(preview.animated) ? world.getComponents().get<animation::Animator>(preview.animated) : nullptr;
    if (!assets || animator == nullptr || preview.clip.empty()) {
        return 0.0F;
    }
    const animation::AnimationAssets::Entry* entry = assets->read(animator->skeleton);
    if (entry == nullptr || entry->animations == nullptr) {
        return 0.0F;
    }
    for (const model::Clip& clip : entry->animations->clips) {
        if (clip.name == preview.clip) {
            return clip.duration;
        }
    }
    return 0.0F;
}

void runGraph(ecs::World& world, const AnimationPreview& preview, core::asset::AssetId graph) {
    animation::Animator* animator = animatorOf(world, preview);
    if (animator == nullptr) {
        return;
    }
    animator->graph = graph;
    animator->state = core::asset::AssetId{};  // enters the first state at the next frame
    animator->direct = false;
    animator->playing = true;
    animator->speed = 1.0F;
    animator->parameterNames.clear();
    animator->parameterValues.clear();
    animator->layerStates.clear();
    animator->layerTimes.clear();
    animator->layerFromStates.clear();
    animator->layerFromTimes.clear();
    animator->layerFades.clear();
    animator->layerFadeDurations.clear();
}

void stopGraph(ecs::World& world, const AnimationPreview& preview) {
    animation::Animator* animator = animatorOf(world, preview);
    if (animator == nullptr) {
        return;
    }
    animator->graph = core::asset::AssetId{};
    animator->state = core::asset::AssetId{};
    animator->animations = core::asset::AssetId{};
    animator->clip = core::asset::AssetId{};
    animator->fadeDuration = 0.0F;
    animator->direct = true;
}

bool runsGraph(const ecs::World& world, const AnimationPreview& preview, core::asset::AssetId graph) {
    const auto* animator =
        world.isAlive(preview.animated) ? world.getComponents().get<animation::Animator>(preview.animated) : nullptr;
    return animator != nullptr && animator->graph == graph && !animator->direct;
}

void setGraphParameter(ecs::World& world, const AnimationPreview& preview, const animation::GraphParameter& parameter,
                       float value) {
    if (animation::Animator* animator = animatorOf(world, preview)) {
        animation::setParameter(*animator, parameter.id, value);
    }
}

float graphParameter(const ecs::World& world, const AnimationPreview& preview,
                     const animation::GraphParameter& parameter) {
    const auto* animator =
        world.isAlive(preview.animated) ? world.getComponents().get<animation::Animator>(preview.animated) : nullptr;
    return animator != nullptr ? animation::parameterValue(*animator, parameter) : parameter.defaultValue;
}

GraphCursor cursorOf(ecs::World& world, const AnimationPreview& preview, const animation::AnimGraph& graph,
                     std::size_t layer) {
    const animation::Animator* animator = animatorOf(world, preview);
    return animator != nullptr ? cursorOf(world, *animator, graph, layer) : GraphCursor{};
}

GraphCursor cursorOf(ecs::World& world, const animation::Animator& animator, const animation::AnimGraph& graph,
                     std::size_t layer) {
    const animation::LayerCursor at = layer == 0 ? animation::LayerCursor{.state = animator.state,
                                                                          .time = animator.time,
                                                                          .fromState = animator.fromState,
                                                                          .fromTime = animator.fromTime,
                                                                          .fade = animator.fade,
                                                                          .fadeDuration = animator.fadeDuration}
                                                 : animation::layerCursor(animator, layer);
    GraphCursor cursor{.state = graph.findState(at.state)};
    if (at.fadeDuration > 0.0F && at.fade < at.fadeDuration) {
        cursor.fromState = graph.findState(at.fromState);
    }
    if (!cursor.state) {
        return cursor;
    }
    const animation::GraphState& state = graph.states.at(*cursor.state);
    if (state.isBlend()) {
        cursor.part = std::clamp(at.time, 0.0F, 1.0F);
        return cursor;
    }
    const float length = clipLength(world, animator, state);
    if (length > 0.0F) {
        cursor.part = std::clamp(at.time / length, 0.0F, 1.0F);
    }
    return cursor;
}

}  // namespace aylo::editor::anim
