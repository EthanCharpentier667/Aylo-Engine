/*
** EPITECH PROJECT, 2026
** aylo
** File description:
** CompoundBodies
*/

#pragma once

#include <Jolt/Jolt.h>  // IWYU pragma: keep
#include <Jolt/Core/Reference.h>
#include <Jolt/Math/Quat.h>
#include <Jolt/Math/Vec3.h>
#include <Jolt/Physics/Body/Body.h>
#include <Jolt/Physics/Body/BodyID.h>
#include <Jolt/Physics/Body/MassProperties.h>
#include <Jolt/Physics/Collision/ObjectLayer.h>
#include <Jolt/Physics/Collision/Shape/Shape.h>
#include <Jolt/Physics/Collision/Shape/SubShapeID.h>
#include <Jolt/Physics/Collision/ShapeFilter.h>
#include <Jolt/Physics/Collision/SimShapeFilter.h>

#include <cstdint>
#include <span>
#include <unordered_map>
#include <vector>

#include "plugins/physics/Export.hpp"

namespace aylo::plugins::physics::detail {

/// @brief One collider of a body made of several: the body's own, or a child's.
struct CompoundPart {
    std::uint64_t entity = 0;                     ///< Entity::getBits() of the collider's entity.
    JPH::RefConst<JPH::Shape> shape;              ///< Its shape, its offset included.
    JPH::Vec3 position = JPH::Vec3::sZero();      ///< Where it is relative to the body, in metres.
    JPH::Quat rotation = JPH::Quat::sIdentity();  ///< How it is turned relative to the body.
    JPH::ObjectLayer layer = 0;                   ///< Its categories and its mask (detail::layers).
    bool sensor = false;                          ///< Whether it detects overlaps without colliding.
    float friction = 0.0F;                        ///< Collider::friction.
    float restitution = 0.0F;                     ///< Collider::restitution.
};

/// @brief What one side of a contact is: a whole body, or the part of it that touches.
struct ContactSide {
    std::uint64_t entity = 0;    ///< Entity::getBits() of the collider's entity.
    std::uint64_t body = 0;      ///< Entity::getBits() of the body's entity; the same for a body with one collider.
    JPH::ObjectLayer layer = 0;  ///< The collider's categories and mask.
    bool sensor = false;         ///< Whether the collider is a sensor.
    float friction = 0.0F;       ///< The collider's friction.
    float restitution = 0.0F;    ///< The collider's restitution.
};

/// @return One shape made of @p parts. The weightless sensors do not move its centre of mass, unless they are all
/// sensors.
/// @throws exceptions::PhysicsException When Jolt refused it.
[[nodiscard]] JPH::RefConst<JPH::Shape> makeCompound(std::span<const CompoundPart> parts);

/// @return How a dynamic body made of @p parts resists turning, for a total mass of @p mass: its sensors weigh nothing.
[[nodiscard]] JPH::MassProperties massOf(std::span<const CompoundPart> parts, float mass);

/// @return The layer of a body made of @p parts: every category and mask of theirs, so the pairs one part accepts reach
/// the filters below, which decide by part.
[[nodiscard]] JPH::ObjectLayer layerOf(std::span<const CompoundPart> parts);

/// @brief The bodies of a world made of several colliders, and what their parts are.
class AYLO_PLUGIN_PHYSICS_API CompoundBodies {
  public:
    /// @brief Records a body made of @p parts, its own collider first.
    void add(JPH::BodyID body, std::vector<CompoundPart> parts);
    /// @brief Forgets a body, if it was one.
    void remove(JPH::BodyID body);
    /// @return The parts of a body; null for a body with one collider.
    [[nodiscard]] std::vector<CompoundPart>* find(JPH::BodyID body);

    /// @return The bits of the entity whose body @p entity is a part of; 0 for an entity that is not a child's part.
    [[nodiscard]] std::uint64_t bodyEntityOf(std::uint64_t entity) const;

    /// @return The collider of @p body the sub-shape @p id is in.
    [[nodiscard]] ContactSide sideOf(const JPH::Body& body, const JPH::SubShapeID& id) const;
    /// @return Whether @p body has several colliders.
    [[nodiscard]] static bool isCompound(const JPH::Body& body) noexcept;
    /// @return Whether @p shape, the root of a body or one of its descendants, still holds several colliders: which of
    /// them is met is not known yet.
    [[nodiscard]] static bool isGroup(const JPH::Shape& shape) noexcept;

  private:
    std::unordered_map<JPH::BodyID, std::vector<CompoundPart>> _bodies;  ///< The parts, by body.
    std::unordered_map<std::uint64_t, std::uint64_t> _owners;            ///< The body's entity, by child part's entity.
};

/// @brief Decides, during a step, whether two colliders meet: by the categories and masks of the parts, not of their
/// bodies. Two bodies that are both static or kinematic only meet through a sensor.
class AYLO_PLUGIN_PHYSICS_API PartPairFilter final : public JPH::SimShapeFilter {
  public:
    explicit PartPairFilter(const CompoundBodies& bodies) : _bodies{bodies} {}
    ~PartPairFilter() override = default;
    PartPairFilter(const PartPairFilter& other) = delete;
    PartPairFilter& operator=(const PartPairFilter& other) = delete;
    PartPairFilter(PartPairFilter&& other) noexcept = delete;
    PartPairFilter& operator=(PartPairFilter&& other) noexcept = delete;

    [[nodiscard]] bool ShouldCollide(const JPH::Body& first, const JPH::Shape* firstShape,
                                     const JPH::SubShapeID& firstId, const JPH::Body& second,
                                     const JPH::Shape* secondShape, const JPH::SubShapeID& secondId) const override;

  private:
    const CompoundBodies& _bodies;  ///< The world's.
};

}  // namespace aylo::plugins::physics::detail
