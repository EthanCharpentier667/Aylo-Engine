/*
** EPITECH PROJECT, 2026
** aylo
** File description:
** CompoundBodies
*/

#include "plugins/physics/detail/CompoundBodies.hpp"

#include <Jolt/Jolt.h>  // IWYU pragma: keep
#include <Jolt/Core/Core.h>
#include <Jolt/Core/Reference.h>
#include <Jolt/Physics/Body/Body.h>
#include <Jolt/Physics/Body/BodyID.h>
#include <Jolt/Physics/Body/MassProperties.h>
#include <Jolt/Physics/Collision/ObjectLayer.h>
#include <Jolt/Physics/Collision/Shape/CompoundShape.h>
#include <Jolt/Physics/Collision/Shape/DecoratedShape.h>
#include <Jolt/Physics/Collision/Shape/OffsetCenterOfMassShape.h>
#include <Jolt/Physics/Collision/Shape/Shape.h>
#include <Jolt/Physics/Collision/Shape/StaticCompoundShape.h>
#include <Jolt/Physics/Collision/Shape/SubShapeID.h>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <format>
#include <span>
#include <utility>
#include <vector>

#include "plugins/physics/detail/Layers.hpp"
#include "plugins/physics/exceptions/PhysicsExceptions.hpp"

namespace aylo::plugins::physics::detail {
namespace {
/// @return The shape Jolt built.
/// @throws exceptions::PhysicsException When it refused.
JPH::RefConst<JPH::Shape> unwrap(const JPH::Shape::ShapeResult& result) {
    if (result.HasError()) {
        throw exceptions::PhysicsException{
            std::format("The colliders of an entity and its children do not make a body: {}", result.GetError())};
    }
    return result.Get();
}

/// @return The shape of the parts @p isWanted accepts, their index in @p parts as user data.
template <typename Predicate>
JPH::RefConst<JPH::Shape> combine(std::span<const CompoundPart> parts, Predicate isWanted) {
    JPH::StaticCompoundShapeSettings settings;
    JPH::uint32 index = 0;
    for (const CompoundPart& part : parts) {
        if (isWanted(part)) {
            settings.AddShape(part.position, part.rotation, part.shape.GetPtr(), index);
        }
        ++index;
    }
    return unwrap(settings.Create());
}

/// @return Whether some of the parts are sensors and others are not.
bool isMixed(std::span<const CompoundPart> parts) {
    const auto isSensor = [](const CompoundPart& part) { return part.sensor; };
    return std::ranges::any_of(parts, isSensor) && !std::ranges::all_of(parts, isSensor);
}

/// @return The compound inside a body's shape; null for a body with one collider.
const JPH::CompoundShape* compoundOf(const JPH::Shape& root) noexcept {
    const JPH::Shape* shape = &root;
    if (shape->GetSubType() == JPH::EShapeSubType::OffsetCenterOfMass) {
        shape = static_cast<const JPH::DecoratedShape*>(shape)->GetInnerShape();  // NOLINT: the sub type says so.
    }
    return shape->GetSubType() == JPH::EShapeSubType::StaticCompound
               ? static_cast<const JPH::CompoundShape*>(shape)  // NOLINT: the sub type says so.
               : nullptr;
}
}  // namespace

JPH::RefConst<JPH::Shape> makeCompound(std::span<const CompoundPart> parts) {
    JPH::RefConst<JPH::Shape> all = combine(parts, [](const CompoundPart& /*part*/) { return true; });
    if (!isMixed(parts)) {
        return all;
    }
    const JPH::RefConst<JPH::Shape> solid = combine(parts, [](const CompoundPart& part) { return !part.sensor; });
    return unwrap(
        JPH::OffsetCenterOfMassShapeSettings{solid->GetCenterOfMass() - all->GetCenterOfMass(), all.GetPtr()}.Create());
}

JPH::MassProperties massOf(std::span<const CompoundPart> parts, float mass) {
    const bool mixed = isMixed(parts);
    const JPH::RefConst<JPH::Shape> solid =
        combine(parts, [mixed](const CompoundPart& part) { return !mixed || !part.sensor; });
    JPH::MassProperties properties = solid->GetMassProperties();
    properties.ScaleToMass(mass);
    return properties;
}

JPH::ObjectLayer layerOf(std::span<const CompoundPart> parts) {
    std::uint32_t categories = 0;
    std::uint32_t mask = 0;
    for (const CompoundPart& part : parts) {
        categories |= layers::categoriesOf(part.layer);
        mask |= layers::maskOf(part.layer);
    }
    const JPH::ObjectLayer own = parts.front().layer;
    return layers::encode(categories, mask, layers::isStatic(own), layers::isSpatial(own));
}

void CompoundBodies::add(JPH::BodyID body, std::vector<CompoundPart> parts) {
    for (const CompoundPart& part : std::span{parts}.subspan(1)) {
        _owners.insert_or_assign(part.entity, parts.front().entity);
    }
    _bodies.insert_or_assign(body, std::move(parts));
}

void CompoundBodies::remove(JPH::BodyID body) {
    const auto found = _bodies.find(body);
    if (found == _bodies.end()) {
        return;
    }
    const std::uint64_t entity = found->second.front().entity;
    for (const CompoundPart& part : found->second) {
        // A part that already moved to another body keeps that one.
        if (const auto owner = _owners.find(part.entity); owner != _owners.end() && owner->second == entity) {
            _owners.erase(owner);
        }
    }
    _bodies.erase(found);
}

std::vector<CompoundPart>* CompoundBodies::find(JPH::BodyID body) {
    const auto found = _bodies.find(body);
    return found == _bodies.end() ? nullptr : &found->second;
}

std::uint64_t CompoundBodies::bodyEntityOf(std::uint64_t entity) const {
    const auto found = _owners.find(entity);
    return found == _owners.end() ? 0 : found->second;
}

bool CompoundBodies::isGroup(const JPH::Shape& shape) noexcept { return compoundOf(shape) != nullptr; }

bool CompoundBodies::isCompound(const JPH::Body& body) noexcept { return isGroup(*body.GetShape()); }

ContactSide CompoundBodies::sideOf(const JPH::Body& body, const JPH::SubShapeID& id) const {
    if (const JPH::CompoundShape* const compound = compoundOf(*body.GetShape())) {
        const auto found = _bodies.find(body.GetID());
        JPH::SubShapeID remainder;
        const JPH::uint32 index = compound->GetSubShapeIndexFromID(id, remainder);
        if (found != _bodies.end() && compound->IsSubShapeIDValid(id)) {
            const CompoundPart& part = found->second.at(compound->GetSubShape(index).mUserData);
            return ContactSide{.entity = part.entity,
                               .body = body.GetUserData(),
                               .layer = part.layer,
                               .sensor = part.sensor,
                               .friction = part.friction,
                               .restitution = part.restitution};
        }
    }
    return ContactSide{.entity = body.GetUserData(),
                       .body = body.GetUserData(),
                       .layer = body.GetObjectLayer(),
                       .sensor = body.IsSensor(),
                       .friction = body.GetFriction(),
                       .restitution = body.GetRestitution()};
}

bool PartPairFilter::ShouldCollide(const JPH::Body& first, const JPH::Shape* firstShape, const JPH::SubShapeID& firstId,
                                   const JPH::Body& second, const JPH::Shape* secondShape,
                                   const JPH::SubShapeID& secondId) const {
    if (!CompoundBodies::isCompound(first) && !CompoundBodies::isCompound(second)) {
        return true;  // Their layers were enough.
    }
    // Jolt asks at each level of the shapes: at the top one, the part is not chosen yet.
    if (CompoundBodies::isGroup(*firstShape) || CompoundBodies::isGroup(*secondShape)) {
        return true;
    }
    const ContactSide left = _bodies.sideOf(first, firstId);
    const ContactSide right = _bodies.sideOf(second, secondId);
    return layers::canCollide(left.layer, right.layer) &&
           (first.IsDynamic() || second.IsDynamic() || left.sensor || right.sensor);
}

}  // namespace aylo::plugins::physics::detail
