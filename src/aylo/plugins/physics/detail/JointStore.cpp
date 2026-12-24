/*
** EPITECH PROJECT, 2026
** aylo
** File description:
** JointStore
*/

#include "plugins/physics/detail/JointStore.hpp"

#include <Jolt/Jolt.h>  // IWYU pragma: keep
#include <Jolt/Core/Reference.h>
#include <Jolt/Math/MathTypes.h>
#include <Jolt/Math/Quat.h>
#include <Jolt/Math/Vec3.h>
#include <Jolt/Physics/Body/BodyID.h>
#include <Jolt/Physics/Body/BodyInterface.h>
#include <Jolt/Physics/Constraints/Constraint.h>
#include <Jolt/Physics/Constraints/ConstraintPart/SwingTwistConstraintPart.h>
#include <Jolt/Physics/Constraints/DistanceConstraint.h>
#include <Jolt/Physics/Constraints/FixedConstraint.h>
#include <Jolt/Physics/Constraints/HingeConstraint.h>
#include <Jolt/Physics/Constraints/MotorSettings.h>
#include <Jolt/Physics/Constraints/SliderConstraint.h>
#include <Jolt/Physics/Constraints/SwingTwistConstraint.h>
#include <Jolt/Physics/Constraints/TwoBodyConstraint.h>
#include <Jolt/Physics/PhysicsSystem.h>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <glm/ext/scalar_constants.hpp>
#include <glm/ext/vector_float4.hpp>
#include <limits>

#include "plugins/physics/Joint.hpp"
#include "plugins/physics/Joint3D.hpp"
#include "plugins/physics/detail/ContactCollector.hpp"
#include "plugins/physics/detail/JoltMath.hpp"

namespace aylo::plugins::physics::detail {
namespace {
constexpr float kPi = glm::pi<float>();
/// @brief A limit no body reaches, for a slider without limits.
constexpr float kUnlimited = std::numeric_limits<float>::max();

/// @return The value, or 0 for one that is not a number or not finite.
float finite(float value) noexcept { return std::isfinite(value) ? value : 0.0F; }

/// @return The vector, or @p fallback for one that is not finite.
JPH::Vec3 finite(JPH::Vec3Arg value, JPH::Vec3Arg fallback) noexcept {
    return std::isfinite(value.LengthSq()) ? value : fallback;
}

/// @return The unit vector along @p axis, or @p fallback when it has no length.
JPH::Vec3 unitOr(JPH::Vec3Arg axis, JPH::Vec3Arg fallback) noexcept {
    return finite(axis, JPH::Vec3::sZero()).NormalizedOr(fallback);
}

/// @return The unit quaternion of a rest rotation; the identity for one without a length.
JPH::Quat restOf(const glm::vec4& rotation) noexcept {
    const JPH::Quat rest{rotation.x, rotation.y, rotation.z, rotation.w};
    const float length = rest.LengthSq();
    return std::isfinite(length) && length > 0.0F ? rest.Normalized() : JPH::Quat::sIdentity();
}

/// @return The limits in order, and in the range their type of joint takes.
JointSpec::Limits makeLimits(Joint3DType type, bool enabled, float lower, float upper, float swing) noexcept {
    if (!enabled) {
        return {};
    }
    JointSpec::Limits limits{.enabled = true,
                             .lower = std::min(finite(lower), finite(upper)),
                             .upper = std::max(finite(lower), finite(upper)),
                             .swing = std::clamp(finite(swing), 0.0F, kPi)};
    switch (type) {
        case Joint3DType::kFixed:
            return {};
        case Joint3DType::kHinge:
        case Joint3DType::kCone:
            limits.lower = std::clamp(limits.lower, -kPi, 0.0F);
            limits.upper = std::clamp(limits.upper, 0.0F, kPi);
            break;
        case Joint3DType::kSlider:
            limits.lower = std::min(limits.lower, 0.0F);
            limits.upper = std::max(limits.upper, 0.0F);
            break;
        case Joint3DType::kDistance:
            limits.lower = std::max(limits.lower, 0.0F);
            limits.upper = std::max(limits.upper, 0.0F);
            break;
    }
    return limits;
}

/// @return The motor and the friction; a strength of 0 means no maximum.
JointSpec::Drive makeDrive(bool motor, float speed, float strength, float friction) noexcept {
    const float most = finite(strength);
    return JointSpec::Drive{.motor = motor,
                            .speed = finite(speed),
                            .strength = most > 0.0F ? most : std::numeric_limits<float>::max(),
                            .friction = std::max(finite(friction), 0.0F)};
}

/// @return The type of a 2D joint among the 3D ones, which hold them all.
Joint3DType toJoint3DType(JointType type) noexcept {
    switch (type) {
        case JointType::kFixed:
            return Joint3DType::kFixed;
        case JointType::kHinge:
            return Joint3DType::kHinge;
        case JointType::kDistance:
            return Joint3DType::kDistance;
        case JointType::kSlider:
            return Joint3DType::kSlider;
    }
    return Joint3DType::kFixed;
}

/// @brief A joint's points and axes on both bodies, each from its body's centre of mass, as Jolt wants them.
struct Frames {
    JPH::Vec3 point1;   ///< The anchor on the other body.
    JPH::Vec3 axis1;    ///< The axis on the other body.
    JPH::Vec3 normal1;  ///< A vector across it, on the other body.
    JPH::Vec3 point2;   ///< The anchor on the owner.
    JPH::Vec3 axis2;    ///< The axis on the owner.
    JPH::Vec3 normal2;  ///< The same vector across it, on the owner.
};

/// @return The centre of mass of a body from its position, in its axes; zero for the world.
JPH::Vec3 centerOf(const JPH::BodyInterface& bodies, JPH::BodyID body) {
    return body.IsInvalid() ? JPH::Vec3::sZero() : bodies.GetShape(body)->GetCenterOfMass();
}

/// @return The constraint as the type its joint says it is.
template <typename Constraint>
Constraint& as(JPH::TwoBodyConstraint& constraint) noexcept {
    // Jolt is built without RTTI, so a dynamic_cast is no option; the joint's type tells which constraint it made.
    return static_cast<Constraint&>(constraint);  // NOLINT(cppcoreguidelines-pro-type-static-cast-downcast)
}

/// @brief Gives a hinge its motor and friction, as they are now.
void applyDrive(JPH::HingeConstraint& hinge, const JointSpec::Drive& drive) {
    hinge.SetMaxFrictionTorque(drive.friction);
    hinge.GetMotorSettings().SetTorqueLimit(drive.strength);
    hinge.SetTargetAngularVelocity(drive.speed);
    hinge.SetMotorState(drive.motor ? JPH::EMotorState::Velocity : JPH::EMotorState::Off);
}

/// @brief Gives a slider its motor and friction, as they are now.
void applyDrive(JPH::SliderConstraint& slider, const JointSpec::Drive& drive) {
    slider.SetMaxFrictionForce(drive.friction);
    slider.GetMotorSettings().SetForceLimit(drive.strength);
    slider.SetTargetVelocity(drive.speed);
    slider.SetMotorState(drive.motor ? JPH::EMotorState::Velocity : JPH::EMotorState::Off);
}

/// @brief Gives a constraint its motor and friction; the joints that have none ignore them.
void applyDrive(JPH::TwoBodyConstraint& constraint, Joint3DType type, const JointSpec::Drive& drive) {
    switch (type) {
        case Joint3DType::kHinge:
            applyDrive(as<JPH::HingeConstraint>(constraint), drive);
            break;
        case Joint3DType::kSlider:
            applyDrive(as<JPH::SliderConstraint>(constraint), drive);
            break;
        case Joint3DType::kCone:
            as<JPH::SwingTwistConstraint>(constraint).SetMaxFrictionTorque(drive.friction);
            break;
        case Joint3DType::kFixed:
        case Joint3DType::kDistance:
            break;
    }
}

JPH::TwoBodyConstraint* createFixed(JPH::BodyInterface& bodies, const Frames& frames, JPH::BodyID body,
                                    JPH::BodyID other) {
    JPH::FixedConstraintSettings settings;
    settings.mSpace = JPH::EConstraintSpace::LocalToBodyCOM;
    settings.mPoint1 = frames.point1;
    settings.mAxisX1 = frames.axis1;
    settings.mAxisY1 = frames.normal1;
    settings.mPoint2 = frames.point2;
    settings.mAxisX2 = frames.axis2;
    settings.mAxisY2 = frames.normal2;
    return bodies.CreateConstraint(&settings, other, body);
}

JPH::TwoBodyConstraint* createHinge(JPH::BodyInterface& bodies, const Frames& frames, const JointSpec::Limits& limits,
                                    JPH::BodyID body, JPH::BodyID other) {
    JPH::HingeConstraintSettings settings;
    settings.mSpace = JPH::EConstraintSpace::LocalToBodyCOM;
    settings.mPoint1 = frames.point1;
    settings.mHingeAxis1 = frames.axis1;
    settings.mNormalAxis1 = frames.normal1;
    settings.mPoint2 = frames.point2;
    settings.mHingeAxis2 = frames.axis2;
    settings.mNormalAxis2 = frames.normal2;
    if (limits.enabled) {
        settings.mLimitsMin = limits.lower;
        settings.mLimitsMax = limits.upper;
    }
    return bodies.CreateConstraint(&settings, other, body);
}

JPH::TwoBodyConstraint* createSlider(JPH::BodyInterface& bodies, const Frames& frames, const JointSpec::Limits& limits,
                                     JPH::BodyID body, JPH::BodyID other) {
    JPH::SliderConstraintSettings settings;
    settings.mSpace = JPH::EConstraintSpace::LocalToBodyCOM;
    settings.mPoint1 = frames.point1;
    settings.mSliderAxis1 = frames.axis1;
    settings.mNormalAxis1 = frames.normal1;
    settings.mPoint2 = frames.point2;
    settings.mSliderAxis2 = frames.axis2;
    settings.mNormalAxis2 = frames.normal2;
    settings.mLimitsMin = limits.enabled ? limits.lower : -kUnlimited;
    settings.mLimitsMax = limits.enabled ? limits.upper : kUnlimited;
    return bodies.CreateConstraint(&settings, other, body);
}

/// @param length The distance to keep when there are no limits.
JPH::TwoBodyConstraint* createDistance(JPH::BodyInterface& bodies, const Frames& frames,
                                       const JointSpec::Limits& limits, float length, JPH::BodyID body,
                                       JPH::BodyID other) {
    JPH::DistanceConstraintSettings settings;
    settings.mSpace = JPH::EConstraintSpace::LocalToBodyCOM;
    settings.mPoint1 = frames.point1;
    settings.mPoint2 = frames.point2;
    settings.mMinDistance = limits.enabled ? limits.lower : length;
    settings.mMaxDistance = limits.enabled ? limits.upper : length;
    return bodies.CreateConstraint(&settings, other, body);
}

JPH::TwoBodyConstraint* createCone(JPH::BodyInterface& bodies, const Frames& frames, const JointSpec::Limits& limits,
                                   JPH::BodyID body, JPH::BodyID other) {
    JPH::SwingTwistConstraintSettings settings;
    settings.mSpace = JPH::EConstraintSpace::LocalToBodyCOM;
    settings.mPosition1 = frames.point1;
    settings.mTwistAxis1 = frames.axis1;
    settings.mPlaneAxis1 = frames.normal1;
    settings.mPosition2 = frames.point2;
    settings.mTwistAxis2 = frames.axis2;
    settings.mPlaneAxis2 = frames.normal2;
    settings.mSwingType = JPH::ESwingType::Cone;
    const float swing = limits.enabled ? limits.swing : kPi;
    settings.mNormalHalfConeAngle = swing;
    settings.mPlaneHalfConeAngle = swing;
    settings.mTwistMinAngle = limits.enabled ? limits.lower : -kPi;
    settings.mTwistMaxAngle = limits.enabled ? limits.upper : kPi;
    return bodies.CreateConstraint(&settings, other, body);
}

/// @brief Wakes a body, if there is one to wake.
void wake(JPH::BodyInterface& bodies, JPH::BodyID body) {
    if (!body.IsInvalid() && bodies.IsAdded(body)) {
        bodies.ActivateBody(body);
    }
}
}  // namespace

JointSpec makeJointSpec(const Joint& joint, float unitsPerMeter) {
    const Joint3DType type = toJoint3DType(joint.type);
    // The screen's clockwise is Jolt's clockwise seen from +Z: around -Z.
    const JPH::Vec3 axis =
        joint.type == JointType::kSlider ? unitOr(toJolt2D(joint.axis), JPH::Vec3::sAxisX()) : -JPH::Vec3::sAxisZ();
    // An angle has no unit to convert, and a torque has the square of a length's.
    const float length = joint.type == JointType::kHinge ? 1.0F : unitsPerMeter;
    const float force = joint.type == JointType::kHinge ? unitsPerMeter * unitsPerMeter : unitsPerMeter;
    return JointSpec{
        .frame = {.type = type,
                  .connected = joint.connected.getBits(),
                  .anchor = finite(toJolt2D(joint.anchor / unitsPerMeter), JPH::Vec3::sZero()),
                  .otherAnchor = finite(toJolt2D(joint.connectedAnchor / unitsPerMeter), JPH::Vec3::sZero()),
                  .axis = axis},
        .limits = makeLimits(type, joint.useLimits, joint.lower / length, joint.upper / length, 0.0F),
        .drive = makeDrive(joint.motor, joint.motorSpeed / length, joint.motorForce / force, joint.friction / force),
        .collide = joint.collide,
    };
}

JointSpec makeJointSpec3D(const Joint3D& joint) {
    return JointSpec{
        .frame = {.type = joint.type,
                  .connected = joint.connected.getBits(),
                  .anchor = finite(toJolt(joint.anchor), JPH::Vec3::sZero()),
                  .otherAnchor = finite(toJolt(joint.connectedAnchor), JPH::Vec3::sZero()),
                  .axis = unitOr(toJolt(joint.axis), JPH::Vec3::sAxisY()),
                  .useRest = joint.useRest,
                  .rest = joint.useRest ? restOf(joint.rest) : JPH::Quat::sIdentity()},
        .limits = makeLimits(joint.type, joint.useLimits, joint.lower, joint.upper, joint.swing),
        .drive = makeDrive(joint.motor, joint.motorSpeed, joint.motorForce, joint.friction),
        .collide = joint.collide,
    };
}

bool JointStore::set(JPH::PhysicsSystem& system, ContactCollector& contacts, std::uint64_t owner, const JointSpec& spec,
                     JPH::BodyID body, JPH::BodyID other, bool orphan) {
    Entry& entry = _joints[owner];
    if (orphan && spec.frame.connected == 0) {
        drop(system, contacts, entry);
        _joints.erase(owner);
        return false;
    }
    entry.seenPass = _pass;
    const bool complete = !body.IsInvalid() && (spec.frame.connected == 0 || !other.IsInvalid()) && body != other;
    const bool sameFrame = entry.zero.has_value() && entry.spec.frame == spec.frame;
    if (!complete || !sameFrame) {
        drop(system, contacts, entry);
        entry.zero.reset();
    }
    if (!complete) {
        entry.spec = spec;
        return true;
    }
    const bool rebuild =
        entry.constraint == nullptr || entry.spec.limits != spec.limits || entry.spec.collide != spec.collide;
    const bool drive = entry.spec.drive != spec.drive;
    if (rebuild) {
        drop(system, contacts, entry);
        entry.spec = spec;
        build(system, contacts, entry, body, other);
    } else if (drive) {
        entry.spec = spec;
        applyDrive(*entry.constraint, spec.frame.type, spec.drive);
        wake(system.GetBodyInterface(), body);
        wake(system.GetBodyInterface(), other);
    }
    return true;
}

void JointStore::endPass(JPH::PhysicsSystem& system, ContactCollector& contacts) {
    for (auto entry = _joints.begin(); entry != _joints.end();) {
        if (entry->second.seenPass == _pass) {
            ++entry;
            continue;
        }
        drop(system, contacts, entry->second);
        entry = _joints.erase(entry);
    }
}

void JointStore::release(JPH::PhysicsSystem& system, ContactCollector& contacts, JPH::BodyID body) {
    for (auto& [owner, entry] : _joints) {
        if (entry.constraint != nullptr && (entry.body == body || entry.other == body)) {
            drop(system, contacts, entry);
        }
    }
}

void JointStore::steer(float deltaSeconds) {
    if (!(deltaSeconds > 0.0F)) {
        return;
    }
    for (auto& [owner, entry] : _joints) {
        const JointSpec::Limits& limits = entry.spec.limits;
        const float speed = entry.spec.drive.speed;
        if (entry.constraint == nullptr || !entry.spec.drive.motor || !limits.enabled) {
            continue;
        }
        const auto towards = [&](float at) {
            return std::clamp(speed, (limits.lower - at) / deltaSeconds, (limits.upper - at) / deltaSeconds);
        };
        if (entry.spec.frame.type == Joint3DType::kHinge) {
            auto& hinge = as<JPH::HingeConstraint>(*entry.constraint);
            hinge.SetTargetAngularVelocity(towards(hinge.GetCurrentAngle()));
        } else if (entry.spec.frame.type == Joint3DType::kSlider) {
            auto& slider = as<JPH::SliderConstraint>(*entry.constraint);
            slider.SetTargetVelocity(towards(slider.GetCurrentPosition()));
        }
    }
}

std::uint64_t JointStore::connectedOf(std::uint64_t owner) const {
    const auto found = _joints.find(owner);
    return found == _joints.end() ? 0 : found->second.spec.frame.connected;
}

std::size_t JointStore::count() const noexcept {
    return static_cast<std::size_t>(
        std::ranges::count_if(_joints, [](const auto& joint) { return joint.second.constraint != nullptr; }));
}

void JointStore::build(JPH::PhysicsSystem& system, ContactCollector& contacts, Entry& entry, JPH::BodyID body,
                       JPH::BodyID other) {
    const JointSpec::Frame& frame = entry.spec.frame;
    if (!entry.zero) {
        entry.zero = frame.useRest
                         ? Zero{.position = frame.otherAnchor - (frame.rest * frame.anchor), .rotation = frame.rest}
                         : zeroOf(system, body, other);
    }
    const Zero zero = entry.zero.value_or(Zero{});
    JPH::BodyInterface& bodies = system.GetBodyInterface();
    const JPH::Vec3 normal = frame.axis.GetNormalizedPerpendicular();
    const JPH::Vec3 anchorOnOther = zero.position + (zero.rotation * frame.anchor);
    const bool distance = frame.type == Joint3DType::kDistance;
    const Frames frames{
        .point1 = (distance ? frame.otherAnchor : anchorOnOther) - centerOf(bodies, other),
        .axis1 = zero.rotation * frame.axis,
        .normal1 = zero.rotation * normal,
        .point2 = frame.anchor - centerOf(bodies, body),
        .axis2 = frame.axis,
        .normal2 = normal,
    };
    switch (frame.type) {
        case Joint3DType::kFixed:
            entry.constraint = createFixed(bodies, frames, body, other);
            break;
        case Joint3DType::kHinge:
            entry.constraint = createHinge(bodies, frames, entry.spec.limits, body, other);
            break;
        case Joint3DType::kDistance:
            entry.constraint = createDistance(bodies, frames, entry.spec.limits,
                                              (anchorOnOther - frame.otherAnchor).Length(), body, other);
            break;
        case Joint3DType::kSlider:
            entry.constraint = createSlider(bodies, frames, entry.spec.limits, body, other);
            break;
        case Joint3DType::kCone:
            entry.constraint = createCone(bodies, frames, entry.spec.limits, body, other);
            break;
    }
    if (entry.constraint == nullptr) {
        return;
    }
    applyDrive(*entry.constraint, frame.type, entry.spec.drive);
    entry.body = body;
    entry.other = other;
    system.AddConstraint(entry.constraint.GetPtr());
    if (!entry.spec.collide && !other.IsInvalid()) {
        contacts.ignorePair(body, other);
        bodies.InvalidateContactCache(body);
    }
    wake(bodies, body);
    wake(bodies, other);
}

void JointStore::drop(JPH::PhysicsSystem& system, ContactCollector& contacts, Entry& entry) {
    if (entry.constraint == nullptr) {
        return;
    }
    JPH::BodyInterface& bodies = system.GetBodyInterface();
    system.RemoveConstraint(entry.constraint.GetPtr());
    entry.constraint = nullptr;
    if (!entry.spec.collide && !entry.other.IsInvalid()) {
        contacts.heedPair(entry.body, entry.other);
        bodies.InvalidateContactCache(entry.body);
    }
    wake(bodies, entry.body);
    wake(bodies, entry.other);
}

JointStore::Zero JointStore::zeroOf(const JPH::PhysicsSystem& system, JPH::BodyID body, JPH::BodyID other) {
    const JPH::BodyInterface& bodies = system.GetBodyInterface();
    const JPH::Vec3 position = bodies.GetPosition(body);
    const JPH::Quat rotation = bodies.GetRotation(body);
    if (other.IsInvalid()) {
        return Zero{.position = position, .rotation = rotation};
    }
    const JPH::Quat toOther = bodies.GetRotation(other).Conjugated();
    return Zero{.position = toOther * (position - bodies.GetPosition(other)),
                .rotation = (toOther * rotation).Normalized()};
}

}  // namespace aylo::plugins::physics::detail
