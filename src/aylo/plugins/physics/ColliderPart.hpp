/*
** EPITECH PROJECT, 2026
** aylo
** File description:
** ColliderPart
*/

#pragma once

#include "aylo/ecs/entity/Entity.hpp"
#include "plugins/physics/Collider.hpp"
#include "plugins/physics/Collider3D.hpp"
#include "plugins/physics/ColliderAssets.hpp"
#include "plugins/transform/Transform.hpp"

namespace aylo::plugins::physics {

/// @brief A child's collider merged into the 2D body of an entity above it: it moves with that body, and the events and
/// queries that touch it name its entity.
struct ColliderPart {
    ecs::Entity entity;           ///< The child, which has no body of its own.
    Collider collider;            ///< Its shape, material and collision categories.
    transform::Transform2D pose;  ///< Where it is relative to the body, in world units; the scale is not used.
};

/// @brief A child's collider merged into the 3D body of an entity above it, as ColliderPart.
struct ColliderPart3D {
    ecs::Entity entity;                               ///< The child, which has no body of its own.
    Collider3D collider;                              ///< Its shape, material and collision categories.
    transform::Transform3D pose;                      ///< Where it is relative to the body, in metres.
    const ColliderAssets::Entry* geometry = nullptr;  ///< For a mesh or a height field: PhysicsWorld::createBody3D().
};

}  // namespace aylo::plugins::physics
