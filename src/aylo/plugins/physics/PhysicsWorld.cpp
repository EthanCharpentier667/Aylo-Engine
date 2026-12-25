/*
** EPITECH PROJECT, 2026
** aylo
** File description:
** PhysicsWorld
*/

#include "plugins/physics/PhysicsWorld.hpp"

#include <Jolt/Jolt.h>  // IWYU pragma: keep
#include <Jolt/Core/Core.h>
#include <Jolt/Core/Reference.h>
#include <Jolt/Math/MathTypes.h>
#include <Jolt/Math/Real.h>
#include <Jolt/Math/Vec3.h>
#include <Jolt/Physics/Body/Body.h>
#include <Jolt/Physics/Body/BodyCreationSettings.h>
#include <Jolt/Physics/Body/BodyID.h>
#include <Jolt/Physics/Body/BodyInterface.h>
#include <Jolt/Physics/Body/BodyLock.h>
#include <Jolt/Physics/Body/BodyManager.h>
#include <Jolt/Physics/Body/BodyType.h>
#include <Jolt/Physics/Body/MotionProperties.h>
#include <Jolt/Physics/Body/MotionType.h>
#include <Jolt/Physics/Collision/CastResult.h>
#include <Jolt/Physics/Collision/CollideShape.h>
#include <Jolt/Physics/Collision/CollisionCollectorImpl.h>
#include <Jolt/Physics/Collision/NarrowPhaseQuery.h>
#include <Jolt/Physics/Collision/RayCast.h>
#include <Jolt/Physics/Collision/Shape/Shape.h>
#include <Jolt/Physics/Collision/ShapeCast.h>
#include <Jolt/Physics/EActivation.h>
#include <Jolt/Physics/EPhysicsUpdateError.h>
#include <Jolt/Physics/PhysicsSystem.h>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <format>
#include <glm/ext/vector_float2.hpp>
#include <glm/geometric.hpp>
#include <limits>
#include <memory>
#include <optional>
#include <span>
#include <unordered_map>
#include <utility>
#include <vector>

#include "aylo/ecs/entity/Entity.hpp"
#include "plugins/physics/Collider.hpp"
#include "plugins/physics/ColliderPart.hpp"
#include "plugins/physics/PhysicsHandle.hpp"
#include "plugins/physics/PhysicsSettings.hpp"
#include "plugins/physics/QueryFilter.hpp"
#include "plugins/physics/RigidBody.hpp"
#include "plugins/physics/Velocity.hpp"
#include "plugins/physics/detail/BodySettings.hpp"
#include "plugins/physics/detail/CompoundBodies.hpp"
#include "plugins/physics/detail/ContactCollector.hpp"
#include "plugins/physics/detail/JoltMath.hpp"
#include "plugins/physics/detail/JoltRuntime.hpp"
#include "plugins/physics/detail/QueryFilters.hpp"
#include "plugins/physics/detail/WorldImpl.hpp"
#include "plugins/physics/exceptions/PhysicsExceptions.hpp"
#include "plugins/transform/Transform.hpp"

namespace aylo::plugins::physics {

namespace {
/// @brief One collision step per update: our fixed step (1/60 s) is short enough.
constexpr int kCollisionSteps = 1;

/// @brief Checks the settings, then takes a handle to Jolt's setup, so invalid settings never set Jolt up.
/// @throws exceptions::PhysicsException When a setting is invalid.
std::shared_ptr<const detail::JoltRuntime> acquireRuntime(const PhysicsSettings& settings) {
    if (!(settings.unitsPerMeter > 0.0F)) {
        throw exceptions::PhysicsException{
            std::format("PhysicsSettings::unitsPerMeter must be positive, got {}", settings.unitsPerMeter)};
    }
    if (settings.maxBodies == 0 || settings.maxBodyPairs == 0 || settings.maxContactConstraints == 0) {
        throw exceptions::PhysicsException{
            "PhysicsSettings: maxBodies, maxBodyPairs and maxContactConstraints "
            "must be positive"};
    }
    if (settings.tempAllocatorBytes == 0 || settings.tempAllocatorBytes > std::numeric_limits<JPH::uint>::max()) {
        throw exceptions::PhysicsException{std::format("PhysicsSettings::tempAllocatorBytes must be in [1, {}], got {}",
                                                       std::numeric_limits<JPH::uint>::max(),
                                                       settings.tempAllocatorBytes)};
    }
    return detail::JoltRuntime::acquire();
}

/// @return A body's velocity in world units, Y down.
Velocity fromJoltVelocity(JPH::Vec3Arg linear, JPH::Vec3Arg angular, float unitsPerMeter) noexcept {
    return Velocity{.linear = detail::fromJolt2D(linear) * unitsPerMeter,
                    .angular = detail::fromJoltAngle2D(angular.GetZ())};
}
}  // namespace

PhysicsWorld::PhysicsWorld(const PhysicsSettings& settings)
    : _runtime{acquireRuntime(settings)}, _impl{std::make_unique<Impl>(settings)} {}

PhysicsWorld::~PhysicsWorld() = default;

PhysicsWorld::PhysicsWorld(PhysicsWorld&& other) noexcept = default;

PhysicsWorld& PhysicsWorld::operator=(PhysicsWorld&& other) noexcept {
    _impl = std::move(other._impl);
    _runtime = std::move(other._runtime);
    return *this;
}

glm::vec2 PhysicsWorld::getGravity() const noexcept {
    return detail::fromJolt2D(_impl->system.GetGravity()) * _impl->unitsPerMeter;
}

float PhysicsWorld::getUnitsPerMeter() const noexcept { return _impl->unitsPerMeter; }

std::size_t PhysicsWorld::getBodyCount() const noexcept { return _impl->system.GetNumBodies(); }

std::uint64_t PhysicsWorld::getStepCount() const noexcept { return _impl->steps; }

bool PhysicsWorld::didLastStepDropContacts() const noexcept { return _impl->droppedContacts; }

std::optional<PhysicsHandle> PhysicsWorld::findBody(ecs::Entity entity) const {
    const auto found = _impl->bodies.find(entity.getBits());
    if (found == _impl->bodies.end()) {
        return std::nullopt;
    }
    return PhysicsHandle{.body = found->second.body.GetIndexAndSequenceNumber()};
}

std::optional<ecs::Entity> PhysicsWorld::findEntity(PhysicsHandle handle) const {
    const JPH::BodyID id{handle.body};
    if (id.IsInvalid()) {
        return std::nullopt;
    }
    const JPH::BodyLockRead lock{_impl->system.GetBodyLockInterface(), id};
    if (!lock.Succeeded()) {
        return std::nullopt;
    }
    return detail::entityFromBits(lock.GetBody().GetUserData());
}

bool PhysicsWorld::isOutOfSync(ecs::Entity entity, const transform::Transform2D& transform) const {
    const auto found = _impl->find(entity, /*spatial=*/false);
    return found != _impl->bodies.end() && !found->second.isAt(transform.position, transform.rotation);
}

bool PhysicsWorld::isLocalOutOfSync(ecs::Entity entity, const transform::Transform2D& local) const {
    const auto found = _impl->find(entity, /*spatial=*/false);
    return found != _impl->bodies.end() && found->second.lastLocalPosition &&
           (*found->second.lastLocalPosition != local.position || found->second.lastLocalRotation != local.rotation);
}

std::optional<PhysicsWorld::BodyPose> PhysicsWorld::getBodyPose(ecs::Entity entity) const {
    const auto found = _impl->find(entity, /*spatial=*/false);
    if (found == _impl->bodies.end()) {
        return std::nullopt;
    }
    const JPH::BodyInterface& bodyInterface = _impl->system.GetBodyInterface();
    return BodyPose{
        .entity = entity,
        .position = detail::fromJolt2D(bodyInterface.GetPosition(found->second.body)) * _impl->unitsPerMeter,
        .rotation = detail::fromJoltRotation2D(bodyInterface.GetRotation(found->second.body))};
}

std::optional<glm::vec2> PhysicsWorld::getBodyPosition(ecs::Entity entity) const {
    const auto found = _impl->find(entity, /*spatial=*/false);
    if (found == _impl->bodies.end()) {
        return std::nullopt;
    }
    return detail::fromJolt2D(_impl->system.GetBodyInterface().GetPosition(found->second.body)) * _impl->unitsPerMeter;
}

std::optional<Velocity> PhysicsWorld::getBodyVelocity(ecs::Entity entity) const {
    const auto found = _impl->find(entity, /*spatial=*/false);
    if (found == _impl->bodies.end()) {
        return std::nullopt;
    }
    const JPH::BodyInterface& bodyInterface = _impl->system.GetBodyInterface();
    return fromJoltVelocity(bodyInterface.GetLinearVelocity(found->second.body),
                            bodyInterface.GetAngularVelocity(found->second.body), _impl->unitsPerMeter);
}

bool PhysicsWorld::isVelocityOutOfSync(ecs::Entity entity, const Velocity& velocity) const {
    const auto found = _impl->find(entity, /*spatial=*/false);
    return found != _impl->bodies.end() &&
           _impl->system.GetBodyInterface().GetMotionType(found->second.body) != JPH::EMotionType::Static &&
           found->second.lastVelocity != velocity;
}

void PhysicsWorld::setGravity(glm::vec2 gravity) noexcept {
    _impl->system.SetGravity(detail::toJolt2D(gravity / _impl->unitsPerMeter));
}

void PhysicsWorld::step(float deltaSeconds) {
    _impl->applyPushes();
    _impl->applyGravity3D();
    _impl->joints.steer(deltaSeconds);
    const JPH::EPhysicsUpdateError errors =
        _impl->system.Update(deltaSeconds, kCollisionSteps, &_impl->tempAllocator, &_impl->jobSystem);
    _impl->contacts.settle(_impl->system.GetBodyInterfaceNoLock());
    _impl->droppedContacts = errors != JPH::EPhysicsUpdateError::None;
    _impl->broadPhaseDirty = false;
    ++_impl->steps;
}

void PhysicsWorld::releaseBroadPhase() {
    if (!_impl->broadPhaseDirty) {
        return;
    }
    _impl->system.OptimizeBroadPhase();
    _impl->broadPhaseDirty = false;
}

JPH::BodyID PhysicsWorld::Impl::replaceBody(const JPH::BodyCreationSettings& settings,
                                            std::vector<detail::CompoundPart> parts, bool spatial) {
    JPH::BodyInterface& bodyInterface = system.GetBodyInterface();
    JPH::Vec3 linearVelocity = JPH::Vec3::sZero();
    JPH::Vec3 angularVelocity = JPH::Vec3::sZero();
    if (const auto old = bodies.find(settings.mUserData); old != bodies.end()) {
        if (old->second.spatial == spatial &&
            bodyInterface.GetMotionType(old->second.body) != JPH::EMotionType::Static) {
            linearVelocity = bodyInterface.GetLinearVelocity(old->second.body);
            angularVelocity = bodyInterface.GetAngularVelocity(old->second.body);
        }
        destroy(old->second.body);
        bodies.erase(old);
    }
    const JPH::Body* const created = bodyInterface.CreateBody(settings);
    if (created == nullptr) {
        throw exceptions::PhysicsException{"The physics world is full: raise PhysicsSettings::maxBodies"};
    }
    const JPH::BodyID id = created->GetID();
    if (parts.size() > 1) {
        compounds.add(id, std::move(parts));
    }
    const bool moving = settings.mMotionType != JPH::EMotionType::Static;
    broadPhaseDirty = true;
    bodyInterface.AddBody(id, moving ? JPH::EActivation::Activate : JPH::EActivation::DontActivate);
    if (moving) {
        bodyInterface.SetLinearAndAngularVelocity(id, linearVelocity, angularVelocity);
    }
    return id;
}

void PhysicsWorld::Impl::refreshCompound(JPH::BodyID body) {
    const std::vector<detail::CompoundPart>* const parts = compounds.find(body);
    if (parts == nullptr) {
        return;
    }
    const JPH::BodyInterface& bodyInterface = system.GetBodyInterface();
    bodyInterface.SetShape(body, detail::makeCompound(*parts), /*inUpdateMassProperties=*/false,
                           JPH::EActivation::Activate);
    const JPH::BodyLockWrite lock{system.GetBodyLockInterface(), body};
    if (!lock.Succeeded() || !lock.GetBody().IsDynamic()) {
        return;
    }
    JPH::MotionProperties& motion = *lock.GetBody().GetMotionProperties();
    const float inverseMass = motion.GetInverseMass();
    if (inverseMass > 0.0F) {
        motion.SetMassProperties(motion.GetAllowedDOFs(), detail::massOf(*parts, 1.0F / inverseMass));
    }
}

PhysicsHandle PhysicsWorld::createBody(ecs::Entity entity, const Collider& collider, const RigidBody* body,
                                       const transform::Transform2D& at, std::span<const ColliderPart> parts) {
    const bool isStatic = body == nullptr || body->type == BodyType::kStatic;
    const float unitsPerMeter = _impl->unitsPerMeter;
    std::vector<detail::CompoundPart> colliders;
    colliders.reserve(parts.size() + 1);
    colliders.push_back(
        detail::makePart(collider, unitsPerMeter, isStatic, entity.getBits(), transform::Transform2D{}));
    for (const ColliderPart& part : parts) {
        colliders.push_back(detail::makePart(part.collider, unitsPerMeter, isStatic, part.entity.getBits(), part.pose));
    }
    const JPH::BodyCreationSettings settings = detail::makeBodySettings(
        colliders, body, detail::toJolt2D(at.position / unitsPerMeter), detail::toJoltRotation2D(at.rotation));
    const JPH::BodyID id = _impl->replaceBody(settings, std::move(colliders), /*spatial=*/false);
    _impl->bodies.insert_or_assign(entity.getBits(), Impl::BodyEntry{
                                                         .body = id,
                                                         .hasRigidBody = body != nullptr,
                                                         .seenPass = _impl->pass,
                                                         .lastPosition = at.position,
                                                         .lastRotation = at.rotation,
                                                         .parts = {parts.begin(), parts.end()},
                                                     });
    return PhysicsHandle{.body = id.GetIndexAndSequenceNumber()};
}

bool PhysicsWorld::syncParts(ecs::Entity entity, std::span<const ColliderPart> parts) {
    const auto found = _impl->find(entity, /*spatial=*/false);
    if (found == _impl->bodies.end()) {
        return false;
    }
    std::vector<ColliderPart>& known = found->second.parts;
    if (!std::ranges::equal(known, parts, [](const ColliderPart& left, const ColliderPart& right) {
            return left.entity == right.entity && left.collider == right.collider;
        })) {
        return false;
    }
    bool moved = false;
    std::size_t index = 0;
    for (const ColliderPart& wanted : parts) {
        transform::Transform2D& pose = known.at(index++).pose;
        if (pose.position == wanted.pose.position && pose.rotation == wanted.pose.rotation) {
            continue;
        }
        moved = true;
        pose = wanted.pose;
        // The body's own collider is the first of its parts.
        detail::CompoundPart& part = _impl->compounds.find(found->second.body)->at(index);
        part.position = detail::toJolt2D(pose.position / _impl->unitsPerMeter);
        part.rotation = detail::toJoltRotation2D(pose.rotation);
    }
    if (moved) {
        _impl->refreshCompound(found->second.body);
    }
    return true;
}

bool PhysicsWorld::destroyBody(ecs::Entity entity) {
    const auto found = _impl->bodies.find(entity.getBits());
    if (found == _impl->bodies.end()) {
        return false;
    }
    _impl->destroy(found->second.body);
    _impl->bodies.erase(found);
    return true;
}

void PhysicsWorld::beginBodyPass() noexcept { ++_impl->pass; }

bool PhysicsWorld::touchBody(ecs::Entity entity, bool hasRigidBody) noexcept {
    const auto found = _impl->find(entity, /*spatial=*/false);
    if (found == _impl->bodies.end() || found->second.hasRigidBody != hasRigidBody) {
        return false;
    }
    found->second.seenPass = _impl->pass;
    return true;
}

std::vector<ecs::Entity> PhysicsWorld::endBodyPass() {
    std::vector<ecs::Entity> destroyed;
    for (auto entry = _impl->bodies.begin(); entry != _impl->bodies.end();) {
        if (entry->second.seenPass == _impl->pass) {
            ++entry;
            continue;
        }
        _impl->destroy(entry->second.body);
        destroyed.push_back(detail::entityFromBits(entry->first));
        entry = _impl->bodies.erase(entry);
    }
    std::erase_if(_impl->refused, [this](const auto& refusal) { return refusal.second.seenPass != _impl->pass; });
    _impl->contacts.forgetGroups([this](std::uint64_t entity) { return !_impl->bodies.contains(entity); });
    return destroyed;
}

void PhysicsWorld::setCollisionGroup(ecs::Entity entity, ecs::Entity group) {
    if (!_impl->contacts.setGroup(entity.getBits(), group.getBits())) {
        return;
    }
    if (const auto found = _impl->bodies.find(entity.getBits()); found != _impl->bodies.end()) {
        _impl->system.GetBodyInterface().InvalidateContactCache(found->second.body);
    }
}

void PhysicsWorld::moveKinematic(ecs::Entity entity, const transform::Transform2D& transform, float deltaSeconds) {
    const auto found = _impl->find(entity, /*spatial=*/false);
    if (found == _impl->bodies.end()) {
        return;
    }
    JPH::BodyInterface& bodyInterface = _impl->system.GetBodyInterface();
    if (bodyInterface.GetMotionType(found->second.body) != JPH::EMotionType::Kinematic) {
        return;
    }
    bodyInterface.MoveKinematic(found->second.body, detail::toJolt2D(transform.position / _impl->unitsPerMeter),
                                detail::toJoltRotation2D(transform.rotation), deltaSeconds);
    found->second.remember(transform.position, transform.rotation);
    found->second.lastVelocity.reset();
    found->second.kinematicMoveStep = _impl->steps + 1;
}

void PhysicsWorld::teleport(ecs::Entity entity, const transform::Transform2D& transform) {
    const auto found = _impl->find(entity, /*spatial=*/false);
    if (found == _impl->bodies.end()) {
        return;
    }
    _impl->system.GetBodyInterface().SetPositionAndRotation(
        found->second.body, detail::toJolt2D(transform.position / _impl->unitsPerMeter),
        detail::toJoltRotation2D(transform.rotation), JPH::EActivation::Activate);
    found->second.remember(transform.position, transform.rotation);
}

void PhysicsWorld::rememberPose(ecs::Entity entity, const transform::Transform2D& pose) {
    const auto found = _impl->find(entity, /*spatial=*/false);
    if (found != _impl->bodies.end()) {
        found->second.remember(pose.position, pose.rotation);
    }
}

void PhysicsWorld::rememberLocal(ecs::Entity entity, const transform::Transform2D& local) {
    const auto found = _impl->find(entity, /*spatial=*/false);
    if (found != _impl->bodies.end()) {
        found->second.lastLocalPosition = local.position;
        found->second.lastLocalRotation = local.rotation;
    }
}

void PhysicsWorld::setVelocity(ecs::Entity entity, const Velocity& velocity) {
    const auto found = _impl->find(entity, /*spatial=*/false);
    if (found == _impl->bodies.end()) {
        return;
    }
    JPH::BodyInterface& bodyInterface = _impl->system.GetBodyInterface();
    if (bodyInterface.GetMotionType(found->second.body) == JPH::EMotionType::Static) {
        return;
    }
    bodyInterface.SetLinearAndAngularVelocity(found->second.body,
                                              detail::toJolt2D(velocity.linear / _impl->unitsPerMeter),
                                              JPH::Vec3{0.0F, 0.0F, detail::toJoltAngle2D(velocity.angular)});
    found->second.lastVelocity = velocity;
}

void PhysicsWorld::applyForce(ecs::Entity entity, glm::vec2 force) {
    _impl->queue(entity, Impl::PushKind::kForce, detail::toJolt2D(force / _impl->unitsPerMeter));
}

void PhysicsWorld::applyImpulse(ecs::Entity entity, glm::vec2 impulse) {
    _impl->queue(entity, Impl::PushKind::kImpulse, detail::toJolt2D(impulse / _impl->unitsPerMeter));
}

void PhysicsWorld::applyTorque(ecs::Entity entity, float torque) {
    const float metersSquared = _impl->unitsPerMeter * _impl->unitsPerMeter;
    _impl->queue(entity, Impl::PushKind::kTorque, JPH::Vec3{0.0F, 0.0F, detail::toJoltAngle2D(torque / metersSquared)});
}

std::vector<PhysicsWorld::BodyPose> PhysicsWorld::collectMovedBodies() {
    JPH::BodyIDVector active;
    _impl->system.GetActiveBodies(JPH::EBodyType::RigidBody, active);
    std::vector<BodyPose> poses;
    poses.reserve(active.size());
    const JPH::BodyLockInterface& locks = _impl->system.GetBodyLockInterface();
    for (const JPH::BodyID id : active) {
        const JPH::BodyLockRead lock{locks, id};
        if (!lock.Succeeded() || lock.GetBody().IsStatic()) {
            continue;
        }
        const JPH::Body& body = lock.GetBody();
        const auto found = _impl->bodies.find(body.GetUserData());
        if (found == _impl->bodies.end() || found->second.spatial ||
            (body.IsKinematic() && found->second.kinematicMoveStep == _impl->steps)) {
            continue;
        }
        const glm::vec2 position = detail::fromJolt2D(body.GetPosition()) * _impl->unitsPerMeter;
        const float rotation = detail::fromJoltRotation2D(body.GetRotation());
        if (found->second.isAt(position, rotation)) {
            continue;
        }
        found->second.remember(position, rotation);
        poses.push_back(
            BodyPose{.entity = detail::entityFromBits(found->first), .position = position, .rotation = rotation});
    }
    return poses;
}

// takeContacts() converts one kind to the other with a cast: both enums list the same kinds in the same order.
static_assert(static_cast<int>(PhysicsWorld::Contact::Kind::kCollisionStarted) ==
              static_cast<int>(detail::ContactCollector::ContactEvent::Kind::kCollisionStarted));
static_assert(static_cast<int>(PhysicsWorld::Contact::Kind::kCollisionEnded) ==
              static_cast<int>(detail::ContactCollector::ContactEvent::Kind::kCollisionEnded));
static_assert(static_cast<int>(PhysicsWorld::Contact::Kind::kTriggerEntered) ==
              static_cast<int>(detail::ContactCollector::ContactEvent::Kind::kTriggerEntered));
static_assert(static_cast<int>(PhysicsWorld::Contact::Kind::kTriggerExited) ==
              static_cast<int>(detail::ContactCollector::ContactEvent::Kind::kTriggerExited));

std::vector<PhysicsWorld::Contact> PhysicsWorld::takeContacts() {
    const std::vector<detail::ContactCollector::ContactEvent> events = _impl->contacts.take();
    std::vector<Contact> contacts;
    contacts.reserve(events.size());
    for (const detail::ContactCollector::ContactEvent& event : events) {
        const auto body = _impl->bodies.find(event.firstBody);
        if (body != _impl->bodies.end() && body->second.spatial) {
            contacts.push_back(Contact{
                .kind = static_cast<Contact::Kind>(event.kind),
                .first = detail::entityFromBits(event.first),
                .second = detail::entityFromBits(event.second),
                .firstBody = detail::entityFromBits(event.firstBody),
                .secondBody = detail::entityFromBits(event.secondBody),
                .spatial = true,
                .point3D = detail::fromJolt(event.point),
                .normal3D = detail::fromJolt(event.normal),
            });
            continue;
        }
        contacts.push_back(Contact{
            .kind = static_cast<Contact::Kind>(event.kind),
            .first = detail::entityFromBits(event.first),
            .second = detail::entityFromBits(event.second),
            .firstBody = detail::entityFromBits(event.firstBody),
            .secondBody = detail::entityFromBits(event.secondBody),
            .point = detail::fromJolt2D(event.point) * _impl->unitsPerMeter,
            .normal = detail::fromJolt2D(event.normal),
        });
    }
    return contacts;
}

namespace {
/// @return The direction of a query, unit; nothing when it has no length or the query no reach.
std::optional<glm::vec2> queryDirection(glm::vec2 direction, float maxDistance) noexcept {
    const float length = glm::length(direction);
    if (!(length > 0.0F) || !(maxDistance > 0.0F)) {
        return std::nullopt;
    }
    return direction / length;
}

/// @return The ray of a query; nothing when its direction has no length or it has no reach.
std::optional<JPH::RRayCast> rayOf(glm::vec2 origin, glm::vec2 direction, float maxDistance,
                                   float unitsPerMeter) noexcept {
    const std::optional<glm::vec2> unit = queryDirection(direction, maxDistance);
    if (!unit) {
        return std::nullopt;
    }
    return JPH::RRayCast{detail::toJolt2D(origin / unitsPerMeter),
                         detail::toJolt2D(*unit * (maxDistance / unitsPerMeter))};
}

/// @return What @p ray hit, in world units; nothing if the body went away.
template <typename Impl>
std::optional<PhysicsWorld::RayHit> hitOf(const Impl& world, const JPH::RRayCast& ray, const JPH::RayCastResult& result,
                                          float maxDistance) {
    const JPH::RVec3 point = ray.GetPointOnRay(result.mFraction);
    const auto touched = world.touchedBy(result.mBodyID, result.mSubShapeID2, &point);
    if (!touched) {
        return std::nullopt;
    }
    return PhysicsWorld::RayHit{.entity = touched->entity,
                                .point = detail::fromJolt2D(point) * world.unitsPerMeter,
                                .normal = detail::fromJolt2D(touched->normal),
                                .distance = result.mFraction * maxDistance,
                                .body = touched->body};
}
}  // namespace

std::optional<PhysicsWorld::RayHit> PhysicsWorld::raycast(glm::vec2 origin, glm::vec2 direction, float maxDistance,
                                                          const QueryFilter& filter) const {
    const std::optional<JPH::RRayCast> ray = rayOf(origin, direction, maxDistance, _impl->unitsPerMeter);
    if (!ray) {
        return std::nullopt;
    }
    JPH::ClosestHitCollisionCollector<JPH::CastRayCollector> collector;
    _impl->castRay(*ray, filter, /*spatial=*/false, collector);
    return collector.HadHit() ? hitOf(*_impl, *ray, collector.mHit, maxDistance) : std::nullopt;
}

std::vector<PhysicsWorld::RayHit> PhysicsWorld::raycastAll(glm::vec2 origin, glm::vec2 direction, float maxDistance,
                                                           const QueryFilter& filter) const {
    const std::optional<JPH::RRayCast> ray = rayOf(origin, direction, maxDistance, _impl->unitsPerMeter);
    if (!ray) {
        return {};
    }
    JPH::AllHitCollisionCollector<JPH::CastRayCollector> collector;
    _impl->castRay(*ray, filter, /*spatial=*/false, collector);
    collector.Sort();
    std::vector<RayHit> hits;
    for (const JPH::RayCastResult& result : collector.mHits) {
        const std::optional<RayHit> hit = hitOf(*_impl, *ray, result, maxDistance);
        if (hit && std::ranges::find(hits, hit->entity, &RayHit::entity) == hits.end()) {
            hits.push_back(*hit);
        }
    }
    return hits;
}

std::optional<PhysicsWorld::RayHit> PhysicsWorld::shapeCast(const Collider& shape, glm::vec2 from, glm::vec2 direction,
                                                            float maxDistance, const QueryFilter& filter) const {
    const std::optional<glm::vec2> unit = queryDirection(direction, maxDistance);
    if (!unit) {
        return std::nullopt;
    }
    const JPH::RefConst<JPH::Shape> joltShape = detail::makeShape(shape, _impl->unitsPerMeter);
    const JPH::RShapeCast cast = JPH::RShapeCast::sFromWorldTransform(
        joltShape.GetPtr(), JPH::Vec3::sOne(), JPH::RMat44::sTranslation(detail::toJolt2D(from / _impl->unitsPerMeter)),
        detail::toJolt2D(*unit * (maxDistance / _impl->unitsPerMeter)));
    const detail::MaskLayerFilter layerFilter{filter.mask, false};
    const detail::QueryBodyFilter bodyFilter{_impl->ignoredBody(filter), filter.includeSensors};
    JPH::ClosestHitCollisionCollector<JPH::CastShapeCollector> collector;
    _impl->system.GetNarrowPhaseQuery().CastShape(cast, JPH::ShapeCastSettings{}, JPH::RVec3::sZero(), collector, {},
                                                  layerFilter, bodyFilter, _impl->partFilter(filter));
    if (!collector.HadHit()) {
        return std::nullopt;
    }
    const JPH::ShapeCastResult& result = collector.mHit;
    const JPH::Vec3 normal =
        result.mPenetrationAxis.IsNearZero() ? JPH::Vec3::sZero() : -result.mPenetrationAxis.Normalized();
    const std::optional<Impl::Touched> touched = _impl->touchedBy(result.mBodyID2, result.mSubShapeID2);
    if (!touched) {
        return std::nullopt;
    }
    return RayHit{.entity = touched->entity,
                  .point = detail::fromJolt2D(JPH::RVec3{result.mContactPointOn2}) * _impl->unitsPerMeter,
                  .normal = detail::fromJolt2D(normal),
                  .distance = result.mFraction * maxDistance,
                  .body = touched->body};
}

std::vector<ecs::Entity> PhysicsWorld::overlap(const Collider& shape, glm::vec2 at, const QueryFilter& filter) const {
    const JPH::RefConst<JPH::Shape> joltShape = detail::makeShape(shape, _impl->unitsPerMeter);
    const JPH::RMat44 transform =
        JPH::RMat44::sTranslation(detail::toJolt2D(at / _impl->unitsPerMeter) + joltShape->GetCenterOfMass());
    const detail::MaskLayerFilter layerFilter{filter.mask, false};
    const detail::QueryBodyFilter bodyFilter{_impl->ignoredBody(filter), filter.includeSensors};
    JPH::AllHitCollisionCollector<JPH::CollideShapeCollector> collector;
    _impl->system.GetNarrowPhaseQuery().CollideShape(joltShape.GetPtr(), JPH::Vec3::sOne(), transform,
                                                     JPH::CollideShapeSettings{}, JPH::RVec3::sZero(), collector, {},
                                                     layerFilter, bodyFilter, _impl->partFilter(filter));
    std::vector<ecs::Entity> entities;
    for (const JPH::CollideShapeResult& result : collector.mHits) {
        const std::optional<Impl::Touched> touched = _impl->touchedBy(result.mBodyID2, result.mSubShapeID2);
        if (touched && std::ranges::find(entities, touched->entity) == entities.end()) {
            entities.push_back(touched->entity);
        }
    }
    return entities;
}

std::vector<PhysicsWorld::BodyVelocity> PhysicsWorld::collectChangedVelocities() {
    JPH::BodyIDVector active;
    _impl->system.GetActiveBodies(JPH::EBodyType::RigidBody, active);
    std::vector<BodyVelocity> velocities;
    velocities.reserve(active.size());
    const JPH::BodyLockInterface& locks = _impl->system.GetBodyLockInterface();
    for (const JPH::BodyID id : active) {
        const JPH::BodyLockRead lock{locks, id};
        if (!lock.Succeeded() || !lock.GetBody().IsDynamic()) {
            continue;
        }
        const JPH::Body& body = lock.GetBody();
        const auto found = _impl->bodies.find(body.GetUserData());
        if (found == _impl->bodies.end() || found->second.spatial) {
            continue;
        }
        const Velocity velocity =
            fromJoltVelocity(body.GetLinearVelocity(), body.GetAngularVelocity(), _impl->unitsPerMeter);
        if (found->second.lastVelocity == velocity) {
            continue;
        }
        found->second.lastVelocity = velocity;
        velocities.push_back(BodyVelocity{.entity = detail::entityFromBits(found->first), .velocity = velocity});
    }
    return velocities;
}

}  // namespace aylo::plugins::physics
