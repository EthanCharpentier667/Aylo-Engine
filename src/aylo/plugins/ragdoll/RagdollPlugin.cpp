/*
** EPITECH PROJECT, 2026
** aylo
** File description:
** RagdollPlugin
*/

#include "plugins/ragdoll/RagdollPlugin.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <format>
#include <glm/common.hpp>
#include <glm/ext/matrix_float4x4.hpp>
#include <glm/ext/quaternion_common.hpp>
#include <glm/ext/quaternion_float.hpp>
#include <glm/ext/quaternion_geometric.hpp>
#include <glm/ext/vector_float3.hpp>
#include <glm/ext/vector_float4.hpp>
#include <glm/geometric.hpp>
#include <glm/matrix.hpp>
#include <iostream>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <unordered_set>
#include <utility>
#include <vector>

#include "aylo/ecs/app/App.hpp"
#include "aylo/ecs/command/Commands.hpp"
#include "aylo/ecs/component/Components.hpp"
#include "aylo/ecs/entity/Entity.hpp"
#include "aylo/ecs/hierarchy/Parent.hpp"
#include "aylo/ecs/query/Query.hpp"
#include "aylo/ecs/query/QueryTerms.hpp"
#include "aylo/ecs/schedule/Phase.hpp"
#include "aylo/ecs/schedule/Schedules.hpp"
#include "aylo/ecs/system/ResourceParam.hpp"
#include "aylo/ecs/system/Side.hpp"
#include "aylo/ecs/time/Time.hpp"
#include "aylo/ecs/type/TypeInfo.hpp"
#include "plugins/animation/AnimGraph.hpp"
#include "plugins/animation/AnimGraphAssets.hpp"
#include "plugins/animation/AnimationPlugin.hpp"
#include "plugins/animation/AnimationSides.hpp"
#include "plugins/animation/Animator.hpp"
#include "plugins/animation/BoneHitbox.hpp"
#include "plugins/animation/Pose.hpp"
#include "plugins/physics/Collider3D.hpp"
#include "plugins/physics/PhysicsPlugin.hpp"
#include "plugins/physics/PhysicsWorld.hpp"
#include "plugins/physics/RigidBody.hpp"
#include "plugins/physics/Velocity3D.hpp"
#include "plugins/ragdoll/Ragdoll.hpp"
#include "plugins/ragdoll/RagdollPlan.hpp"
#include "plugins/ragdoll/detail/RagdollState.hpp"
#include "plugins/transform/Transform.hpp"
#include "plugins/transform/TransformMath.hpp"
#include "plugins/transform/TransformPlugin.hpp"

namespace aylo::plugins::ragdoll {
namespace {
using detail::RagdollState;
using transform::GlobalTransform3D;
using transform::Transform3D;

constexpr std::string_view kAssignIdsSystem = "net.assignIds";  ///< The server's, giving NetworkIds.
constexpr std::string_view kSnapshotSystem = "net.snapshot";    ///< The server's, sending the snapshots.

constexpr float kTeleportSpeed = 50.0F;    ///< Faster than this, in m/s, an entity was put elsewhere: no speed.
constexpr float kTeleportDistance = 2.0F;  ///< Further than this, in m, a ragdoll is drawn there at once.
constexpr float kSmoothing = 0.05F;      ///< Seconds the drawn ragdoll takes to cover most of the way to the server's.
constexpr float kAngularDamping = 1.0F;  ///< A body has muscles and joints that slow it: it does not swing for long.

using Globals = ecs::Query<const GlobalTransform3D>;
using Parts = ecs::Query<const RagdollPart, const Transform3D>;
using Hitboxes = ecs::Query<const animation::BoneHitbox>;

/// @return Where the parent of an entity is in the world; its origin without one.
GlobalTransform3D aboveOf(const ecs::Parent* parent, Globals& globals) {
    if (parent != nullptr) {
        if (const auto placed = globals.get(parent->entity)) {
            return std::get<1>(*placed);
        }
    }
    return {};
}

/// @return How much larger than its model a thing placed by @p world is drawn, one number for the three axes.
float scaleOf(const GlobalTransform3D& world) {
    const glm::vec3 scale = glm::abs(world.scale);
    return std::max({scale.x, scale.y, scale.z});
}

/// @brief Keeps the plan of @p state in step with the graph and the skeleton of its animator. Not while its bodies are
/// there: they are of the old one.
void updatePlan(RagdollState& state, animation::AnimGraphAssets& graphs, const animation::Animator& animator,
                const animation::AnimatorPose& pose) {
    const animation::AnimGraphAssets::Entry* entry = graphs.read(animator.graph);
    const std::shared_ptr<const animation::AnimGraph> graph = entry != nullptr ? entry->graph : nullptr;
    if (!state.parts.empty() || (state.graph == graph && state.skeleton == pose.skeleton)) {
        return;
    }
    state.graph = graph;
    state.skeleton = pose.skeleton;
    state.plan = nullptr;
    state.warned = false;
    // What was drawn was of the old skeleton or the old list.
    state.shown = false;
    state.blending = false;
    if (graph == nullptr || pose.skeleton == nullptr || graph->ragdoll.empty()) {
        return;
    }
    RagdollPlan plan = makeRagdollPlan(pose.skeleton->skeleton, graph->ragdoll);
    for (const std::string& problem : plan.problems) {
        std::cerr << std::format("[Ragdoll] {}: {}\n", graph->path, problem);
    }
    if (!plan.bodies.empty()) {
        state.plan = std::make_shared<const RagdollPlan>(std::move(plan));
    }
}

/// @brief Measures how fast an entity goes between the fixed ticks.
void measureSpeed(detail::EntitySpeed& speed, const glm::vec3& position, const ecs::Time& time) {
    if (speed.known && speed.tick == time.tick) {
        return;
    }
    if (speed.known && time.fixedDelta > 0.0F) {
        const float elapsed = static_cast<float>(time.tick - speed.tick) * time.fixedDelta;
        speed.speed = (position - speed.position) / elapsed;
        if (glm::length(speed.speed) > kTeleportSpeed) {
            speed.speed = glm::vec3{0.0F};
        }
    }
    speed.known = true;
    speed.tick = time.tick;
    speed.position = position;
}

/// @return The pose of the ragdoll of @p state from its bodies; the bones whose body a script despawned keep the turn
/// they have in @p before.
RagdollPose readBodies(const RagdollState& state, const RagdollPose& before, Parts& parts, float scale) {
    RagdollPose pose = before;
    pose.rotations.resize(state.plan->listed, glm::vec4{0.0F, 0.0F, 0.0F, 1.0F});
    for (std::size_t index = 0; index < state.parts.size(); ++index) {
        const auto part = parts.get(state.parts.at(index));
        if (!part) {
            continue;
        }
        const Transform3D& body = std::get<2>(*part);
        const PlannedBody& planned = state.plan->bodies.at(index);
        const Place bone =
            bonePlaceOf(planned, Place{.position = body.position, .rotation = toQuaternion(body.rotation)}, scale);
        pose.rotations.at(planned.listed) = toVector(bone.rotation);
        if (!planned.parent) {
            pose.position = bone.position;
        }
    }
    return pose;
}

/// @return How far under @p from the ground is, up to @p reach; @p reach when there is none. The bodies of ragdolls and
/// the hitboxes are no ground.
float groundUnder(const glm::vec3& from, float reach, const physics::PhysicsWorld& world, Parts& parts,
                  Hitboxes& hitboxes) {
    if (reach <= 0.0F) {
        return reach;
    }
    for (const physics::PhysicsWorld::RayHit3D& hit : world.raycastAll3D(from, {0.0F, -1.0F, 0.0F}, reach)) {
        if (!parts.contains(hit.entity) && !hitboxes.contains(hit.entity)) {
            return hit.distance;
        }
    }
    return reach;
}

/// @brief PostUpdate, on the server: writes the RagdollPose of each active ragdoll from its bodies and puts its entity
/// on the ground under the root bone; turned to where the root faces, in the frame that ends it. Measures the speed of
/// the others.
void followBodies(ecs::Res<physics::PhysicsWorld> world, ecs::Res<ecs::Time> time,
                  ecs::Query<RagdollState, ecs::Optional<RagdollPose>, ecs::Optional<const Ragdoll>, Transform3D,
                             ecs::Optional<const ecs::Parent>>
                      ragdolls,
                  Parts parts, Hitboxes hitboxes, Globals globals) {
    for (auto [entity, state, pose, ragdoll, transform, parent] : ragdolls) {
        const GlobalTransform3D above = aboveOf(parent, globals);
        const GlobalTransform3D placed = transform::combine(above, transform.get());
        if (state->parts.empty()) {
            measureSpeed(state->speed, placed.position, *time);
            continue;
        }
        const float scale = scaleOf(placed);
        if (!pose) {
            continue;  // a script took it off: nothing says where the bones are
        }
        const RagdollPose now = readBodies(state.get(), pose.get(), parts, scale);
        if (now != pose.get()) {
            *pose = now;
        }
        const PlannedBody& root = state->plan->bodies.front();
        const float height = root.rest.position.y * scale;
        GlobalTransform3D moved = placed;
        moved.position = now.position;
        moved.position.y -= groundUnder(now.position, height, *world, parts, hitboxes);
        if (ragdoll == nullptr || !ragdoll->active) {
            const glm::quat turn = toQuaternion(now.rotations.at(root.listed)) * glm::inverse(root.rest.rotation);
            moved.rotation = toVector(headingOf(turn).value_or(toQuaternion(placed.rotation)));
        }
        if (moved.position != placed.position || moved.rotation != placed.rotation) {
            const Transform3D local = transform::toLocal(above, moved);
            transform->position = local.position;
            transform->rotation = local.rotation;
        }
    }
}

/// @brief Moves the ragdoll drawn toward the one the server says: at once where nothing is drawn, at the start, and
/// after a jump.
void approach(RagdollState& state, const RagdollPose& pose, float share) {
    const bool jump = !state.shown || state.rotations.size() != pose.rotations.size() ||
                      glm::distance(state.position, pose.position) > kTeleportDistance;
    const float weight = jump ? 1.0F : share;
    state.position = glm::mix(state.position, pose.position, weight);
    state.rotations.resize(pose.rotations.size(), glm::quat{1.0F, 0.0F, 0.0F, 0.0F});
    for (std::size_t index = 0; index < pose.rotations.size(); ++index) {
        glm::quat& drawn = state.rotations.at(index);
        const glm::quat wanted = toQuaternion(pose.rotations.at(index));
        drawn = weight >= 1.0F ? wanted : glm::normalize(glm::slerp(drawn, wanted, weight));
    }
}

/// @brief Puts the bones of @p pose on the ragdoll drawn, for an entity at @p world; those without a body keep the pose
/// the ragdoll started in.
void showRagdoll(RagdollState& state, animation::AnimatorPose& pose, const GlobalTransform3D& world) {
    const glm::quat toModel = glm::inverse(toQuaternion(world.rotation));
    std::vector<BoneGoal> goals;
    goals.reserve(state.plan->bodies.size());
    for (const PlannedBody& body : state.plan->bodies) {
        goals.push_back(BoneGoal{.bone = body.bone, .rotation = toModel * state.rotations.at(body.listed)});
    }
    goals.front().position = glm::vec3{glm::inverse(transform::toMatrix(world)) * glm::vec4{state.position, 1.0F}};
    pose.local = state.held;
    placeBones(pose.skeleton->skeleton, goals, pose.local, pose.model);
    state.last = pose.local;
}

/// @brief Blends the bones of @p pose from the last pose of the ragdoll, kept where it is in the world, to the
/// animation.
void blendBack(RagdollState& state, animation::AnimatorPose& pose, const GlobalTransform3D& world, float delta) {
    state.age += delta;
    if (state.age >= state.duration) {
        state.blending = false;
        return;
    }
    const float part = state.age / state.duration;
    const float weight = part * part * (3.0F - (2.0F * part));
    const PlannedBody& root = state.plan->bodies.front();
    const Place animated = placeOf(pose.model.at(root.bone));
    const glm::quat fallen = glm::inverse(toQuaternion(world.rotation)) * state.rotations.at(root.listed);
    const glm::vec3 lying = glm::vec3{glm::inverse(transform::toMatrix(world)) * glm::vec4{state.position, 1.0F}};
    const BoneGoal goal{.bone = root.bone,
                        .rotation = glm::normalize(glm::slerp(fallen, animated.rotation, weight)),
                        .position = glm::mix(lying, animated.position, weight)};
    const animation::Pose target = pose.local;
    animation::blendPoses(state.last, target, weight, pose.local);
    placeBones(pose.skeleton->skeleton, std::span{&goal, 1}, pose.local, pose.model);
}

/// @brief Moves the bones of @p pose, of an entity at @p world, for this frame: on the ragdoll @p told says, back from
/// it over @p blend seconds, or, when neither goes on, not at all.
void poseBones(RagdollState& state, animation::AnimatorPose& pose, const GlobalTransform3D& world,
               const RagdollPose* told, float blend, float share, float delta) {
    if (told == nullptr && state.shown) {
        state.shown = false;
        state.blending = true;
        state.age = 0.0F;
        state.duration = blend;
    }
    if (state.blending) {
        blendBack(state, pose, world, delta);
    }
    if (told != nullptr) {
        if (!state.shown) {
            state.held = pose.local;
        }
        approach(state, *told, share);
        state.shown = true;
        state.blending = false;
        showRagdoll(state, pose, world);
    }
    animation::jointMatrices(pose.skeleton->skeleton, pose.model, pose.joints);
}

/// @brief PostUpdate, on both sides: puts the bones of each animated entity where its RagdollPose says, and blends them
/// back to the animation once it says nothing any more. Gives each Ragdoll its state.
void poseRagdolls(ecs::ResMut<animation::AnimGraphAssets> graphs, ecs::Res<animation::AnimationSides> sides,
                  ecs::Res<ecs::Time> time, ecs::Commands& commands,
                  ecs::Query<const Ragdoll, ecs::Without<RagdollState>> fresh,
                  ecs::Query<RagdollState, ecs::Optional<const Ragdoll>, ecs::Optional<const RagdollPose>,
                             const animation::Animator, animation::AnimatorPose, const Transform3D,
                             ecs::Optional<const transform::TransformInterpolation>, ecs::Optional<const ecs::Parent>>
                      ragdolls,
                  Globals globals) {
    for (auto [entity, ragdoll] : fresh) {
        commands.add(entity, RagdollState{});
    }
    // A server without a screen draws nothing: its bones are where the bodies are.
    const float share = sides->client ? 1.0F - std::exp(-time->delta / kSmoothing) : 1.0F;
    for (auto [entity, state, ragdoll, told, animator, pose, transform, interpolation, parent] : ragdolls) {
        updatePlan(*state, *graphs, animator, *pose);
        // A model changed under a ragdoll that is down: its bodies are of the old one.
        if (state->plan == nullptr || pose->model.empty() || state->skeleton != pose->skeleton) {
            state->shown = false;
            state->blending = false;
            continue;
        }
        const bool falls = told != nullptr && told->rotations.size() == state->plan->listed;
        if (!falls && !state->shown && !state->blending) {
            continue;
        }
        const bool blended = sides->client && interpolation != nullptr && interpolation->recorded;
        const GlobalTransform3D world =
            transform::combine(aboveOf(parent, globals), blended ? interpolation->poses3D.drawn : transform);
        poseBones(*state, *pose, world, falls ? told : nullptr, ragdoll != nullptr ? ragdoll->blend : 0.0F, share,
                  time->delta);
    }
}

/// @brief The bodies' entities to spawn for one ragdoll.
struct Fall {
    ecs::Entity entity;                   ///< The animated entity.
    GlobalTransform3D world;              ///< Where it is.
    glm::vec3 speed{0.0F};                ///< How fast its bodies start.
    const physics::Collider3D* collider;  ///< Its own collider, whose layers the bodies take; null without one.
};

/// @brief Spawns the bodies of @p state where the bones of @p pose are.
/// @return Where they start, as the RagdollPose of the entity.
RagdollPose spawnBodies(ecs::Commands& commands, physics::PhysicsWorld& world, RagdollState& state,
                        const animation::AnimatorPose& pose, const Fall& fall) {
    const float scale = scaleOf(fall.world);
    const glm::mat4 toWorld = transform::toMatrix(fall.world);
    RagdollPose started{.rotations = std::vector<glm::vec4>(state.plan->listed, glm::vec4{0.0F, 0.0F, 0.0F, 1.0F})};
    for (const PlannedBody& body : state.plan->bodies) {
        const Place bone = placeOf(toWorld * pose.model.at(body.bone));
        const Place place = bodyPlaceOf(body, bone, scale);
        physics::Collider3D collider = colliderOf(body, scale);
        if (fall.collider != nullptr) {
            collider.layer = fall.collider->layer;
            collider.mask = fall.collider->mask;
        }
        auto part = commands.spawn();
        part.add(RagdollPart{.animator = fall.entity, .bone = body.description.boneId})
            .add(Transform3D{.position = place.position, .rotation = toVector(place.rotation)})
            .add(collider)
            .add(physics::RigidBody{
                .mass = body.description.mass, .angularDamping = kAngularDamping, .continuousCollision = true})
            .add(physics::Velocity3D{.linear = fall.speed});
        if (body.parent) {
            part.add(jointOf(body, state.plan->bodies.at(*body.parent), state.parts.at(*body.parent), scale));
        } else {
            started.position = bone.position;
        }
        started.rotations.at(body.listed) = toVector(bone.rotation);
        world.setCollisionGroup(part.getEntity(), fall.entity);
        state.parts.push_back(part.getEntity());
    }
    return started;
}

/// @brief The ragdolls to switch, with what comes and goes with their bodies.
using Switched = ecs::Query<RagdollState, ecs::Optional<const Ragdoll>, ecs::Optional<RagdollPose>,
                            const animation::AnimatorPose, const Transform3D, ecs::Optional<const ecs::Parent>,
                            ecs::Optional<const physics::Collider3D>, ecs::Optional<physics::Velocity3D>>;

/// @brief Despawns the bodies of @p state and gives the entity its own back.
/// @param collider The collider the entity has now: one a script gave it meanwhile stays.
void removeBodies(ecs::Commands& commands, ecs::Entity entity, RagdollState& state, const physics::Collider3D* collider,
                  Parts& parts) {
    for (const ecs::Entity part : state.parts) {
        if (parts.contains(part)) {
            commands.despawn(part);
        }
    }
    state.parts.clear();
    state.speed = {};
    if (const std::optional<physics::Collider3D> own = std::exchange(state.collider, std::nullopt);
        own && collider == nullptr) {
        commands.add(entity, *own);
    }
}

/// @return Whether a ragdoll that is wanted can start; reports, once, the one whose graph names no bone.
bool canFall(RagdollState& state, const animation::AnimatorPose& pose) {
    if (state.plan != nullptr && !pose.model.empty()) {
        return true;
    }
    // Not reported while the files are still to be read.
    if (state.graph != nullptr && state.skeleton != nullptr && !state.warned) {
        state.warned = true;
        std::cerr << std::format("[Ragdoll] {}: a ragdoll needs a [ragdoll] section naming its bones\n",
                                 state.graph->path);
    }
    return false;
}

/// @brief PostUpdate, on the server: makes the bodies of the ragdolls that became active, from the bones as drawn, and
/// removes those of the ragdolls that no longer are.
void switchRagdolls(ecs::ResMut<physics::PhysicsWorld> world, ecs::Commands& commands, Switched ragdolls, Parts parts,
                    Globals globals) {
    for (auto [entity, state, ragdoll, told, pose, transform, parent, collider, velocity] : ragdolls) {
        const bool wanted = ragdoll != nullptr && ragdoll->active;
        if (wanted == !state->parts.empty()) {
            continue;
        }
        if (!wanted) {
            removeBodies(commands, entity, *state, collider, parts);
            if (told) {
                told->rotations.clear();
            }
            if (velocity) {
                *velocity = physics::Velocity3D{};
            }
        } else if (canFall(*state, pose)) {
            RagdollPose started = spawnBodies(commands, *world, *state, pose,
                                              Fall{.entity = entity,
                                                   .world = transform::combine(aboveOf(parent, globals), transform),
                                                   .speed = state->speed.speed + ragdoll->velocity,
                                                   .collider = collider});
            if (collider != nullptr) {
                state->collider = *collider;
                commands.entity(entity).remove<physics::Collider3D>();
            }
            commands.add(entity, std::move(started));
        }
    }
}

/// @brief PostUpdate, on the server: despawns the bodies whose animated entity is gone (the ECS clears the reference),
/// and keeps the hitboxes of the ragdolls from pushing their bodies.
void tidyBodies(ecs::ResMut<physics::PhysicsWorld> world, ecs::Commands& commands, Parts parts, Hitboxes hitboxes) {
    std::unordered_set<ecs::Entity> fallen;
    for (auto [entity, part, transform] : parts) {
        if (part.animator.isNull()) {
            commands.despawn(entity);
        } else {
            fallen.insert(part.animator);
        }
    }
    if (fallen.empty()) {
        return;
    }
    for (auto [entity, hitbox] : hitboxes) {
        if (fallen.contains(hitbox.animator)) {
            world->setCollisionGroup(entity, hitbox.animator);
        }
    }
}
}  // namespace

std::string_view RagdollPlugin::getName() const noexcept { return kName; }

std::span<const std::string_view> RagdollPlugin::getDependencies() const noexcept {
    static constexpr std::array<std::string_view, 3> kDependencies{
        transform::TransformPlugin::kName, animation::AnimationPlugin::kName, physics::PhysicsPlugin::kName};
    return kDependencies;
}

void RagdollPlugin::build(ecs::App& app) {
    using animation::AnimationPlugin;
    using transform::TransformPlugin;
    ecs::Components& components = app.getWorld().getComponents();
    static_cast<void>(components.registerType<Ragdoll>({.replication = ecs::ReplicationMode::kEveryChange}));
    static_cast<void>(components.registerType<RagdollPose>({.replication = ecs::ReplicationMode::kEveryChange}));
    static_cast<void>(components.registerType<RagdollPart>({.presence = ecs::Presence::kServerOnly}));
    static_cast<void>(components.registerType<RagdollState>());
    // Named, not included: a plugin never depends on the replication module. Declared as groups, so an App without the
    // server's systems orders against nothing instead of failing on an unknown name.
    app.getSchedules().declareGroup(std::string{kAssignIdsSystem});
    app.getSchedules().declareGroup(std::string{kSnapshotSystem});
    app.addSystem(ecs::Phase::kPostUpdate, std::string{kFollowSystem}, &followBodies)
        .after(std::string{AnimationPlugin::kConstrainSystem})
        .before(std::string{kPoseSystem});
    app.addSystem(ecs::Phase::kPostUpdate, std::string{kPoseSystem}, &poseRagdolls)
        .after(std::string{AnimationPlugin::kConstrainSystem})
        .before(std::string{AnimationPlugin::kPlaceHitboxesSystem})
        .setSide(ecs::Side::kBoth);
    app.addSystem(ecs::Phase::kPostUpdate, std::string{kSwitchSystem}, &switchRagdolls)
        .after(std::string{kPoseSystem})
        .before(std::string{AnimationPlugin::kPlaceHitboxesSystem})
        .before(std::string{TransformPlugin::kPropagateSystem})
        .before(std::string{kAssignIdsSystem})
        .before(std::string{kSnapshotSystem});
    app.addSystem(ecs::Phase::kPostUpdate, std::string{kTidySystem}, &tidyBodies)
        .after(std::string{kSwitchSystem})
        .before(std::string{AnimationPlugin::kPlaceHitboxesSystem})
        .before(std::string{TransformPlugin::kPropagateSystem});
}

}  // namespace aylo::plugins::ragdoll
