/*
** EPITECH PROJECT, 2026
** aylo
** File description:
** Joint
*/

#pragma once

#include <array>
#include <cstdint>
#include <glm/ext/vector_float2.hpp>
#include <string_view>
#include <type_traits>

#include "aylo/ecs/component/ComponentTraits.hpp"
#include "aylo/ecs/entity/Entity.hpp"
#include "aylo/ecs/type/Field.hpp"
#include "aylo/ecs/type/FieldTypeOf.hpp"
#include "plugins/GlmReflection.hpp"  // IWYU pragma: keep

namespace aylo::plugins::physics {

/// @brief What a joint lets its body do, seen from the body it is connected to.
enum class JointType : std::uint8_t {
    kFixed,     ///< Nothing: the two bodies move as one.
    kHinge,     ///< Turn at the anchor: a door, a wheel, a chain link.
    kDistance,  ///< Move and turn freely, the two anchors staying at a distance: a rope, a rod.
    kSlider,    ///< Move along Joint::axis without turning: a drawer, a lift.
};

}  // namespace aylo::plugins::physics

/// @brief A JointType field is reflected as kU8.
template <>
struct aylo::ecs::FieldTypeOf<aylo::plugins::physics::JointType>
    : std::integral_constant<aylo::ecs::FieldType, aylo::ecs::FieldType::kU8> {};
/// @brief The names scripts and capsule files give the values of a JointType field.
template <>
struct aylo::ecs::FieldEnumNames<aylo::plugins::physics::JointType> {
    static constexpr std::array<std::string_view, 4> kNames{"fixed", "hinge", "distance", "slider"};
};
static_assert(sizeof(aylo::plugins::physics::JointType) == 1, "JointType must match FieldType::kU8");

namespace aylo::plugins::physics {

/// @brief Links the entity's 2D body to another one, or to a fixed point of the world.
/// @details Plain data on one of the two bodies, of which one at least is dynamic; both need a Collider. The joint is
/// made where the two bodies are when it appears: that pose is its zero, from which `lower` and `upper` count (a
/// distance joint's are lengths). Changing `type`, `connected`, an anchor or `axis` makes it again, with a new zero;
/// changing the limits, the motor, the friction or `collide` keeps it. It goes with the component and with either
/// entity: when `connected` is despawned, the component is removed. An entity owns one joint, and any number of
/// joints may name it as `connected`. The server simulates: a Joint is not replicated.
/// @code
/// commands.entity(door).add(aylo::plugins::physics::Joint{.type = aylo::plugins::physics::JointType::kHinge,
///                                                         .connected = frame,
///                                                         .anchor = {-32.0F, 0.0F},
///                                                         .useLimits = true,
///                                                         .lower = 0.0F,
///                                                         .upper = 1.5F});
/// @endcode
struct Joint {
    JointType type = JointType::kFixed;  ///< What the body may do.
    ecs::Entity connected;               ///< The other body; null for a fixed point of the world.
    glm::vec2 anchor{0.0F, 0.0F};        ///< Where the joint holds the entity, in its axes, in world units.
    glm::vec2 connectedAnchor{0.0F,
                              0.0F};  ///< kDistance: where it holds the other body, in its axes (or in the world).
    glm::vec2 axis{1.0F, 0.0F};       ///< kSlider: the direction, in the entity's axes.
    bool useLimits = false;           ///< Whether lower and upper apply.
    float lower = 0.0F;               ///< The least angle (radians, from -pi to 0) or distance.
    float upper = 0.0F;               ///< The greatest angle (radians, from 0 to pi) or distance.
    bool motor = false;               ///< kHinge and kSlider: drives the joint at motorSpeed.
    float motorSpeed = 0.0F;          ///< In radians, or world units, per second.
    float motorForce = 0.0F;          ///< The most torque or force the motor uses; 0 for no maximum.
    float friction = 0.0F;            ///< The torque or force that resists the motion when no motor runs.
    bool collide = false;             ///< Whether the two linked bodies still collide with each other.
};
AYLO_ECS_COMPONENT(Joint, "aylo.Joint", type, connected, anchor, connectedAnchor, axis, useLimits, lower, upper, motor,
                   motorSpeed, motorForce, friction, collide);

}  // namespace aylo::plugins::physics
