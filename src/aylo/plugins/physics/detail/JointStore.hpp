/*
** EPITECH PROJECT, 2026
** aylo
** File description:
** JointStore
*/

#pragma once

#include <Jolt/Jolt.h>  // IWYU pragma: keep
#include <Jolt/Core/Reference.h>
#include <Jolt/Math/MathTypes.h>
#include <Jolt/Math/Quat.h>
#include <Jolt/Math/Vec3.h>
#include <Jolt/Physics/Body/BodyID.h>
#include <Jolt/Physics/Constraints/TwoBodyConstraint.h>
#include <Jolt/Physics/PhysicsSystem.h>

#include <cstddef>
#include <cstdint>
#include <optional>
#include <unordered_map>

#include "plugins/physics/Joint.hpp"
#include "plugins/physics/Joint3D.hpp"
#include "plugins/physics/detail/ContactCollector.hpp"

/// @file
/// @brief The joints of a PhysicsWorld, 2D and 3D, as Jolt constraints. Internal: it includes Jolt.

namespace aylo::plugins::physics::detail {

/// @brief A joint in Jolt's units and axes, the same for both families; grouped by what a change costs.
struct JointSpec {
    /// @brief What the joint is: a change makes it again, where the bodies are now.
    struct Frame {
        Joint3DType type = Joint3DType::kFixed;      ///< What the body may do.
        std::uint64_t connected = 0;                 ///< Entity::getBits() of the other body; 0 for the world.
        JPH::Vec3 anchor = JPH::Vec3::sZero();       ///< In the owner's axes, from its position.
        JPH::Vec3 otherAnchor = JPH::Vec3::sZero();  ///< In the other body's axes, from its position.
        JPH::Vec3 axis = JPH::Vec3::sAxisY();        ///< Unit, in the owner's axes.
        bool useRest = false;                        ///< Whether the zero is otherAnchor and rest, not measured.
        JPH::Quat rest = JPH::Quat::sIdentity();     ///< The owner's rotation at the zero, in the other's axes.
        [[nodiscard]] bool operator==(const Frame& other) const = default;
    };
    /// @brief How far the body may go: a change makes the constraint again, with the same zero.
    struct Limits {
        bool enabled = false;  ///< Whether the values below apply.
        float lower = 0.0F;    ///< Angle or distance.
        float upper = 0.0F;    ///< Angle or distance, at least lower.
        float swing = 0.0F;    ///< A cone's half angle.
        [[nodiscard]] bool operator==(const Limits& other) const = default;
    };
    /// @brief What drives or slows the joint: a change is given to the constraint as it is.
    struct Drive {
        bool motor = false;     ///< Whether the motor runs.
        float speed = 0.0F;     ///< Its speed.
        float strength = 0.0F;  ///< Its most force or torque.
        float friction = 0.0F;  ///< The friction force or torque without a motor.
        [[nodiscard]] bool operator==(const Drive& other) const = default;
    };

    Frame frame;           ///< What the joint is.
    Limits limits;         ///< How far the body may go.
    Drive drive;           ///< What drives or slows it.
    bool collide = false;  ///< Whether the two bodies still collide.
    [[nodiscard]] bool operator==(const JointSpec& other) const = default;
};

/// @return A 2D joint for Jolt, its limits put in order and in range.
[[nodiscard]] JointSpec makeJointSpec(const Joint& joint, float unitsPerMeter);
/// @return A 3D joint for Jolt, its limits put in order and in range.
[[nodiscard]] JointSpec makeJointSpec3D(const Joint3D& joint);

/// @brief The joints of a world, one per owner, each a Jolt constraint while both its bodies exist.
/// @details A joint remembers where the two bodies were when it was made (its zero), so that a constraint built again
/// after a body was rebuilt or a limit changed does not take the current angle for the new zero. A joint whose body
/// went away forgets it, and is made again where the bodies are if it comes back. A joint may give its zero itself
/// (JointSpec::Frame::useRest).
class JointStore {
  public:
    /// @brief Starts a pass: the joints not set before endPass() are removed.
    void beginPass() noexcept { ++_pass; }
    /// @brief Makes the owner's joint what @p spec says, waking its bodies when something changed.
    /// @param owner Entity::getBits() of the entity with the component.
    /// @param body The owner's body; invalid when it has none.
    /// @param other The other body; invalid when it has none, and for a joint to the world.
    /// @param orphan Whether the entity the joint named the last time is gone: the ECS clears a reference to a
    /// despawned entity, which must not turn the joint into one to the world.
    /// @return False when the joint was removed as an orphan: its component means nothing any more.
    [[nodiscard]] bool set(JPH::PhysicsSystem& system, ContactCollector& contacts, std::uint64_t owner,
                           const JointSpec& spec, JPH::BodyID body, JPH::BodyID other, bool orphan);
    /// @brief Ends the pass: removes the joints it did not see, waking their bodies.
    void endPass(JPH::PhysicsSystem& system, ContactCollector& contacts);
    /// @brief Takes the constraints off a body about to be destroyed; the joints stay, to be built again or removed by
    /// the next pass.
    void release(JPH::PhysicsSystem& system, ContactCollector& contacts, JPH::BodyID body);
    /// @brief Aims the motors for the next step: at their speed, but never past a limit.
    /// @details Without it a strong motor pushes its body through the limit, which Jolt solves as one force against
    /// the other.
    void steer(float deltaSeconds);
    /// @return Entity::getBits() of the entity the owner's joint named the last time; 0 for the world or no joint.
    [[nodiscard]] std::uint64_t connectedOf(std::uint64_t owner) const;
    /// @return The joints that hold two bodies now.
    [[nodiscard]] std::size_t count() const noexcept;

  private:
    /// @brief Where the owner's body was in the other's axes when the joint was made.
    struct Zero {
        JPH::Vec3 position = JPH::Vec3::sZero();      ///< The owner's position.
        JPH::Quat rotation = JPH::Quat::sIdentity();  ///< The owner's rotation.
    };
    /// @brief One joint.
    struct Entry {
        JointSpec spec;                               ///< What it was made from.
        std::optional<Zero> zero;                     ///< Its zero; nothing while a body is missing.
        JPH::Ref<JPH::TwoBodyConstraint> constraint;  ///< The constraint in the system; null while a body is missing.
        JPH::BodyID body;                             ///< The owner's body, while there is a constraint.
        JPH::BodyID other;                            ///< The other body, likewise; invalid for the world.
        std::uint64_t seenPass = 0;                   ///< The last pass that set it.
    };

    /// @brief Builds the entry's constraint between two bodies that exist, and wakes them.
    static void build(JPH::PhysicsSystem& system, ContactCollector& contacts, Entry& entry, JPH::BodyID body,
                      JPH::BodyID other);
    /// @brief Takes the entry's constraint out of the system, if there is one, and wakes the bodies.
    static void drop(JPH::PhysicsSystem& system, ContactCollector& contacts, Entry& entry);
    /// @return Where the owner's body is in the other's axes, now.
    [[nodiscard]] static Zero zeroOf(const JPH::PhysicsSystem& system, JPH::BodyID body, JPH::BodyID other);

    std::unordered_map<std::uint64_t, Entry> _joints;  ///< By the owner's Entity::getBits().
    std::uint64_t _pass = 0;                           ///< The current pass.
};

}  // namespace aylo::plugins::physics::detail
