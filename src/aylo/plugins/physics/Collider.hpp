/*
** EPITECH PROJECT, 2026
** aylo
** File description:
** Collider
*/

#pragma once

#include <array>
#include <cstdint>
#include <glm/ext/vector_float2.hpp>
#include <string_view>
#include <type_traits>

#include "aylo/ecs/component/ComponentTraits.hpp"
#include "aylo/ecs/type/Field.hpp"
#include "aylo/ecs/type/FieldTypeOf.hpp"
#include "plugins/GlmReflection.hpp"  // IWYU pragma: keep

namespace aylo::plugins::physics {

/// @brief The shape of a collider.
enum class ShapeType : std::uint8_t {
    kBox,      ///< A rectangle of Collider::size.
    kCircle,   ///< A circle of Collider::radius.
    kCapsule,  ///< A vertical capsule: Collider::radius, and Collider::halfHeight for its straight part.
};

}  // namespace aylo::plugins::physics

// The ECS reflects scalars only: a ShapeType field is reflected as its underlying byte. The specialization must sit
// outside the physics namespace, in one that encloses aylo::ecs.
/// @brief A ShapeType field is reflected as kU8.
template <>
struct aylo::ecs::FieldTypeOf<aylo::plugins::physics::ShapeType>
    : std::integral_constant<aylo::ecs::FieldType, aylo::ecs::FieldType::kU8> {};
/// @brief The names scripts and capsule files give the values of a ShapeType field.
template <>
struct aylo::ecs::FieldEnumNames<aylo::plugins::physics::ShapeType> {
    static constexpr std::array<std::string_view, 3> kNames{"box", "circle", "capsule"};
};
static_assert(sizeof(aylo::plugins::physics::ShapeType) == 1, "ShapeType must match FieldType::kU8");

namespace aylo::plugins::physics {

/// @brief Every collision category: a Collider::mask that collides with everything. There are 15 categories, bits 0 to
/// 14; each game names its own, e.g. `constexpr std::uint32_t kPlayerBullet = 1U << 1;`.
inline constexpr std::uint32_t kAllLayers = (1U << 15) - 1U;

/// @brief The shape and material an entity collides with: gameplay writes it, the physics plugin builds the shape.
/// @details Distances are in world units, like Transform2D. Each shape reads its own fields: size for a box, radius for
/// a circle, radius and halfHeight for a capsule. Without a RigidBody, the entity is a static body.
///
/// Collision filtering: two colliders collide (or a sensor detects the other) only when each one's layer is in the
/// other's mask, so both must want it; two static bodies never collide. layer must name at least one category, and
/// neither may use a bit beyond kAllLayers.
/// A collider on a child without a RigidBody is part of the body of the entity above it that has one: a ship made of
/// several hitboxes. The events and the queries name the child that was touched.
/// @code
/// commands.spawn()
///     .add(aylo::plugins::transform::Transform2D{.position = {400.0F, 300.0F}})
///     .add(aylo::plugins::physics::Collider{
///         .shape = aylo::plugins::physics::ShapeType::kBox,
///         .size = {800.0F, 16.0F},
///     });
/// @endcode
struct Collider {
    ShapeType shape = ShapeType::kBox;  ///< Which fields below describe the shape.
    glm::vec2 size{32.0F, 32.0F};       ///< kBox: full width and height, in world units.
    float radius = 16.0F;               ///< kCircle and kCapsule: radius, in world units.
    float halfHeight = 16.0F;           ///< kCapsule: half the length of the straight part, along Y, in world units.
    glm::vec2 offset{0.0F, 0.0F};       ///< The shape's center relative to the Transform2D, in world units, Y down.
    bool sensor = false;                ///< Detects overlaps (triggers) without colliding.
    float friction = 0.2F;              ///< How much the surface resists sliding, usually in [0, 1].
    float restitution = 0.0F;           ///< How bouncy the surface is: 0 absorbs, 1 bounces back fully.
    std::uint32_t layer = 1U << 0;      ///< The collision categories it belongs to, usually one bit.
    std::uint32_t mask = kAllLayers;    ///< The collision categories it collides with.

    /// @return Whether two colliders have the same shape, material and categories.
    friend bool operator==(const Collider& first, const Collider& second) = default;
};
AYLO_ECS_COMPONENT(Collider, "aylo.Collider", shape, size, radius, halfHeight, offset, sensor, friction, restitution,
                   layer, mask);

}  // namespace aylo::plugins::physics
