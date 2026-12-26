/*
** EPITECH PROJECT, 2026
** aylo
** File description:
** QueryFilters
*/

#include "plugins/physics/detail/QueryFilters.hpp"

#include <Jolt/Jolt.h>  // IWYU pragma: keep
#include <Jolt/Physics/Body/Body.h>
#include <Jolt/Physics/Body/BodyID.h>
#include <Jolt/Physics/Body/BodyLockInterface.h>
#include <Jolt/Physics/Collision/ObjectLayer.h>
#include <Jolt/Physics/Collision/Shape/Shape.h>
#include <Jolt/Physics/Collision/Shape/SubShapeID.h>

#include <cstdint>

#include "plugins/physics/detail/CompoundBodies.hpp"
#include "plugins/physics/detail/Layers.hpp"

namespace aylo::plugins::physics::detail {

MaskLayerFilter::MaskLayerFilter(std::uint32_t mask, bool spatial) : _mask{mask}, _spatial{spatial} {}

bool MaskLayerFilter::ShouldCollide(JPH::ObjectLayer layer) const {
    return layers::isSpatial(layer) == _spatial && (layers::categoriesOf(layer) & _mask) != 0U;
}

QueryBodyFilter::QueryBodyFilter(JPH::BodyID ignored, bool includeSensors)
    : _ignored{ignored}, _includeSensors{includeSensors} {}

bool QueryBodyFilter::ShouldCollide(const JPH::BodyID& body) const { return body != _ignored; }

bool QueryBodyFilter::ShouldCollideLocked(const JPH::Body& body) const {
    return (_includeSensors || !body.IsSensor()) && body.GetID() != _ignored;
}

QueryPartFilter::QueryPartFilter(const CompoundBodies& compounds, const JPH::BodyLockInterface& bodies,
                                 std::uint32_t mask, bool includeSensors)
    : _compounds{compounds}, _bodies{bodies}, _mask{mask}, _includeSensors{includeSensors} {}

bool QueryPartFilter::ShouldCollide(const JPH::Shape* shape, const JPH::SubShapeID& id) const {
    const JPH::Body* const body = _bodies.TryGetBody(mBodyID2);
    if (body == nullptr || !CompoundBodies::isCompound(*body) || CompoundBodies::isGroup(*shape)) {
        return true;  // The body's filters were enough, or the part is not chosen yet.
    }
    const ContactSide side = _compounds.sideOf(*body, id);
    return (_includeSensors || !side.sensor) && (layers::categoriesOf(side.layer) & _mask) != 0U;
}

bool QueryPartFilter::ShouldCollide(const JPH::Shape* /*queryShape*/, const JPH::SubShapeID& /*queryId*/,
                                    const JPH::Shape* shape, const JPH::SubShapeID& id) const {
    return ShouldCollide(shape, id);
}

}  // namespace aylo::plugins::physics::detail
