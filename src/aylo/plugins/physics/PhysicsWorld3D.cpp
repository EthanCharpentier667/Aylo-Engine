/*
** EPITECH PROJECT, 2026
** aylo
** File description:
** PhysicsWorld3D
*/

#include <Jolt/Jolt.h>  // IWYU pragma: keep
#include <Jolt/Core/Reference.h>
#include <Jolt/Math/MathTypes.h>
#include <Jolt/Math/Quat.h>
#include <Jolt/Math/Real.h>
#include <Jolt/Math/Vec3.h>
#include <Jolt/Physics/Body/Body.h>
#include <Jolt/Physics/Body/BodyCreationSettings.h>
#include <Jolt/Physics/Body/BodyID.h>
#include <Jolt/Physics/Body/BodyInterface.h>
#include <Jolt/Physics/Body/BodyLock.h>
#include <Jolt/Physics/Body/BodyManager.h>
#include <Jolt/Physics/Body/BodyType.h>
#include <Jolt/Physics/Body/MotionType.h>
#include <Jolt/Physics/Collision/CastResult.h>
#include <Jolt/Physics/Collision/CollideShape.h>
#include <Jolt/Physics/Collision/CollisionCollectorImpl.h>
#include <Jolt/Physics/Collision/NarrowPhaseQuery.h>
#include <Jolt/Physics/Collision/RayCast.h>
#include <Jolt/Physics/Collision/Shape/Shape.h>
#include <Jolt/Physics/Collision/ShapeCast.h>
#include <Jolt/Physics/EActivation.h>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <glm/ext/vector_float3.hpp>
#include <glm/ext/vector_float4.hpp>
#include <glm/geometric.hpp>
#include <optional>
#include <span>
#include <string_view>
#include <utility>
#include <vector>

#include "aylo/ecs/entity/Entity.hpp"
#include "plugins/physics/Collider3D.hpp"
#include "plugins/physics/ColliderAssets.hpp"
#include "plugins/physics/ColliderPart.hpp"
#include "plugins/physics/PhysicsHandle.hpp"
#include "plugins/physics/PhysicsWorld.hpp"
#include "plugins/physics/QueryFilter.hpp"
#include "plugins/physics/RigidBody.hpp"
#include "plugins/physics/Velocity3D.hpp"
#include "plugins/physics/detail/BodySettings.hpp"
#include "plugins/physics/detail/CompoundBodies.hpp"
#include "plugins/physics/detail/GeometryShapes.hpp"
#include "plugins/physics/detail/JoltMath.hpp"
#include "plugins/physics/detail/QueryFilters.hpp"
#include "plugins/physics/detail/WorldImpl.hpp"
#include "plugins/transform/Transform.hpp"

namespace aylo::plugins::physics {

namespace {
/// @return A 3D body's velocity.
Velocity3D fromJoltVelocity3D(JPH::Vec3Arg linear, JPH::Vec3Arg angular) noexcept {
    return Velocity3D{.linear = detail::fromJolt(linear), .angular = detail::fromJolt(angular)};
}

/// @return The ray of a 3D query; nothing when its direction has no length or it has no reach.
std::optional<JPH::RRayCast> rayOf(const glm::vec3& origin, const glm::vec3& direction, float maxDistance) noexcept {
    const float length = glm::length(direction);
    if (!(length > 0.0F) || !(maxDistance > 0.0F)) {
        return std::nullopt;
    }
    return JPH::RRayCast{detail::toJolt(origin), detail::toJolt(direction * (maxDistance / length))};
}

/// @return The rotation of a 3D query: @p rotation normalized, the identity when it has no length.
JPH::Quat rotationOf(const glm::vec4& rotation) noexcept {
    const float length = glm::length(rotation);
    if (!(length > 0.0F) || !std::isfinite(length)) {
        return JPH::Quat::sIdentity();
    }
    const glm::vec4 unit = rotation / length;
    return JPH::Quat{unit.x, unit.y, unit.z, unit.w};
}

/// @return Where a 3D query's shape is: at @p position, turned by @p rotation.
JPH::RMat44 placementOf(const glm::vec3& position, const glm::vec4& rotation) noexcept {
    return JPH::RMat44::sRotationTranslation(rotationOf(rotation), detail::toJolt(position));
}
}  // namespace

glm::vec3 PhysicsWorld::getGravity3D() const noexcept { return _impl->gravity3D; }

void PhysicsWorld::setGravity3D(const glm::vec3& gravity) noexcept { _impl->gravity3D = gravity; }

PhysicsHandle PhysicsWorld::createBody3D(ecs::Entity entity, const Collider3D& collider, const RigidBody* body,
                                         const transform::Transform3D& at, const ColliderAssets::Entry* geometry,
                                         std::span<const ColliderPart3D> parts) {
    const bool isStatic = body == nullptr || body->type == BodyType::kStatic;
    const auto partOf = [this, isStatic](ecs::Entity owner, const Collider3D& shape, const transform::Transform3D& pose,
                                         const ColliderAssets::Entry* asset) {
        const JPH::RefConst<JPH::Shape> triangles =
            detail::isGeometry(shape.shape) ? _impl->geometry.shapeOf(shape, asset) : nullptr;
        return detail::makePart3D(shape, isStatic, owner.getBits(), pose, triangles);
    };
    std::vector<detail::CompoundPart> colliders;
    colliders.reserve(parts.size() + 1);
    colliders.push_back(partOf(entity, collider, transform::Transform3D{}, geometry));
    for (const ColliderPart3D& part : parts) {
        colliders.push_back(partOf(part.entity, part.collider, part.pose, part.geometry));
    }
    const JPH::BodyCreationSettings settings =
        detail::makeBodySettings(colliders, body, detail::toJolt(at.position), detail::toJoltRotation3D(at.rotation));
    const JPH::BodyID id = _impl->replaceBody(settings, std::move(colliders), /*spatial=*/true);
    Impl::BodyEntry entry{
        .body = id,
        .hasRigidBody = body != nullptr,
        .spatial = true,
        .gravityScale = body != nullptr ? body->gravityScale : 1.0F,
        .seenPass = _impl->pass,
        .parts3D = {parts.begin(), parts.end()},
    };
    entry.remember3D(at.position, at.rotation);
    _impl->bodies.insert_or_assign(entity.getBits(), std::move(entry));
    return PhysicsHandle{.body = id.GetIndexAndSequenceNumber()};
}

bool PhysicsWorld::syncParts3D(ecs::Entity entity, std::span<const ColliderPart3D> parts) {
    const auto found = _impl->find(entity, /*spatial=*/true);
    if (found == _impl->bodies.end()) {
        return false;
    }
    std::vector<ColliderPart3D>& known = found->second.parts3D;
    if (!std::ranges::equal(known, parts, [](const ColliderPart3D& left, const ColliderPart3D& right) {
            return left.entity == right.entity && left.collider == right.collider;
        })) {
        return false;
    }
    bool moved = false;
    std::size_t index = 0;
    for (const ColliderPart3D& wanted : parts) {
        transform::Transform3D& pose = known.at(index++).pose;
        if (pose.position == wanted.pose.position && pose.rotation == wanted.pose.rotation) {
            continue;
        }
        moved = true;
        pose = wanted.pose;
        // The body's own collider is the first of its parts.
        detail::CompoundPart& part = _impl->compounds.find(found->second.body)->at(index);
        part.position = detail::toJolt(pose.position);
        part.rotation = detail::toJoltRotation3D(pose.rotation);
    }
    if (moved) {
        _impl->refreshCompound(found->second.body);
    }
    return true;
}

bool PhysicsWorld::refuseBody3D(ecs::Entity entity, std::string_view reason) {
    static_cast<void>(destroyBody(entity));
    Impl::Refusal& refusal = _impl->refused[entity.getBits()];
    refusal.seenPass = _impl->pass;
    if (refusal.reason == reason) {
        return false;
    }
    refusal.reason = reason;
    return true;
}

bool PhysicsWorld::touchBody3D(ecs::Entity entity, bool hasRigidBody) noexcept {
    const auto found = _impl->find(entity, /*spatial=*/true);
    if (found == _impl->bodies.end() || found->second.hasRigidBody != hasRigidBody) {
        return false;
    }
    found->second.seenPass = _impl->pass;
    return true;
}

std::optional<PhysicsWorld::BodyPose3D> PhysicsWorld::getBodyPose3D(ecs::Entity entity) const {
    const auto found = _impl->find(entity, /*spatial=*/true);
    if (found == _impl->bodies.end()) {
        return std::nullopt;
    }
    const JPH::BodyInterface& bodyInterface = _impl->system.GetBodyInterface();
    return BodyPose3D{.entity = entity,
                      .position = detail::fromJolt(bodyInterface.GetPosition(found->second.body)),
                      .rotation = detail::fromJoltRotation3D(bodyInterface.GetRotation(found->second.body))};
}

std::optional<Velocity3D> PhysicsWorld::getBodyVelocity3D(ecs::Entity entity) const {
    const auto found = _impl->find(entity, /*spatial=*/true);
    if (found == _impl->bodies.end()) {
        return std::nullopt;
    }
    const JPH::BodyInterface& bodyInterface = _impl->system.GetBodyInterface();
    return fromJoltVelocity3D(bodyInterface.GetLinearVelocity(found->second.body),
                              bodyInterface.GetAngularVelocity(found->second.body));
}

bool PhysicsWorld::isOutOfSync3D(ecs::Entity entity, const transform::Transform3D& transform) const {
    const auto found = _impl->find(entity, /*spatial=*/true);
    return found != _impl->bodies.end() && !found->second.isAt3D(transform.position, transform.rotation);
}

bool PhysicsWorld::isVelocityOutOfSync3D(ecs::Entity entity, const Velocity3D& velocity) const {
    const auto found = _impl->find(entity, /*spatial=*/true);
    return found != _impl->bodies.end() &&
           _impl->system.GetBodyInterface().GetMotionType(found->second.body) != JPH::EMotionType::Static &&
           found->second.lastVelocity3D != velocity;
}

void PhysicsWorld::moveKinematic3D(ecs::Entity entity, const transform::Transform3D& transform, float deltaSeconds) {
    const auto found = _impl->find(entity, /*spatial=*/true);
    if (found == _impl->bodies.end()) {
        return;
    }
    JPH::BodyInterface& bodyInterface = _impl->system.GetBodyInterface();
    if (bodyInterface.GetMotionType(found->second.body) != JPH::EMotionType::Kinematic) {
        return;
    }
    bodyInterface.MoveKinematic(found->second.body, detail::toJolt(transform.position),
                                detail::toJoltRotation3D(transform.rotation), deltaSeconds);
    found->second.remember3D(transform.position, transform.rotation);
    found->second.lastVelocity3D.reset();
    found->second.kinematicMoveStep = _impl->steps + 1;
}

void PhysicsWorld::teleport3D(ecs::Entity entity, const transform::Transform3D& transform) {
    const auto found = _impl->find(entity, /*spatial=*/true);
    if (found == _impl->bodies.end()) {
        return;
    }
    _impl->system.GetBodyInterface().SetPositionAndRotation(found->second.body, detail::toJolt(transform.position),
                                                            detail::toJoltRotation3D(transform.rotation),
                                                            JPH::EActivation::Activate);
    found->second.remember3D(transform.position, transform.rotation);
}

void PhysicsWorld::setVelocity3D(ecs::Entity entity, const Velocity3D& velocity) {
    const auto found = _impl->find(entity, /*spatial=*/true);
    if (found == _impl->bodies.end()) {
        return;
    }
    JPH::BodyInterface& bodyInterface = _impl->system.GetBodyInterface();
    if (bodyInterface.GetMotionType(found->second.body) == JPH::EMotionType::Static) {
        return;
    }
    bodyInterface.SetLinearAndAngularVelocity(found->second.body, detail::toJolt(velocity.linear),
                                              detail::toJolt(velocity.angular));
    found->second.lastVelocity3D = velocity;
}

void PhysicsWorld::applyForce3D(ecs::Entity entity, const glm::vec3& force) {
    _impl->queue(entity, Impl::PushKind::kForce, detail::toJolt(force), /*spatial=*/true);
}

void PhysicsWorld::applyImpulse3D(ecs::Entity entity, const glm::vec3& impulse) {
    _impl->queue(entity, Impl::PushKind::kImpulse, detail::toJolt(impulse), /*spatial=*/true);
}

void PhysicsWorld::applyTorque3D(ecs::Entity entity, const glm::vec3& torque) {
    _impl->queue(entity, Impl::PushKind::kTorque, detail::toJolt(torque), /*spatial=*/true);
}

std::vector<PhysicsWorld::BodyPose3D> PhysicsWorld::collectMovedBodies3D() {
    JPH::BodyIDVector active;
    _impl->system.GetActiveBodies(JPH::EBodyType::RigidBody, active);
    std::vector<BodyPose3D> poses;
    const JPH::BodyLockInterface& locks = _impl->system.GetBodyLockInterface();
    for (const JPH::BodyID id : active) {
        const JPH::BodyLockRead lock{locks, id};
        if (!lock.Succeeded() || lock.GetBody().IsStatic()) {
            continue;
        }
        const JPH::Body& body = lock.GetBody();
        const auto found = _impl->bodies.find(body.GetUserData());
        if (found == _impl->bodies.end() || !found->second.spatial ||
            (body.IsKinematic() && found->second.kinematicMoveStep == _impl->steps)) {
            continue;
        }
        const glm::vec3 position = detail::fromJolt(body.GetPosition());
        const glm::vec4 rotation = detail::fromJoltRotation3D(body.GetRotation());
        if (found->second.isAt3D(position, rotation)) {
            continue;
        }
        found->second.remember3D(position, rotation);
        poses.push_back(
            BodyPose3D{.entity = detail::entityFromBits(found->first), .position = position, .rotation = rotation});
    }
    return poses;
}

std::vector<PhysicsWorld::BodyVelocity3D> PhysicsWorld::collectChangedVelocities3D() {
    JPH::BodyIDVector active;
    _impl->system.GetActiveBodies(JPH::EBodyType::RigidBody, active);
    std::vector<BodyVelocity3D> velocities;
    const JPH::BodyLockInterface& locks = _impl->system.GetBodyLockInterface();
    for (const JPH::BodyID id : active) {
        const JPH::BodyLockRead lock{locks, id};
        if (!lock.Succeeded() || !lock.GetBody().IsDynamic()) {
            continue;
        }
        const JPH::Body& body = lock.GetBody();
        const auto found = _impl->bodies.find(body.GetUserData());
        if (found == _impl->bodies.end() || !found->second.spatial) {
            continue;
        }
        const Velocity3D velocity = fromJoltVelocity3D(body.GetLinearVelocity(), body.GetAngularVelocity());
        if (found->second.lastVelocity3D == velocity) {
            continue;
        }
        found->second.lastVelocity3D = velocity;
        velocities.push_back(BodyVelocity3D{.entity = detail::entityFromBits(found->first), .velocity = velocity});
    }
    return velocities;
}

namespace {
/// @return What @p ray hit; nothing if the body went away.
template <typename Impl>
std::optional<PhysicsWorld::RayHit3D> hitOf(const Impl& world, const JPH::RRayCast& ray,
                                            const JPH::RayCastResult& result, float maxDistance) {
    const JPH::RVec3 point = ray.GetPointOnRay(result.mFraction);
    const auto touched = world.touchedBy(result.mBodyID, result.mSubShapeID2, &point);
    if (!touched) {
        return std::nullopt;
    }
    return PhysicsWorld::RayHit3D{.entity = touched->entity,
                                  .point = detail::fromJolt(point),
                                  .normal = detail::fromJolt(touched->normal),
                                  .distance = result.mFraction * maxDistance,
                                  .body = touched->body};
}
}  // namespace

std::optional<PhysicsWorld::RayHit3D> PhysicsWorld::raycast3D(const glm::vec3& origin, const glm::vec3& direction,
                                                              float maxDistance, const QueryFilter& filter) const {
    const std::optional<JPH::RRayCast> ray = rayOf(origin, direction, maxDistance);
    if (!ray) {
        return std::nullopt;
    }
    JPH::ClosestHitCollisionCollector<JPH::CastRayCollector> collector;
    _impl->castRay(*ray, filter, /*spatial=*/true, collector);
    return collector.HadHit() ? hitOf(*_impl, *ray, collector.mHit, maxDistance) : std::nullopt;
}

std::vector<PhysicsWorld::RayHit3D> PhysicsWorld::raycastAll3D(const glm::vec3& origin, const glm::vec3& direction,
                                                               float maxDistance, const QueryFilter& filter) const {
    const std::optional<JPH::RRayCast> ray = rayOf(origin, direction, maxDistance);
    if (!ray) {
        return {};
    }
    JPH::AllHitCollisionCollector<JPH::CastRayCollector> collector;
    _impl->castRay(*ray, filter, /*spatial=*/true, collector);
    collector.Sort();
    std::vector<RayHit3D> hits;
    for (const JPH::RayCastResult& result : collector.mHits) {
        const std::optional<RayHit3D> hit = hitOf(*_impl, *ray, result, maxDistance);
        if (hit && std::ranges::find(hits, hit->entity, &RayHit3D::entity) == hits.end()) {
            hits.push_back(*hit);
        }
    }
    return hits;
}

std::optional<PhysicsWorld::RayHit3D> PhysicsWorld::shapeCast3D(const Collider3D& shape, const glm::vec3& from,
                                                                const glm::vec4& rotation, const glm::vec3& direction,
                                                                float maxDistance, const QueryFilter& filter) const {
    const float length = glm::length(direction);
    if (!(length > 0.0F) || !(maxDistance > 0.0F)) {
        return std::nullopt;
    }
    const JPH::RefConst<JPH::Shape> joltShape = detail::makeShape3D(shape);
    const JPH::RShapeCast cast =
        JPH::RShapeCast::sFromWorldTransform(joltShape.GetPtr(), JPH::Vec3::sOne(), placementOf(from, rotation),
                                             detail::toJolt(direction * (maxDistance / length)));
    const detail::MaskLayerFilter layerFilter{filter.mask, /*spatial=*/true};
    const detail::QueryBodyFilter bodyFilter{_impl->ignoredBody(filter), filter.includeSensors};
    JPH::ClosestHitCollisionCollector<JPH::CastShapeCollector> collector;
    _impl->system.GetNarrowPhaseQuery().CastShape(cast, JPH::ShapeCastSettings{}, JPH::RVec3::sZero(), collector, {},
                                                  layerFilter, bodyFilter, _impl->partFilter(filter));
    if (!collector.HadHit()) {
        return std::nullopt;
    }
    const JPH::ShapeCastResult& result = collector.mHit;
    const std::optional<Impl::Touched> touched = _impl->touchedBy(result.mBodyID2, result.mSubShapeID2);
    if (!touched) {
        return std::nullopt;
    }
    const JPH::Vec3 normal =
        result.mPenetrationAxis.IsNearZero() ? JPH::Vec3::sZero() : -result.mPenetrationAxis.Normalized();
    return RayHit3D{.entity = touched->entity,
                    .point = detail::fromJolt(JPH::Vec3{result.mContactPointOn2}),
                    .normal = detail::fromJolt(normal),
                    .distance = result.mFraction * maxDistance,
                    .body = touched->body};
}

std::vector<ecs::Entity> PhysicsWorld::overlap3D(const Collider3D& shape, const glm::vec3& at,
                                                 const glm::vec4& rotation, const QueryFilter& filter) const {
    const JPH::RefConst<JPH::Shape> joltShape = detail::makeShape3D(shape);
    // CollideShape places the shape by its centre of mass.
    const JPH::RMat44 transform = placementOf(at, rotation).PreTranslated(joltShape->GetCenterOfMass());
    const detail::MaskLayerFilter layerFilter{filter.mask, /*spatial=*/true};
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

}  // namespace aylo::plugins::physics
