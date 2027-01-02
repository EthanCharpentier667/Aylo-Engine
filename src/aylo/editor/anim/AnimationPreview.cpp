/*
** EPITECH PROJECT, 2026
** aylo
** File description:
** AnimationPreview
*/

#include "AnimationPreview.hpp"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <exception>
#include <filesystem>
#include <format>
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
#include "aylo/model/Skeleton.hpp"
#include "core/asset/AssetId.hpp"
#include "plugins/animation/AnimGraph.hpp"
#include "plugins/animation/AnimGraphAssets.hpp"
#include "plugins/animation/AnimationAssets.hpp"
#include "plugins/animation/Animator.hpp"
#include "plugins/animation/Pose.hpp"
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

/// @return The id of the file @p path; none when it is empty.
core::asset::AssetId fileId(std::string_view path) {
    return path.empty() ? core::asset::AssetId{} : core::asset::AssetId::fromPath(std::filesystem::path{path});
}

/// @return Whether a clip of @p file moves a bone of @p target.
bool movesBones(const model::Animations& file, const model::Skeleton& target) {
    return std::ranges::any_of(file.clips, [&](const model::Clip& clip) {
        return std::ranges::any_of(animation::bindClip(clip, file.skeleton, target).bones,
                                   [](std::int32_t bone) { return bone >= 0; });
    });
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

FileClips clipsOf(ecs::World& world, std::string_view path) {
    auto assets = world.getResources().getMut<animation::AnimationAssets>();
    if (!assets) {
        return FileClips{.names = {}, .error = "The game does not use the aylo.Animation plugin"};
    }
    try {
        const animation::AnimationAssets::Entry* entry = assets->read(assets->load(std::filesystem::path{path}));
        if (entry == nullptr || entry->animations == nullptr) {
            return FileClips{.names = {},
                             .error = entry != nullptr && !entry->error.empty()
                                          ? entry->error
                                          : std::format("'{}' could not be read", path)};
        }
        FileClips clips;
        for (const model::Clip& clip : entry->animations->clips) {
            clips.names.push_back(clip.name);
        }
        return clips;
    } catch (const std::exception& error) {  // two paths of the same id
        return FileClips{.names = {}, .error = error.what()};
    }
}

std::string addClips(ecs::World& world, AnimationPreview& preview, std::string_view path) {
    const animation::Animator* animator = animatorOf(world, preview);
    if (animator == nullptr) {
        return "The preview has no animator";
    }
    if (animator->skeleton == fileId(path) || std::ranges::contains(preview.added, path, &AddedClips::file)) {
        return {};
    }
    FileClips clips = clipsOf(world, path);
    if (!clips.error.empty()) {
        return std::move(clips.error);
    }
    if (clips.names.empty()) {
        return std::format("{} has no animation", path);
    }
    auto assets = world.getResources().getMut<animation::AnimationAssets>();
    const animation::AnimationAssets::Entry* model = assets->read(animator->skeleton);
    const animation::AnimationAssets::Entry* file = assets->read(fileId(path));
    if (model == nullptr || model->animations == nullptr ||
        !movesBones(*file->animations, model->animations->skeleton)) {
        return std::format("The clips of {} move no bone of {}: the bones need the same names", path, preview.source);
    }
    preview.added.push_back(AddedClips{.file = std::string{path}, .names = std::move(clips.names)});
    return {};
}

void addGraphClips(ecs::World& world, AnimationPreview& preview, const animation::AnimGraph& graph) {
    const auto add = [&](const std::string& file) {
        if (!file.empty()) {
            static_cast<void>(addClips(world, preview, file));  // one that does not fit is not this model's
        }
    };
    for (const animation::GraphState& state : graph.states) {
        add(state.animationsPath);
        for (const animation::GraphMotion& motion : state.motions) {
            add(motion.animationsPath);
        }
    }
}

const animation::AnimGraph* graphOf(ecs::World& world, const AnimationPreview& preview) {
    const animation::Animator* animator = animatorOf(world, preview);
    auto graphs = world.getResources().getMut<animation::AnimGraphAssets>();
    if (animator == nullptr || !graphs || animator->graph == core::asset::AssetId{}) {
        return nullptr;
    }
    const animation::AnimGraphAssets::Entry* entry = graphs->read(animator->graph);
    return entry != nullptr ? entry->graph.get() : nullptr;
}

void playClip(ecs::World& world, AnimationPreview& preview, std::string_view name, bool loop, float speed,
              std::string_view file) {
    animation::Animator* animator = animatorOf(world, preview);
    if (animator == nullptr) {
        return;
    }
    preview.clip = std::string{name};
    preview.clipFile = std::string{file};
    animator->animations = fileId(file);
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
    const animation::AnimationAssets::Entry* entry =
        assets->read(preview.clipFile.empty() ? animator->skeleton : fileId(preview.clipFile));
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

float clipLength(ecs::World& world, const animation::Animator& animator, core::asset::AssetId file,
                 std::string_view name) {
    auto assets = world.getResources().getMut<animation::AnimationAssets>();
    if (!assets || name.empty()) {
        return 0.0F;
    }
    // The file that replaces it has the clip or not, as the animator sees it.
    for (const core::asset::AssetId played :
         {animation::playedFile(animator, file), file != core::asset::AssetId{} ? file : animator.skeleton}) {
        const animation::AnimationAssets::Entry* entry = assets->read(played);
        if (entry == nullptr || entry->animations == nullptr) {
            continue;
        }
        const auto clip = std::ranges::find(entry->animations->clips, name, &model::Clip::name);
        if (clip != entry->animations->clips.end()) {
            return clip->duration;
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
    const float length = clipLength(world, animator, state.animations, state.clip);
    if (length > 0.0F) {
        cursor.part = std::clamp(at.time / length, 0.0F, 1.0F);
    }
    return cursor;
}

}  // namespace aylo::editor::anim
