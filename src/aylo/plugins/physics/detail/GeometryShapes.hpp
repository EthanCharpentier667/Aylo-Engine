/*
** EPITECH PROJECT, 2026
** aylo
** File description:
** GeometryShapes
*/

#pragma once

#include <Jolt/Jolt.h>  // IWYU pragma: keep
#include <Jolt/Core/Reference.h>
#include <Jolt/Physics/Collision/Shape/Shape.h>

#include <glm/ext/vector_float3.hpp>
#include <memory>
#include <unordered_map>

#include "core/asset/AssetId.hpp"
#include "plugins/physics/Collider3D.hpp"
#include "plugins/physics/ColliderAssets.hpp"

namespace aylo::plugins::physics::detail {

/// @return Whether a shape is read from a ColliderAssets entry (a mesh, a height field) instead of the collider's
/// own fields.
[[nodiscard]] constexpr bool isGeometry(Shape3DType shape) noexcept {
    return shape == Shape3DType::kMesh || shape == Shape3DType::kHeightfield;
}

/// @brief The Jolt shapes of the mesh and height field colliders of a world, built once per asset: the bodies that
/// use the same one share its triangles.
class GeometryShapes {
  public:
    /// @return The shape of @p collider, a mesh or a height field, before its offset.
    /// @param geometry The entry of Collider3D::asset, read; null when it was never asked for.
    /// @throws exceptions::PhysicsException When the entry is missing, failed to load or is not what the shape needs,
    /// or a component of the size is not positive.
    [[nodiscard]] JPH::RefConst<JPH::Shape> shapeOf(const Collider3D& collider, const ColliderAssets::Entry* geometry);

  private:
    /// @brief The shape built from an asset, and what it was built from.
    struct Built {
        std::shared_ptr<const void> source;  ///< The triangles or the heights: others under the same id replace them.
        glm::vec3 size{1.0F};                ///< The size a height field was built for; a mesh is scaled instead.
        JPH::RefConst<JPH::Shape> shape;     ///< The shape.
    };
    std::unordered_map<core::asset::AssetId, Built> _built;  ///< By asset.
};

}  // namespace aylo::plugins::physics::detail
