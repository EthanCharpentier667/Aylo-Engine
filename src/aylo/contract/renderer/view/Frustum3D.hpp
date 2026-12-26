/*
** EPITECH PROJECT, 2026
** aylo
** File description:
** Frustum3D
*/

#pragma once

#include <array>
#include <glm/ext/matrix_float4x4.hpp>
#include <glm/ext/vector_float4.hpp>

#include "aylo/contract/renderer/Export.hpp"
#include "aylo/contract/renderer/drawing/StaticMesh.hpp"

namespace aylo::contract::renderer {

/// @brief The part of the world a view shows (or a light's shadow map covers), to skip what is outside it.
/// @code
/// const Frustum3D frustum{view.getViewProjection()};
/// if (!frustum.sees(placeBounds(mesh.bounds, draw.world))) { return; }  // nothing of it would reach the screen
/// @endcode
class AYLO_CONTRACT_RENDERER_API Frustum3D {
  public:
    /// @param viewProjection World to clip space with a depth of 0 to 1 (CameraView3D::getViewProjection()).
    explicit Frustum3D(const glm::mat4& viewProjection) noexcept;

    /// @return False when no point of @p box, in the world, can be seen. A box near a corner of the frustum may be
    /// reported as seen when it is not: never the other way round.
    [[nodiscard]] bool sees(const StaticMeshBounds& box) const noexcept;

  private:
    std::array<glm::vec4, 6> _planes;  ///< xyz: towards the inside, w: the distance; dot(plane, point) >= 0 inside.
};

}  // namespace aylo::contract::renderer
