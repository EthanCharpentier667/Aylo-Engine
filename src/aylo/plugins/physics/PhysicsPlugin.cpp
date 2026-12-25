/*
** EPITECH PROJECT, 2026
** aylo
** File description:
** PhysicsPlugin
*/

#include "plugins/physics/PhysicsPlugin.hpp"

#include <algorithm>
#include <array>
#include <cstdint>
#include <filesystem>
#include <format>
#include <glm/ext/vector_float2.hpp>
#include <iostream>
#include <iterator>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

#include "aylo/ecs/app/App.hpp"
#include "aylo/ecs/change/Mut.hpp"
#include "aylo/ecs/command/Commands.hpp"
#include "aylo/ecs/entity/Entity.hpp"
#include "aylo/ecs/event/Events.hpp"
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
#include "plugins/AssetDirectory.hpp"
#include "plugins/AssetLoaders.hpp"
#include "plugins/physics/Collider.hpp"
#include "plugins/physics/Collider3D.hpp"
#include "plugins/physics/ColliderAssets.hpp"
#include "plugins/physics/ColliderPart.hpp"
#include "plugins/physics/CollisionEvents.hpp"
#include "plugins/physics/ComponentOptions.hpp"
#include "plugins/physics/Joint.hpp"
#include "plugins/physics/Joint3D.hpp"
#include "plugins/physics/PhysicsCalls.hpp"
#include "plugins/physics/PhysicsHandle.hpp"
#include "plugins/physics/PhysicsSettings.hpp"
#include "plugins/physics/PhysicsWorld.hpp"
#include "plugins/physics/RigidBody.hpp"
#include "plugins/physics/Velocity.hpp"
#include "plugins/physics/Velocity3D.hpp"
#include "plugins/physics/detail/ChildColliders.hpp"
#include "plugins/physics/exceptions/PhysicsExceptions.hpp"
#include "plugins/transform/Transform.hpp"
#include "plugins/transform/TransformMath.hpp"
#include "plugins/transform/TransformPlugin.hpp"
#include "plugins/transform/WorldPoses.hpp"

namespace aylo::plugins::physics {
namespace {
/// @brief Entities that get a 2D body: a Collider and a Transform2D, maybe a RigidBody, and no Collider3D (which wins).
/// A switched-off entity (ecs::Disabled) is not visited, so the body pass destroys its body until it is enabled again.
template <typename... Filters>
using Bodies = ecs::Query<const Collider, ecs::Optional<const RigidBody>, const transform::Transform2D,
                          ecs::Optional<const ecs::Parent>, ecs::Without<Collider3D>, ecs::Enabled, Filters...>;

/// @brief Entities that get a 3D body: a Collider3D and a Transform3D, maybe a RigidBody, and not switched off.
template <typename... Filters>
using Bodies3D = ecs::Query<const Collider3D, ecs::Optional<const RigidBody>, const transform::Transform3D,
                            ecs::Enabled, Filters...>;

/// @brief The 3D bodies whose RigidBody changed.
using ChangedBodies3D =
    ecs::Query<const Collider3D, const RigidBody, const transform::Transform3D, ecs::Changed<RigidBody>, ecs::Enabled>;

/// @brief Everything that can be an ancestor of a body.
using Placed = ecs::Query<const transform::Transform2D, ecs::Optional<const ecs::Parent>>;

/// @brief The bodies that have a parent.
using ChildBodies = ecs::Query<const ecs::Parent, ecs::With<Collider>>;

/// @return Where the entities are in the world, to compute the pose of bodies with a parent. Empty when there is none:
/// a game without a hierarchy of bodies pays for nothing.
transform::WorldPoses collectPoses(Placed& placed, ChildBodies& children) {
    transform::WorldPoses poses;
    if (children.begin() == std::default_sentinel) {
        return poses;
    }
    for (auto [entity, local, parent] : placed) {
        poses.add(entity, local, parent);
    }
    return poses;
}

/// @return Where a body goes: its Transform2D, or for a child the pose its parents give it. Only the position and the
/// rotation are meaningful: bodies have no scale.
transform::Transform2D poseOf(const transform::WorldPoses& poses, ecs::Entity entity,
                              const transform::Transform2D& local, const ecs::Parent* parent) {
    if (parent == nullptr) {
        return local;
    }
    const transform::GlobalTransform2D pose = poses.of(entity);
    return transform::Transform2D{.position = pose.position, .rotation = pose.rotation, .scale = pose.scale};
}

/// @brief Creates an entity's 3D body. A mesh or a height field that cannot be one (a missing or unreadable file, a
/// dynamic body) is reported once and leaves the entity without a body, until its components or its asset allow one.
void createBody3D(PhysicsWorld& world, ColliderAssets& assets, ecs::Commands& commands, ecs::Entity entity,
                  const Collider3D& collider, const RigidBody* body, const transform::Transform3D& transform,
                  std::span<ColliderPart3D> parts) {
    const auto needsAsset = [](const Collider3D& shape) {
        return shape.shape == Shape3DType::kMesh || shape.shape == Shape3DType::kHeightfield;
    };
    if (!needsAsset(collider) && std::ranges::none_of(parts, needsAsset, &ColliderPart3D::collider)) {
        commands.entity(entity).add(world.createBody3D(entity, collider, body, transform, nullptr, parts));
        return;
    }
    for (ColliderPart3D& part : parts) {
        part.geometry = needsAsset(part.collider) ? assets.read(part.collider.asset) : nullptr;
    }
    try {
        commands.entity(entity).add(
            world.createBody3D(entity, collider, body, transform, assets.read(collider.asset), parts));
    } catch (const exceptions::PhysicsException& error) {
        if (world.refuseBody3D(entity, error.what())) {
            std::cerr << std::format("[Physics] Entity {} has no body: {}\n", entity.getIndex(), error.what());
        }
    }
}

/// @brief Creates the 3D bodies, as syncBodies() does the 2D ones: a 3D body is placed by its own Transform3D, whatever
/// its parent, but a child's collider is part of its parent's body as in 2D.
void syncBodies3D(PhysicsWorld& world, ColliderAssets& assets, ecs::Commands& commands,
                  detail::ChildColliders<detail::Spatial>& children, Bodies3D<ecs::Changed<Collider3D>>& colliders,
                  ChangedBodies3D& bodies, Bodies3D<>& all) {
    for (auto [entity, collider, body, transform] : colliders) {
        if (!children.isPart(entity)) {
            createBody3D(world, assets, commands, entity, collider, body, transform, children.partsOf(entity));
        }
    }
    for (auto [entity, collider, body, transform] : bodies) {
        createBody3D(world, assets, commands, entity, collider, &body, transform, children.partsOf(entity));
    }
    for (auto [entity, collider, body, transform] : all) {
        if (!children.isPart(entity) &&
            (!world.syncParts3D(entity, children.partsOf(entity)) || !world.touchBody3D(entity, body != nullptr))) {
            createBody3D(world, assets, commands, entity, collider, body, transform, children.partsOf(entity));
        }
    }
}

/// @brief FixedUpdate, before the step: keeps one body per entity with a Collider and a Transform2D.
/// @details Rebuilds the bodies whose Collider or RigidBody changed (creating the new ones), creates the missing ones
/// and those whose RigidBody appeared or went, then destroys the bodies of entities that were despawned or lost their
/// Collider or Transform2D. A child without a RigidBody has no body: its collider is part of the body above it
/// (detail::ChildColliders), rebuilt when the child changes and updated in place when it moves. Their PhysicsHandle
/// follows, through the commands applied at the end of the phase.
void syncBodies(
    ecs::ResMut<PhysicsWorld> world, ecs::ResMut<ColliderAssets> assets, ecs::Commands& commands,
    Bodies<ecs::Changed<Collider>> colliders,
    ecs::Query<const Collider, const RigidBody, const transform::Transform2D, ecs::Optional<const ecs::Parent>,
               ecs::Without<Collider3D>, ecs::Changed<RigidBody>, ecs::Enabled>
        bodies,
    Bodies<> all, ecs::Query<const PhysicsHandle> handles, Placed placed, ChildBodies children,
    Bodies3D<ecs::Changed<Collider3D>> colliders3D, ChangedBodies3D bodies3D, Bodies3D<> all3D,
    detail::Flat::Children childColliders, detail::ChildColliders<detail::Flat>::Links links,
    detail::Spatial::Children childColliders3D, detail::ChildColliders<detail::Spatial>::Links links3D) {
    const transform::WorldPoses poses = collectPoses(placed, children);
    detail::ChildColliders<detail::Flat> parts{childColliders, links};
    detail::ChildColliders<detail::Spatial> parts3D{childColliders3D, links3D};
    world->beginBodyPass();
    for (auto [entity, collider, body, transform, parent] : colliders) {
        if (!parts.isPart(entity)) {
            commands.entity(entity).add(world->createBody(
                entity, collider, body, poseOf(poses, entity, transform, parent), parts.partsOf(entity)));
        }
    }
    for (auto [entity, collider, body, transform, parent] : bodies) {
        commands.entity(entity).add(world->createBody(entity, collider, &body, poseOf(poses, entity, transform, parent),
                                                      parts.partsOf(entity)));
    }
    for (auto [entity, collider, body, transform, parent] : all) {
        if (!parts.isPart(entity) &&
            (!world->syncParts(entity, parts.partsOf(entity)) || !world->touchBody(entity, body != nullptr))) {
            commands.entity(entity).add(world->createBody(
                entity, collider, body, poseOf(poses, entity, transform, parent), parts.partsOf(entity)));
        }
    }
    syncBodies3D(*world, *assets, commands, parts3D, colliders3D, bodies3D, all3D);
    static_cast<void>(world->endBodyPass());
    for (auto [entity, handle] : handles) {
        if (!world->findBody(entity)) {
            commands.entity(entity).remove<PhysicsHandle>();
        }
    }
}

/// @brief The 3D bodies an entity drives: its Transform3D, its RigidBody and Velocity3D if any.
using Driven3D = ecs::Query<const transform::Transform3D, ecs::Optional<const RigidBody>,
                            ecs::Optional<const Velocity3D>, ecs::With<Collider3D>>;

/// @brief Drives the 3D bodies from their Transform3D and Velocity3D, as syncToPhysics() does the 2D ones.
void syncToPhysics3D(PhysicsWorld& world, float deltaSeconds, Driven3D& bodies) {
    for (auto [entity, transform, body, velocity] : bodies) {
        const bool outOfSync = world.isOutOfSync3D(entity, transform);
        if (body != nullptr && body->type == BodyType::kKinematic && (velocity == nullptr || outOfSync)) {
            world.moveKinematic3D(entity, transform, deltaSeconds);
            continue;
        }
        if (outOfSync) {
            world.teleport3D(entity, transform);
        }
        if (velocity != nullptr && world.isVelocityOutOfSync3D(entity, *velocity)) {
            world.setVelocity3D(entity, *velocity);
        }
    }
}

/// @brief FixedUpdate, after the body sync and before the step: gameplay's Transforms and Velocities drive the bodies.
/// @details Kinematic bodies without a Velocity move to their Transform2D every tick (and stop when it stops); those
/// with one move to their Transform2D on the ticks gameplay moved it, and at their Velocity otherwise. Other bodies
/// only follow a Transform2D that gameplay moved, as a teleport (respawn, moved wall): one the physics wrote itself is
/// not a move. Likewise, a Velocity is only given to the body when gameplay changed it.
void syncToPhysics(ecs::ResMut<PhysicsWorld> world, ecs::Res<ecs::Time> time,
                   ecs::Query<const transform::Transform2D, ecs::Optional<const RigidBody>,
                              ecs::Optional<const Velocity>, ecs::Optional<const ecs::Parent>, ecs::With<Collider>>
                       bodies,
                   Placed placed, ChildBodies children, Driven3D bodies3D) {
    syncToPhysics3D(*world, time->fixedDelta, bodies3D);
    const transform::WorldPoses poses = collectPoses(placed, children);
    for (auto [entity, transform, body, velocity, parent] : bodies) {
        const transform::Transform2D pose = poseOf(poses, entity, transform, parent);
        const bool dynamicChild = parent != nullptr && body != nullptr && body->type == BodyType::kDynamic;
        const bool outOfSync =
            dynamicChild ? world->isLocalOutOfSync(entity, transform) : world->isOutOfSync(entity, pose);
        if (body != nullptr && body->type == BodyType::kKinematic && (velocity == nullptr || outOfSync)) {
            world->moveKinematic(entity, pose, time->fixedDelta);
            continue;
        }
        if (outOfSync) {
            world->teleport(entity, pose);
        }
        if (velocity != nullptr && world->isVelocityOutOfSync(entity, *velocity)) {
            world->setVelocity(entity, *velocity);
        }
    }
}

/// @brief FixedUpdate, after the body sync, in client mode in place of syncToPhysics(): puts the bodies at their
/// Transform2D, which replication (or gameplay) wrote.
/// @details Clients never step, so their bodies only serve scene queries (predicted movement, lasers) and the debug
/// view: each one follows its Transform2D as a teleport, kinematic or not, and no Velocity is read.
void followTransforms(
    ecs::ResMut<PhysicsWorld> world,
    ecs::Query<const transform::Transform2D, ecs::Optional<const ecs::Parent>, ecs::With<Collider>> bodies,
    Placed placed, ChildBodies children, ecs::Query<const transform::Transform3D, ecs::With<Collider3D>> bodies3D) {
    for (auto [entity, transform] : bodies3D) {
        if (world->isOutOfSync3D(entity, transform)) {
            world->teleport3D(entity, transform);
        }
    }
    const transform::WorldPoses poses = collectPoses(placed, children);
    for (auto [entity, transform, parent] : bodies) {
        const transform::Transform2D pose = poseOf(poses, entity, transform, parent);
        if (world->isOutOfSync(entity, pose)) {
            world->teleport(entity, pose);
        }
    }
    world->releaseBroadPhase();
}

/// @brief FixedUpdate, after the step: the dynamic bodies write the velocity the step changed to their Velocity.
void syncVelocitiesFromPhysics(PhysicsWorld& world, ecs::Query<Velocity, ecs::With<Collider>>& velocities) {
    const std::vector<PhysicsWorld::BodyVelocity> changed = world.collectChangedVelocities();
    if (changed.empty()) {
        return;
    }
    std::unordered_map<std::uint64_t, const Velocity*> byEntity;
    byEntity.reserve(changed.size());
    for (const PhysicsWorld::BodyVelocity& body : changed) {
        byEntity.emplace(body.entity.getBits(), &body.velocity);
    }
    for (auto [entity, velocity] : velocities) {
        const auto found = byEntity.find(entity.getBits());
        if (found != byEntity.end()) {
            *velocity = *found->second;
        }
    }
}

/// @brief The 3D bodies the step moved write their pose to their Transform3D, and the dynamic ones their velocity to
/// their Velocity3D.
void syncFromPhysics3D(PhysicsWorld& world, ecs::Query<transform::Transform3D, ecs::With<Collider3D>>& transforms,
                       ecs::Query<Velocity3D, ecs::With<Collider3D>>& velocities) {
    const std::vector<PhysicsWorld::BodyVelocity3D> changed = world.collectChangedVelocities3D();
    if (!changed.empty()) {
        std::unordered_map<std::uint64_t, const Velocity3D*> byEntity;
        for (const PhysicsWorld::BodyVelocity3D& body : changed) {
            byEntity.emplace(body.entity.getBits(), &body.velocity);
        }
        for (auto [entity, velocity] : velocities) {
            if (const auto found = byEntity.find(entity.getBits()); found != byEntity.end()) {
                *velocity = *found->second;
            }
        }
    }
    const std::vector<PhysicsWorld::BodyPose3D> moved = world.collectMovedBodies3D();
    if (moved.empty()) {
        return;
    }
    std::unordered_map<std::uint64_t, const PhysicsWorld::BodyPose3D*> poses;
    for (const PhysicsWorld::BodyPose3D& pose : moved) {
        poses.emplace(pose.entity.getBits(), &pose);
    }
    for (auto [entity, transform] : transforms) {
        if (const auto found = poses.find(entity.getBits()); found != poses.end()) {
            transform->position = found->second->position;
            transform->rotation = found->second->rotation;
        }
    }
}

/// @brief A body with a parent whose Transform2D must be written back, once its parents' are.
struct ChildWrite {
    ecs::Entity entity;                      ///< The entity.
    ecs::Mut<transform::Transform2D> local;  ///< Its Transform2D, relative to its parent.
    ecs::Entity parent;                      ///< Its parent.
    glm::vec2 position;                      ///< Where its body is in the world.
    float rotation;                          ///< How its body is turned in the world.
};

/// @brief Writes the Transforms of `children`, parents first: each is the body's pose seen from its parent, so a
/// dynamic child stays in place when its parent moves. Records them, so the next tick does not take them for gameplay.
void writeChildren(PhysicsWorld& world, const transform::WorldPoses& poses, std::vector<ChildWrite>& children) {
    std::ranges::sort(children, {}, [&poses](const ChildWrite& child) { return poses.depthOf(child.entity); });
    for (ChildWrite& child : children) {
        const transform::GlobalTransform2D parent = poses.of(child.parent);
        const transform::Transform2D relative = transform::toLocal(
            parent, transform::GlobalTransform2D{.position = child.position, .rotation = child.rotation});
        const transform::Transform2D& current = child.local.get();
        if (current.position != relative.position || current.rotation != relative.rotation) {
            child.local->position = relative.position;
            child.local->rotation = relative.rotation;
        }
        world.rememberLocal(child.entity, child.local.get());
        const transform::GlobalTransform2D global = transform::combine(parent, child.local.get());
        world.rememberPose(child.entity,
                           transform::Transform2D{.position = global.position, .rotation = global.rotation});
    }
}

/// @brief FixedUpdate, after the step: the bodies the step moved write their pose to their Transform2D, and the dynamic
/// ones their velocity to their Velocity.
/// @details Only the moved bodies are written, so the Transforms of sleeping bodies are not marked as changed. Joins on
/// Collider rather than PhysicsHandle: a body created this tick gets its handle only when the phase ends, and its pose
/// must still be written, or the next tick would take the stale Transform2D for a teleport by gameplay. Dynamic
/// children are written every tick, moved or not: their parent may have moved under them.
void syncFromPhysics(ecs::ResMut<PhysicsWorld> world,
                     ecs::Query<transform::Transform2D, ecs::Optional<const ecs::Parent>,
                                ecs::Optional<const RigidBody>, ecs::With<Collider>>
                         transforms,
                     ecs::Query<Velocity, ecs::With<Collider>> velocities, Placed placed, ChildBodies children,
                     ecs::Query<transform::Transform3D, ecs::With<Collider3D>> transforms3D,
                     ecs::Query<Velocity3D, ecs::With<Collider3D>> velocities3D) {
    syncFromPhysics3D(*world, transforms3D, velocities3D);
    syncVelocitiesFromPhysics(*world, velocities);
    const std::vector<PhysicsWorld::BodyPose> moved = world->collectMovedBodies();
    const transform::WorldPoses ancestors = collectPoses(placed, children);
    if (moved.empty() && children.begin() == std::default_sentinel) {
        return;
    }
    std::unordered_map<std::uint64_t, const PhysicsWorld::BodyPose*> poses;
    poses.reserve(moved.size());
    for (const PhysicsWorld::BodyPose& pose : moved) {
        poses.emplace(pose.entity.getBits(), &pose);
    }
    std::vector<ChildWrite> writes;
    for (auto [entity, transform, parent, body] : transforms) {
        const auto found = poses.find(entity.getBits());
        if (parent != nullptr) {
            const bool dynamic = body != nullptr && body->type == BodyType::kDynamic;
            std::optional<PhysicsWorld::BodyPose> pose;
            if (dynamic) {
                pose = world->getBodyPose(entity);
            } else if (found != poses.end()) {
                pose = *found->second;
            }
            if (pose) {
                writes.push_back(ChildWrite{.entity = entity,
                                            .local = transform,
                                            .parent = parent->entity,
                                            .position = pose->position,
                                            .rotation = pose->rotation});
            }
        } else if (found != poses.end()) {
            transform->position = found->second->position;
            transform->rotation = found->second->rotation;
        }
    }
    writeChildren(*world, ancestors, writes);
}

/// @brief FixedUpdate, after the write-back: sends the contacts the step reported as ECS events.
void sendContactEvents(ecs::ResMut<PhysicsWorld> world, ecs::EventWriter<CollisionStarted> started,
                       ecs::EventWriter<CollisionEnded> ended, ecs::EventWriter<TriggerEntered> entered,
                       ecs::EventWriter<TriggerExited> exited) {
    for (const PhysicsWorld::Contact& contact : world->takeContacts()) {
        switch (contact.kind) {
            case PhysicsWorld::Contact::Kind::kCollisionStarted:
                started.send(CollisionStarted{.first = contact.first,
                                              .second = contact.second,
                                              .point = contact.point,
                                              .normal = contact.normal,
                                              .point3D = contact.point3D,
                                              .normal3D = contact.normal3D,
                                              .firstBody = contact.firstBody,
                                              .secondBody = contact.secondBody});
                break;
            case PhysicsWorld::Contact::Kind::kCollisionEnded:
                ended.send(CollisionEnded{.first = contact.first,
                                          .second = contact.second,
                                          .firstBody = contact.firstBody,
                                          .secondBody = contact.secondBody});
                break;
            case PhysicsWorld::Contact::Kind::kTriggerEntered:
                entered.send(TriggerEntered{.trigger = contact.first,
                                            .other = contact.second,
                                            .triggerBody = contact.firstBody,
                                            .otherBody = contact.secondBody});
                break;
            case PhysicsWorld::Contact::Kind::kTriggerExited:
                exited.send(TriggerExited{.trigger = contact.first,
                                          .other = contact.second,
                                          .triggerBody = contact.firstBody,
                                          .otherBody = contact.secondBody});
                break;
        }
    }
}

/// @brief FixedUpdate, once the bodies are placed and before the step: keeps one joint per entity with a Joint and a
/// 2D body, or a Joint3D and a 3D one.
/// @details A joint whose other entity was despawned loses its component: the reference is cleared, and would name the
/// world.
void syncJoints(ecs::ResMut<PhysicsWorld> world, ecs::Commands& commands,
                ecs::Query<const Joint, ecs::With<Collider>, ecs::Without<Collider3D>> joints,
                ecs::Query<const Joint3D, ecs::With<Collider3D>> joints3D) {
    world->beginJointPass();
    for (auto [entity, joint] : joints) {
        if (!world->setJoint(entity, joint)) {
            commands.entity(entity).remove<Joint>();
        }
    }
    for (auto [entity, joint] : joints3D) {
        if (!world->setJoint3D(entity, joint)) {
            commands.entity(entity).remove<Joint3D>();
        }
    }
    world->endJointPass();
}

/// @brief FixedUpdate: steps the world by one fixed tick.
void step(ecs::ResMut<PhysicsWorld> world, ecs::Res<ecs::Time> time) { world->step(time->fixedDelta); }
}  // namespace

PhysicsPlugin::PhysicsPlugin(PhysicsSettings settings) : _settings{settings} {}

PhysicsPlugin::PhysicsPlugin() : PhysicsPlugin{PhysicsSettings{}} {}

std::string_view PhysicsPlugin::getName() const noexcept { return kName; }

std::span<const std::string_view> PhysicsPlugin::getDependencies() const noexcept {
    static constexpr std::array<std::string_view, 1> kDependencies{transform::TransformPlugin::kName};
    return kDependencies;
}

void PhysicsPlugin::build(ecs::App& app) {
    static_cast<void>(app.getWorld().getComponents().registerType<RigidBody>(kRigidBodyOptions));
    static_cast<void>(app.getWorld().getComponents().registerType<Collider>(kColliderOptions));
    static_cast<void>(app.getWorld().getComponents().registerType<Velocity>());
    static_cast<void>(app.getWorld().getComponents().registerType<Collider3D>(kColliderOptions));
    static_cast<void>(app.getWorld().getComponents().registerType<Velocity3D>());
    static_cast<void>(app.getWorld().getComponents().registerType<Joint>());
    static_cast<void>(app.getWorld().getComponents().registerType<Joint3D>());
    static_cast<void>(app.getWorld().getComponents().registerType<PhysicsHandle>());
    ecs::Events& events = app.getWorld().getEvents();
    static_cast<void>(events.registerType<CollisionStarted>());
    static_cast<void>(events.registerType<CollisionEnded>());
    static_cast<void>(events.registerType<TriggerEntered>());
    static_cast<void>(events.registerType<TriggerExited>());
    app.insertResource(PhysicsWorld{_settings});
    ecs::Resources& resources = app.getWorld().getResources();
    resources.insertIfAbsent<ColliderAssets>();
    resources.getMut<ColliderAssets>()->setSource(assetSourceOf(resources));
    // A model or an image a capsule names (a Collider3D's asset) is asked for as engine.assets.collider would
    // (AssetLoaders.hpp): it is only read once a body needs it.
    addAssetLoader(resources, {".gltf", ".glb", ".fbx", ".obj", ".png", ".jpg", ".jpeg", ".bmp", ".tga"},
                   [&resources](const std::filesystem::path& path) {
                       static_cast<void>(resources.requireMut<ColliderAssets>()->load(path));
                   });
    app.addSystem(ecs::Phase::kFixedUpdate, std::string{kSyncBodiesSystem}, &syncBodies).setSide(ecs::Side::kBoth);
    // why the same name on a client?
    // Because systems ordered against it keep their place in every mode: a system of its own would be unordered
    // against them, and the schedule refuses that even in the modes where one of the two never runs.
    if (app.getSchedules().getRunMode() == ecs::RunMode::kClient) {
        app.addSystem(ecs::Phase::kFixedUpdate, std::string{kSyncToPhysicsSystem}, &followTransforms)
            .after(std::string{kSyncBodiesSystem})
            .setSide(ecs::Side::kClient);
    } else {
        app.addSystem(ecs::Phase::kFixedUpdate, std::string{kSyncToPhysicsSystem}, &syncToPhysics)
            .after(std::string{kSyncBodiesSystem});
    }
    app.addSystem(ecs::Phase::kFixedUpdate, std::string{kSyncJointsSystem}, &syncJoints)
        .after(std::string{kSyncToPhysicsSystem});
    app.addSystem(ecs::Phase::kFixedUpdate, std::string{kStepSystem}, &step).after(std::string{kSyncJointsSystem});
    app.addSystem(ecs::Phase::kFixedUpdate, std::string{kSyncFromPhysicsSystem}, &syncFromPhysics)
        .after(std::string{kStepSystem});
    app.addSystem(ecs::Phase::kFixedUpdate, std::string{kEventsSystem}, &sendContactEvents)
        .after(std::string{kSyncFromPhysicsSystem});
    addPhysicsCalls(app);
}

}  // namespace aylo::plugins::physics
