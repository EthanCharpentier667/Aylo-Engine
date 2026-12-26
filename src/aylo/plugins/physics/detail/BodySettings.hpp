/*
** EPITECH PROJECT, 2026
** aylo
** File description:
** BodySettings
*/

#pragma once

#include <Jolt/Jolt.h>  // IWYU pragma: keep
#include <Jolt/Core/Reference.h>
#include <Jolt/Math/MathTypes.h>
#include <Jolt/Math/Real.h>
#include <Jolt/Physics/Body/BodyCreationSettings.h>
#include <Jolt/Physics/Collision/Shape/Shape.h>

#include <cstdint>
#include <span>

#include "plugins/physics/Collider.hpp"
#include "plugins/physics/Collider3D.hpp"
#include "plugins/physics/Export.hpp"
#include "plugins/physics/RigidBody.hpp"
#include "plugins/physics/detail/CompoundBodies.hpp"
#include "plugins/transform/Transform.hpp"

namespace aylo::plugins::physics::detail {

/// @brief Builds a collider's Jolt shape: a box, a sphere (a circle in the XY plane) or a capsule along Y, moved by its
/// offset. Distances are divided by unitsPerMeter, and the offset's Y is flipped.
/// @throws exceptions::PhysicsException When the shape's size, radius or half height is not positive.
[[nodiscard]] AYLO_PLUGIN_PHYSICS_API JPH::RefConst<JPH::Shape> makeShape(const Collider& collider,
                                                                          float unitsPerMeter);

/// @brief Builds a 3D collider's Jolt shape: a box, a sphere or a capsule along Y, moved by its offset. In metres.
/// @param geometry The shape of a mesh or a height field (GeometryShapes); null for the others.
/// @throws exceptions::PhysicsException When the shape's size, radius or half height is not positive, or it is a mesh
/// or a height field without its geometry, as in a scene query.
[[nodiscard]] AYLO_PLUGIN_PHYSICS_API JPH::RefConst<JPH::Shape> makeShape3D(
    const Collider3D& collider, const JPH::RefConst<JPH::Shape>& geometry = nullptr);

/// @brief Builds a collider of an entity's 2D body: the entity's own, or a child's.
/// @param isStatic Whether the body never moves.
/// @param entity Entity::getBits() of the collider's entity.
/// @param pose Where it is relative to the body, in world units, Y down.
/// @throws exceptions::PhysicsException When the shape is invalid, or the collider's layer or mask does not fit
/// (layers::isValid()).
[[nodiscard]] AYLO_PLUGIN_PHYSICS_API CompoundPart makePart(const Collider& collider, float unitsPerMeter,
                                                            bool isStatic, std::uint64_t entity,
                                                            const transform::Transform2D& pose);
/// @brief Builds a collider of an entity's 3D body, as makePart().
/// @param pose Where it is relative to the body, in metres, Y up.
/// @param geometry The shape of a mesh or a height field (GeometryShapes); null for the others.
/// @throws exceptions::PhysicsException As makePart(), and makeShape3D().
[[nodiscard]] AYLO_PLUGIN_PHYSICS_API CompoundPart makePart3D(const Collider3D& collider, bool isStatic,
                                                              std::uint64_t entity, const transform::Transform3D& pose,
                                                              const JPH::RefConst<JPH::Shape>& geometry = nullptr);

/// @brief Builds the creation settings of a body: locked to the XY plane for a 2D one, free along every axis for a 3D
/// one (the layer of its parts says which).
/// @param parts Its colliders, the entity's own first, which gives the body its user data.
/// @param body How it moves, or nullptr for a static body.
/// @param position Where it is, in Jolt's metres and axes.
/// @param rotation How it is turned, in Jolt's axes.
/// @throws exceptions::PhysicsException When a dynamic body's mass is not positive, or one of its colliders is a mesh
/// or a height field.
[[nodiscard]] AYLO_PLUGIN_PHYSICS_API JPH::BodyCreationSettings makeBodySettings(std::span<const CompoundPart> parts,
                                                                                 const RigidBody* body,
                                                                                 JPH::RVec3Arg position,
                                                                                 JPH::QuatArg rotation);

}  // namespace aylo::plugins::physics::detail
