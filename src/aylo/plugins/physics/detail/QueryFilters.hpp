/*
** EPITECH PROJECT, 2026
** aylo
** File description:
** QueryFilters
*/
#pragma once

#include <Jolt/Jolt.h>  // IWYU pragma: keep
#include <Jolt/Physics/Body/Body.h>
#include <Jolt/Physics/Body/BodyFilter.h>
#include <Jolt/Physics/Body/BodyID.h>
#include <Jolt/Physics/Body/BodyLockInterface.h>
#include <Jolt/Physics/Collision/ObjectLayer.h>
#include <Jolt/Physics/Collision/Shape/Shape.h>
#include <Jolt/Physics/Collision/Shape/SubShapeID.h>
#include <Jolt/Physics/Collision/ShapeFilter.h>

#include <cstdint>

#include "plugins/physics/Export.hpp"
#include "plugins/physics/detail/CompoundBodies.hpp"

namespace aylo::plugins::physics::detail {

/// @brief Accepts the bodies of the query's family (2D or 3D) whose collision categories are in its mask
/// (QueryFilter::mask).
class AYLO_PLUGIN_PHYSICS_API MaskLayerFilter final : public JPH::ObjectLayerFilter {
  public:
    /// @param spatial Whether the query sees the 3D bodies rather than the 2D ones.
    MaskLayerFilter(std::uint32_t mask, bool spatial);
    ~MaskLayerFilter() override = default;
    MaskLayerFilter(const MaskLayerFilter& other) = delete;
    MaskLayerFilter& operator=(const MaskLayerFilter& other) = delete;
    MaskLayerFilter(MaskLayerFilter&& other) noexcept = delete;
    MaskLayerFilter& operator=(MaskLayerFilter&& other) noexcept = delete;

    /// @return Whether a body in this object layer is seen: its family, and categories that meet the mask.
    [[nodiscard]] bool ShouldCollide(JPH::ObjectLayer layer) const override;

  private:
    std::uint32_t _mask;  ///< The categories the query sees.
    bool _spatial;        ///< Whether it sees the 3D bodies.
};

/// @brief Skips the ignored body (QueryFilter::ignore) and, unless asked, sensors (QueryFilter::includeSensors).
class AYLO_PLUGIN_PHYSICS_API QueryBodyFilter final : public JPH::BodyFilter {
  public:
    QueryBodyFilter(JPH::BodyID ignored, bool includeSensors);
    ~QueryBodyFilter() override = default;
    QueryBodyFilter(const QueryBodyFilter& other) = delete;
    QueryBodyFilter& operator=(const QueryBodyFilter& other) = delete;
    QueryBodyFilter(QueryBodyFilter&& other) noexcept = delete;
    QueryBodyFilter& operator=(QueryBodyFilter&& other) noexcept = delete;
    /// @return False for the ignored body, without locking it.
    [[nodiscard]] bool ShouldCollide(const JPH::BodyID& body) const override;
    /// @return False for a sensor, unless sensors are included (the body is locked here, so it can be read).
    [[nodiscard]] bool ShouldCollideLocked(const JPH::Body& body) const override;

  private:
    JPH::BodyID _ignored;  ///< Invalid when nothing is ignored.
    bool _includeSensors;  ///< Whether sensors are hit.
};

/// @brief In a body made of several colliders, sees those whose categories are in the mask of the query, and the
/// sensors if asked: the two filters above only know the body.
class AYLO_PLUGIN_PHYSICS_API QueryPartFilter final : public JPH::ShapeFilter {
  public:
    /// @param bodies The bodies of the world, which the query already locks.
    QueryPartFilter(const CompoundBodies& compounds, const JPH::BodyLockInterface& bodies, std::uint32_t mask,
                    bool includeSensors);
    ~QueryPartFilter() override = default;
    QueryPartFilter(const QueryPartFilter& other) = delete;
    QueryPartFilter& operator=(const QueryPartFilter& other) = delete;
    QueryPartFilter(QueryPartFilter&& other) noexcept = delete;
    QueryPartFilter& operator=(QueryPartFilter&& other) noexcept = delete;
    /// @return Whether a ray sees this shape of the body it looks at.
    [[nodiscard]] bool ShouldCollide(const JPH::Shape* shape, const JPH::SubShapeID& id) const override;
    /// @return Whether the shape of a query sees this shape of the body it looks at.
    [[nodiscard]] bool ShouldCollide(const JPH::Shape* queryShape, const JPH::SubShapeID& queryId,
                                     const JPH::Shape* shape, const JPH::SubShapeID& id) const override;

  private:
    const CompoundBodies& _compounds;       ///< The world's.
    const JPH::BodyLockInterface& _bodies;  ///< Takes no lock.
    std::uint32_t _mask;                    ///< The categories the query sees.
    bool _includeSensors;                   ///< Whether sensors are hit.
};

}  // namespace aylo::plugins::physics::detail
