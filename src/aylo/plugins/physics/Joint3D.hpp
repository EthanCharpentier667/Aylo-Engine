/*
** EPITECH PROJECT, 2026
** aylo
** File description:
** Joint3D
*/

#pragma once

#include <array>
#include <cstdint>
#include <glm/ext/vector_float3.hpp>
#include <glm/ext/vector_float4.hpp>
#include <string_view>
#include <type_traits>

#include "aylo/ecs/component/ComponentTraits.hpp"
#include "aylo/ecs/entity/Entity.hpp"
#include "aylo/ecs/type/Field.hpp"
#include "aylo/ecs/type/FieldTypeOf.hpp"
#include "plugins/GlmReflection.hpp"  // IWYU pragma: keep

namespace aylo::plugins::physics {

/// @brief What a 3D joint lets its body do, seen from the body it is connected to.
enum class Joint3DType : std::uint8_t {
    kFixed,     ///< Nothing: the two bodies move as one.
    kHinge,     ///< Turn around Joint3D::axis, at the anchor: a door, a wheel.
    kDistance,  ///< Move and turn freely, the two anchors staying at a distance: a rope, a rod.
    kSlider,    ///< Move along Joint3D::axis without turning: a drawer, a lift.
    kCone,      ///< Turn every way at the anchor, within a cone around Joint3D::axis: a shoulder, a chain link.
};

}  // namespace aylo::plugins::physics

/// @brief A Joint3DType field is reflected as kU8.
template <>
struct aylo::ecs::FieldTypeOf<aylo::plugins::physics::Joint3DType>
    : std::integral_constant<aylo::ecs::FieldType, aylo::ecs::FieldType::kU8> {};
/// @brief The names scripts and capsule files give the values of a Joint3DType field.
template <>
struct aylo::ecs::FieldEnumNames<aylo::plugins::physics::Joint3DType> {
    static constexpr std::array<std::string_view, 5> kNames{"fixed", "hinge", "distance", "slider", "cone"};
};
static_assert(sizeof(aylo::plugins::physics::Joint3DType) == 1, "Joint3DType must match FieldType::kU8");

namespace aylo::plugins::physics {

/// @brief Links the entity's 3D body to another one, or to a fixed point of the world: the 3D family's Joint.
/// @details As Joint, in metres, Y up, with a Collider3D on both sides: a 3D body is never linked to a 2D one. A
/// hinge turns around `axis`, by the right-hand rule, and a cone lets the body swing around it.
/// Angles and distances are measured from where the bodies are when the joint is made, or, with `useRest`, from the
/// place `connectedAnchor` and `rest` describe: a body that is bent when it is linked (a ragdoll's knee).
/// @code
/// commands.entity(door).add(aylo::plugins::physics::Joint3D{.type = aylo::plugins::physics::Joint3DType::kHinge,
///                                                           .connected = frame,
///                                                           .anchor = {-0.5F, 0.0F, 0.0F},
///                                                           .useLimits = true,
///                                                           .lower = 0.0F,
///                                                           .upper = 1.5F});
/// @endcode
struct Joint3D {
    Joint3DType type = Joint3DType::kFixed;  ///< What the body may do.
    ecs::Entity connected;                   ///< The other body; null for a fixed point of the world.
    glm::vec3 anchor{0.0F, 0.0F, 0.0F};      ///< Where the joint holds the entity, in its axes, in metres.
    /// kDistance, and every type with useRest: where it holds the other body, in its axes (or in the world).
    glm::vec3 connectedAnchor{0.0F, 0.0F, 0.0F};
    glm::vec3 axis{0.0F, 1.0F, 0.0F};        ///< kHinge, kSlider and kCone: the direction, in the entity's axes.
    bool useLimits = false;                  ///< Whether lower, upper and swing apply.
    float lower = 0.0F;                      ///< The least angle (radians, from -pi to 0) or distance.
    float upper = 0.0F;                      ///< The greatest angle (radians, from 0 to pi) or distance.
    float swing = 0.0F;                      ///< kCone: how far from the axis the body swings, in radians, up to pi.
    bool motor = false;                      ///< kHinge and kSlider: drives the joint at motorSpeed.
    float motorSpeed = 0.0F;                 ///< In radians, or metres, per second.
    float motorForce = 0.0F;                 ///< The most torque or force the motor uses; 0 for no maximum.
    float friction = 0.0F;                   ///< The torque or force that resists the motion when no motor runs.
    bool collide = false;                    ///< Whether the two linked bodies still collide with each other.
    bool useRest = false;                    ///< Whether the zero is given by connectedAnchor and rest, not measured.
    glm::vec4 rest{0.0F, 0.0F, 0.0F, 1.0F};  ///< The entity's rotation at the zero, in the other body's axes.
};
AYLO_ECS_COMPONENT(Joint3D, "aylo.Joint3D", type, connected, anchor, connectedAnchor, axis, useLimits, lower, upper,
                   swing, motor, motorSpeed, motorForce, friction, collide, useRest, rest);

}  // namespace aylo::plugins::physics
