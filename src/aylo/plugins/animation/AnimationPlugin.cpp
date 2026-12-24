/*
** EPITECH PROJECT, 2026
** aylo
** File description:
** AnimationPlugin
*/

#include "plugins/animation/AnimationPlugin.hpp"

#include <algorithm>
#include <array>
#include <cstddef>
#include <filesystem>
#include <format>
#include <glm/ext/quaternion_float.hpp>
#include <glm/ext/quaternion_geometric.hpp>
#include <glm/ext/quaternion_trigonometric.hpp>
#include <glm/ext/vector_float3.hpp>
#include <glm/ext/vector_float4.hpp>
#include <iostream>
#include <memory>
#include <span>
#include <string>
#include <string_view>
#include <unordered_map>
#include <utility>
#include <vector>

#include "aylo/core/reload/HotReloader.hpp"
#include "aylo/ecs/app/App.hpp"
#include "aylo/ecs/command/Commands.hpp"
#include "aylo/ecs/entity/Entity.hpp"
#include "aylo/ecs/entity/Name.hpp"
#include "aylo/ecs/hierarchy/Parent.hpp"
#include "aylo/ecs/query/Query.hpp"
#include "aylo/ecs/query/QueryTerms.hpp"
#include "aylo/ecs/resource/Resources.hpp"
#include "aylo/ecs/schedule/Phase.hpp"
#include "aylo/ecs/schedule/RunMode.hpp"
#include "aylo/ecs/schedule/Schedules.hpp"
#include "aylo/ecs/system/EventWriter.hpp"
#include "aylo/ecs/system/ResourceParam.hpp"
#include "aylo/ecs/system/Side.hpp"
#include "aylo/ecs/time/Time.hpp"
#include "aylo/ecs/type/String.hpp"
#include "aylo/ecs/type/TypeInfo.hpp"
#include "core/asset/AssetId.hpp"
#include "plugins/AssetDirectory.hpp"
#include "plugins/AssetLoaders.hpp"
#include "plugins/HotReload.hpp"
#include "plugins/animation/AnimGraph.hpp"
#include "plugins/animation/AnimGraphAssets.hpp"
#include "plugins/animation/AnimGraphReloadable.hpp"
#include "plugins/animation/AnimationAssets.hpp"
#include "plugins/animation/AnimationCalls.hpp"
#include "plugins/animation/AnimationSides.hpp"
#include "plugins/animation/Animator.hpp"
#include "plugins/animation/AnimatorSync.hpp"
#include "plugins/animation/Bone.hpp"
#include "plugins/animation/Markers.hpp"
#include "plugins/transform/Transform.hpp"
#include "plugins/transform/TransformPlugin.hpp"

namespace aylo::plugins::animation {
namespace {
constexpr std::string_view kAssignIdsSystem = "net.assignIds";  ///< The server's, giving NetworkIds.
constexpr std::string_view kSnapshotSystem = "net.snapshot";    ///< The server's, sending the snapshots.

void readAnimations(ecs::ResMut<AnimationAssets> assets) {
    for (const AnimationAssets::Entry* failed : assets->readQueued()) {
        std::cerr << std::format("[Animation] {}\n", failed->error);
    }
}

void readGraphs(ecs::ResMut<AnimGraphAssets> graphs) {
    for (const AnimGraphAssets::Entry* failed : graphs->readQueued()) {
        std::cerr << std::format("[Animation] {}\n", failed->error);
    }
}

/// @return The graph of @p animator, once read; null if it has none, or it is not read yet or failed.
const AnimGraph* graphOf(AnimGraphAssets& graphs, const Animator& animator) {
    if (animator.graph == core::asset::AssetId{}) {
        return nullptr;
    }
    const AnimGraphAssets::Entry* entry = graphs.read(animator.graph);
    return entry != nullptr ? entry->graph.get() : nullptr;
}

/// @return The rotations scripts gave exposed bones, by animated entity.
std::unordered_map<ecs::Entity, std::vector<BoneOverride>> overridesOf(ecs::Query<const Bone>& bones) {
    std::unordered_map<ecs::Entity, std::vector<BoneOverride>> overrides;
    for (auto [entity, bone] : bones) {
        if (bone.weight > 0.0F) {
            const glm::vec4& rotation = bone.rotation;
            overrides[bone.animator].push_back(
                BoneOverride{.name = bone.name,
                             .rotation = glm::quat{rotation.w, rotation.x, rotation.y, rotation.z},
                             .weight = bone.weight});
        }
    }
    return overrides;
}

/// @return Whether a marker of @p side is heard where @p sides run.
bool heard(MarkerSide side, const AnimationSides& sides) {
    switch (side) {
        case MarkerSide::kServer:
            return sides.server;
        case MarkerSide::kClient:
            return sides.client;
        case MarkerSide::kBoth:
            return true;
    }
    return true;
}

/// @return The name scripts read for @p phase.
std::string_view phaseName(MarkerPhase phase) {
    switch (phase) {
        case MarkerPhase::kBegin:
            return "begin";
        case MarkerPhase::kEnd:
            return "end";
        case MarkerPhase::kInstant:
            return "instant";
    }
    return "instant";
}

/// @brief PostUpdate: advances each Animator and computes its pose, added to its entity the first time.
void animateModels(ecs::ResMut<AnimationAssets> assets, ecs::ResMut<AnimGraphAssets> graphs, ecs::Res<ecs::Time> time,
                   ecs::Res<AnimationSides> sides, ecs::Commands& commands,
                   ecs::Query<Animator, ecs::Optional<AnimatorPose>, ecs::Optional<RootMotion>> animators,
                   ecs::Query<const Bone> bones, ecs::EventWriter<AnimatorFinished> finished,
                   ecs::EventWriter<AnimationMarker> markers) {
    const std::unordered_map<ecs::Entity, std::vector<BoneOverride>> overrides = overridesOf(bones);
    for (auto [entity, animator, pose, rootMotion] : animators) {
        AnimatorPose added;
        AnimatorPose& target = pose ? *pose : added;
        const auto turned = overrides.find(entity);
        const std::span<const BoneOverride> turns =
            turned != overrides.end() ? std::span<const BoneOverride>{turned->second} : std::span<const BoneOverride>{};
        const AnimateResult result =
            animate(*animator, target, *assets, time->delta, graphOf(*graphs, *animator), turns);
        for (const std::string& warning : result.warnings) {
            std::cerr << std::format("[Animation] {}\n", warning);
        }
        for (const MarkerHit& hit : result.markers) {
            if (heard(hit.side, *sides)) {
                markers.send(AnimationMarker{
                    .entity = entity, .clip = hit.clip, .name = hit.name, .phase = phaseName(hit.phase)});
            }
        }
        if (rootMotion) {
            *rootMotion = result.rootMotion;
        } else if (result.movesRoot) {
            commands.add(entity, result.rootMotion);
        }
        if (result.finished) {
            finished.send(AnimatorFinished{.entity = entity, .clip = animator.get().clip});
        }
        if (!pose && added.skeleton != nullptr) {
            commands.add(entity, std::move(added));
        }
    }
}

/// @brief PostUpdate: moves the Transform3D of each entity whose animator applies its root motion, in the entity's
/// own axes and scale.
void applyRootMotion(ecs::Query<const Animator, const RootMotion, transform::Transform3D> moved) {
    for (auto [entity, animator, motion, transform] : moved) {
        if (!animator.applyRootMotion || (motion.translation == glm::vec3{0.0F} && motion.yaw == 0.0F)) {
            continue;
        }
        const glm::vec4& rotation = transform->rotation;
        const glm::quat turn{rotation.w, rotation.x, rotation.y, rotation.z};
        transform->position += turn * (motion.translation * transform->scale);
        const glm::quat turned = glm::normalize(turn * glm::angleAxis(motion.yaw, glm::vec3{0.0F, 1.0F, 0.0F}));
        transform->rotation = glm::vec4{turned.x, turned.y, turned.z, turned.w};
    }
}

/// @brief PostUpdate, on a server: writes in each AnimatorSync what its animator plays, when it changed, and its times
/// once in kResyncSeconds; gives one to each animator that is replicated and has none.
void syncAnimators(ecs::Res<ecs::Time> time, ecs::Commands& commands,
                   ecs::Query<const Animator, AnimatorPose, ecs::Optional<AnimatorSync>> animators) {
    for (auto [entity, animator, pose, sync] : animators) {
        if (!animator.replicate) {
            continue;
        }
        AnimatorSync now = syncOf(animator);
        if (!sync) {
            commands.add(entity, std::move(now));
            pose->syncAge = 0.0F;
            continue;
        }
        pose->syncAge += time->delta;
        if (pose->syncAge >= kResyncSeconds || !sameButTimes(*sync, now)) {
            *sync = std::move(now);
            pose->syncAge = 0.0F;
        }
    }
}

/// @brief PostUpdate, on a client: makes each animator follow the AnimatorSync the server wrote.
void followAnimators(ecs::ResMut<AnimGraphAssets> graphs,
                     ecs::Query<Animator, const AnimatorSync, AnimatorPose> animators) {
    for (auto [entity, animator, sync, pose] : animators) {
        const bool fresh = sync.times != pose->followedTimes;
        followSync(*animator, sync, fresh, graphOf(*graphs, *animator), pose->lengths);
        if (fresh) {
            pose->followedTimes = sync.times;
        }
    }
}

/// @brief Spawns the entity of each bone of @p animator's `exposedBones` that has none, child of @p entity and placed
/// on its bone, and despawns those of the bones no longer listed.
void syncExposedBones(ecs::Commands& commands, ecs::Entity entity, const Animator& animator, AnimatorPose& pose,
                      const ecs::Query<const Bone, transform::Transform3D>& bones) {
    std::erase_if(pose.exposed, [&](const ExposedBone& exposed) {
        const bool listed = std::ranges::contains(animator.exposedBones, exposed.name);
        const bool alive = bones.contains(exposed.entity);
        if (!listed && (alive || !exposed.alive)) {
            commands.despawn(exposed.entity);
        }
        // An entity a script despawned is given again below.
        return !listed || (exposed.alive && !alive);
    });
    for (const core::asset::AssetId name : animator.exposedBones) {
        if (std::ranges::contains(pose.exposed, name, &ExposedBone::name) ||
            std::ranges::contains(pose.missing, name)) {
            continue;
        }
        const auto index = std::ranges::find(pose.boneIds, name);
        if (index == pose.boneIds.end()) {
            pose.missing.push_back(name);
            std::cerr << "[Animation] An animator exposes a bone its skeleton does not have\n";
            continue;
        }
        const auto bone = static_cast<std::size_t>(index - pose.boneIds.begin());
        const ecs::Entity child = commands.spawn()
                                      .add(Bone{.animator = entity, .name = name})
                                      .add(transformOf(pose.model.at(bone)))
                                      .add(ecs::Name{.value = ecs::String{pose.skeleton->skeleton.bones.at(bone).name}})
                                      .add(ecs::Parent{.entity = entity})
                                      .getEntity();
        pose.exposed.push_back(ExposedBone{.name = name, .entity = child, .alive = false});
    }
}

/// @brief PostUpdate, after the poses: keeps the exposed bones' entities in step with `exposedBones`, and puts each on
/// its bone, before the transforms are propagated.
void exposeBones(ecs::Commands& commands, ecs::Query<const Animator, AnimatorPose> animators,
                 ecs::Query<const Bone, transform::Transform3D> bones) {
    for (auto [entity, animator, pose] : animators) {
        if (pose->skeleton == nullptr || (animator.exposedBones.empty() && pose->exposed.empty())) {
            continue;
        }
        syncExposedBones(commands, entity, animator, *pose, bones);
        for (ExposedBone& exposed : pose->exposed) {
            auto found = bones.get(exposed.entity);
            if (!found) {
                continue;  // spawned by this system: alive after it
            }
            exposed.alive = true;
            auto& [boneEntity, bone, transform] = *found;
            const auto index = std::ranges::find(pose->boneIds, exposed.name);
            if (index != pose->boneIds.end()) {
                *transform = transformOf(pose->model.at(static_cast<std::size_t>(index - pose->boneIds.begin())));
            }
        }
    }
}
}  // namespace

std::string_view AnimationPlugin::getName() const noexcept { return kName; }

std::span<const std::string_view> AnimationPlugin::getDependencies() const noexcept {
    static constexpr std::array<std::string_view, 1> kDependencies{transform::TransformPlugin::kName};
    return kDependencies;
}

void AnimationPlugin::build(ecs::App& app) {
    ecs::Resources& resources = app.getWorld().getResources();
    resources.insertIfAbsent<AnimationAssets>();
    resources.getMut<AnimationAssets>()->setSource(assetSourceOf(resources));
    resources.insertIfAbsent<AnimGraphAssets>();
    resources.getMut<AnimGraphAssets>()->setSource(assetSourceOf(resources));
    // A model a capsule names (an Animator's skeleton) is asked for as engine.assets.animations would
    // (AssetLoaders.hpp).
    addAssetLoader(resources, {".gltf", ".glb", ".fbx"}, [&resources](const std::filesystem::path& path) {
        static_cast<void>(resources.requireMut<AnimationAssets>()->load(path));
    });
    addAssetLoader(resources, {kAnimGraphExtension}, [&resources](const std::filesystem::path& path) {
        static_cast<void>(resources.requireMut<AnimGraphAssets>()->load(path));
    });
    static_cast<void>(app.getWorld().getComponents().registerType<Animator>());
    static_cast<void>(app.getWorld().getComponents().registerType<AnimatorPose>());
    static_cast<void>(app.getWorld().getComponents().registerType<Bone>());
    static_cast<void>(app.getWorld().getComponents().registerType<RootMotion>());
    static_cast<void>(app.getWorld().getComponents().registerType<AnimatorSync>(
        {.presence = ecs::Presence::kBoth, .replication = ecs::ReplicationMode::kEveryChange}));
    static_cast<void>(app.getWorld().getEvents().registerType<AnimatorFinished>());
    static_cast<void>(app.getWorld().getEvents().registerType<AnimationMarker>());
    const ecs::RunMode mode = app.getSchedules().getRunMode();
    resources.insert(AnimationSides{.server = ecs::runsIn(ecs::Side::kServer, mode),
                                    .client = ecs::runsIn(ecs::Side::kClient, mode)});
    addAnimationCalls(app);
    app.addSystem(ecs::Phase::kPreUpdate, std::string{kReadSystem}, &readAnimations);
    app.addSystem(ecs::Phase::kPreUpdate, std::string{kReadGraphsSystem}, &readGraphs);
    app.addSystem(ecs::Phase::kPostUpdate, std::string{kAnimateSystem}, &animateModels)
        .before(std::string{transform::TransformPlugin::kPropagateSystem})
        .setSide(ecs::Side::kBoth);
    // Before the bones are placed and the transforms propagated, after they are recorded and blended, as the bones.
    app.addSystem(ecs::Phase::kPostUpdate, std::string{kApplyRootMotionSystem}, &applyRootMotion)
        .after(std::string{kAnimateSystem})
        .after(std::string{transform::TransformPlugin::kInsertSystem})
        .after(std::string{transform::TransformPlugin::kInterpolateSystem})
        .before(std::string{kExposeBonesSystem})
        .before(std::string{transform::TransformPlugin::kPropagateSystem})
        .setSide(ecs::Side::kBoth);
    // A bone's entity has no TransformInterpolation: it is placed after the transforms are recorded and blended.
    app.addSystem(ecs::Phase::kPostUpdate, std::string{kExposeBonesSystem}, &exposeBones)
        .after(std::string{kAnimateSystem})
        .after(std::string{transform::TransformPlugin::kInsertSystem})
        .after(std::string{transform::TransformPlugin::kInterpolateSystem})
        .before(std::string{transform::TransformPlugin::kPropagateSystem})
        .setSide(ecs::Side::kBoth);
    // The pose keeps when the sync was written: after the bones, which write the pose too.
    // Before the server gives the entity its NetworkId and sends the snapshot, both of which read the sync. Named, not
    // included: a plugin never depends on the replication module. Declared as groups, so an App without the server's
    // systems (a client, a test) orders against nothing instead of failing on an unknown name.
    app.getSchedules().declareGroup(std::string{kAssignIdsSystem});
    app.getSchedules().declareGroup(std::string{kSnapshotSystem});
    app.addSystem(ecs::Phase::kPostUpdate, std::string{kSyncSystem}, &syncAnimators)
        .after(std::string{kExposeBonesSystem})
        .before(std::string{kAssignIdsSystem})
        .before(std::string{kSnapshotSystem})
        .setSide(ecs::Side::kServer);
    app.addSystem(ecs::Phase::kPostUpdate, std::string{kFollowSystem}, &followAnimators)
        .before(std::string{kAnimateSystem})
        .setSide(ecs::Side::kClient);
    // Only files on disk are followed: a pack has none to watch.
    const std::filesystem::path directory = assetDirectoryOf(resources);
    core::reload::HotReloader* reloader = hotReloaderOf(resources);
    if (reloader != nullptr && !directory.empty()) {
        // The reloader's paths are relative to the game; the assets' directory is a folder of it.
        const std::filesystem::path assets = directory.lexically_relative(reloader->root());
        if (!assets.empty() && *assets.begin() != "..") {
            reloader->add(std::make_unique<AnimGraphReloadable>(&*resources.getMut<AnimGraphAssets>(), assets));
        }
    }
}

}  // namespace aylo::plugins::animation
