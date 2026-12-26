/*
** EPITECH PROJECT, 2026
** aylo
** File description:
** BodySettings
*/

#include "plugins/physics/detail/BodySettings.hpp"

#include <Jolt/Jolt.h>  // IWYU pragma: keep
#include <Jolt/Core/Reference.h>
#include <Jolt/Math/Mat44.h>
#include <Jolt/Math/MathTypes.h>
#include <Jolt/Math/Quat.h>
#include <Jolt/Math/Real.h>
#include <Jolt/Math/Vec3.h>
#include <Jolt/Physics/Body/AllowedDOFs.h>
#include <Jolt/Physics/Body/BodyCreationSettings.h>
#include <Jolt/Physics/Body/MotionQuality.h>
#include <Jolt/Physics/Body/MotionType.h>
#include <Jolt/Physics/Collision/ObjectLayer.h>
#include <Jolt/Physics/Collision/Shape/BoxShape.h>
#include <Jolt/Physics/Collision/Shape/CapsuleShape.h>
#include <Jolt/Physics/Collision/Shape/RotatedTranslatedShape.h>
#include <Jolt/Physics/Collision/Shape/Shape.h>
#include <Jolt/Physics/Collision/Shape/SphereShape.h>
#include <Jolt/Physics/PhysicsSettings.h>

#include <algorithm>
#include <cstdint>
#include <format>
#include <glm/ext/vector_float2.hpp>
#include <glm/ext/vector_float3.hpp>
#include <span>

#include "plugins/physics/Collider.hpp"
#include "plugins/physics/Collider3D.hpp"
#include "plugins/physics/RigidBody.hpp"
#include "plugins/physics/detail/CompoundBodies.hpp"
#include "plugins/physics/detail/JoltMath.hpp"
#include "plugins/physics/detail/Layers.hpp"
#include "plugins/physics/exceptions/PhysicsExceptions.hpp"
#include "plugins/transform/Transform.hpp"

namespace aylo::plugins::physics::detail {
namespace {
/// @brief Turns Jolt's result into the shape, or throws its error.
/// @throws exceptions::PhysicsException When Jolt refused the shape.
JPH::RefConst<JPH::Shape> unwrap(const JPH::Shape::ShapeResult& result) {
    if (result.HasError()) {
        throw exceptions::PhysicsException{std::format("Invalid collider shape: {}", result.GetError())};
    }
    return result.Get();
}

/// @throws exceptions::PhysicsException When the value is not positive.
void requirePositive(float value, const char* name) {
    if (!(value > 0.0F)) {
        throw exceptions::PhysicsException{std::format("Collider::{} must be positive, got {}", name, value)};
    }
}

/// @return The shape before its offset, in meters.
JPH::RefConst<JPH::Shape> makeCenteredShape(const Collider& collider, float unitsPerMeter) {
    switch (collider.shape) {
        case ShapeType::kBox: {
            requirePositive(collider.size.x, "size.x");
            requirePositive(collider.size.y, "size.y");
            const glm::vec2 half = collider.size / (2.0F * unitsPerMeter);
            const float depth = std::min(half.x, half.y);
            const float convexRadius = std::min(JPH::cDefaultConvexRadius, depth);
            return unwrap(JPH::BoxShapeSettings{JPH::Vec3{half.x, half.y, depth}, convexRadius}.Create());
        }
        case ShapeType::kCircle:
            requirePositive(collider.radius, "radius");
            return unwrap(JPH::SphereShapeSettings{collider.radius / unitsPerMeter}.Create());
        case ShapeType::kCapsule:
            requirePositive(collider.radius, "radius");
            requirePositive(collider.halfHeight, "halfHeight");
            return unwrap(
                JPH::CapsuleShapeSettings{collider.halfHeight / unitsPerMeter, collider.radius / unitsPerMeter}
                    .Create());
    }
    throw exceptions::PhysicsException{"Unknown Collider::shape"};
}

/// @return The 3D shape before its offset, in metres.
JPH::RefConst<JPH::Shape> makeCenteredShape3D(const Collider3D& collider, const JPH::RefConst<JPH::Shape>& geometry) {
    switch (collider.shape) {
        case Shape3DType::kBox: {
            requirePositive(collider.size.x, "size.x");
            requirePositive(collider.size.y, "size.y");
            requirePositive(collider.size.z, "size.z");
            const glm::vec3 half = collider.size * 0.5F;
            const float convexRadius = std::min({JPH::cDefaultConvexRadius, half.x, half.y, half.z});
            return unwrap(JPH::BoxShapeSettings{toJolt(half), convexRadius}.Create());
        }
        case Shape3DType::kSphere:
            requirePositive(collider.radius, "radius");
            return unwrap(JPH::SphereShapeSettings{collider.radius}.Create());
        case Shape3DType::kCapsule:
            requirePositive(collider.radius, "radius");
            requirePositive(collider.halfHeight, "halfHeight");
            return unwrap(JPH::CapsuleShapeSettings{collider.halfHeight, collider.radius}.Create());
        case Shape3DType::kMesh:
        case Shape3DType::kHeightfield:
            if (geometry == nullptr) {
                throw exceptions::PhysicsException{
                    "A mesh or a height field cannot be moved through the world: use a box, a sphere or a capsule"};
            }
            return geometry;
    }
    throw exceptions::PhysicsException{"Unknown Collider3D::shape"};
}

/// @return The Jolt motion type of a body type.
JPH::EMotionType toMotionType(BodyType type) noexcept {
    switch (type) {
        case BodyType::kStatic:
            return JPH::EMotionType::Static;
        case BodyType::kKinematic:
            return JPH::EMotionType::Kinematic;
        case BodyType::kDynamic:
            return JPH::EMotionType::Dynamic;
    }
    return JPH::EMotionType::Static;
}
}  // namespace

JPH::RefConst<JPH::Shape> makeShape(const Collider& collider, float unitsPerMeter) {
    JPH::RefConst<JPH::Shape> shape = makeCenteredShape(collider, unitsPerMeter);
    if (collider.offset == glm::vec2{0.0F, 0.0F}) {
        return shape;
    }
    return unwrap(
        JPH::RotatedTranslatedShapeSettings{toJolt2D(collider.offset / unitsPerMeter), JPH::Quat::sIdentity(), shape}
            .Create());
}

namespace {
/// @return The object layer of a collider's layer and mask.
/// @throws exceptions::PhysicsException When they do not fit (layers::isValid()).
JPH::ObjectLayer layerOf(std::uint32_t categories, std::uint32_t mask, bool isStatic, bool spatial) {
    if (!layers::isValid(categories, mask)) {
        throw exceptions::PhysicsException{
            std::format("Collider::layer must name at least one category and neither layer nor mask may go beyond "
                        "kAllLayers ({:#x}), "
                        "got layer {:#x} and mask {:#x}",
                        kAllLayers, categories, mask)};
    }
    return layers::encode(categories, mask, isStatic, spatial);
}

/// @brief Gives a moving body the motion its RigidBody asks for.
/// @throws exceptions::PhysicsException When a dynamic body's mass is not positive.
void applyMotion(JPH::BodyCreationSettings& settings, const RigidBody& body, bool spatial,
                 std::span<const CompoundPart> parts) {
    const JPH::EAllowedDOFs straight = JPH::EAllowedDOFs::TranslationX | JPH::EAllowedDOFs::TranslationY;
    if (spatial) {
        settings.mAllowedDOFs =
            body.fixedRotation ? straight | JPH::EAllowedDOFs::TranslationZ : JPH::EAllowedDOFs::All;
    } else {
        settings.mAllowedDOFs = body.fixedRotation ? straight : JPH::EAllowedDOFs::Plane2D;
    }
    settings.mLinearDamping = body.linearDamping;
    settings.mAngularDamping = body.angularDamping;
    // The world applies the 3D gravity itself (PhysicsWorld::step): Jolt's own is the 2D one.
    settings.mGravityFactor = spatial ? 0.0F : body.gravityScale;
    settings.mMotionQuality =
        body.continuousCollision ? JPH::EMotionQuality::LinearCast : JPH::EMotionQuality::Discrete;
    if (settings.mMotionType == JPH::EMotionType::Dynamic) {
        if (!(body.mass > 0.0F)) {
            throw exceptions::PhysicsException{std::format("RigidBody::mass must be positive, got {}", body.mass)};
        }
        if (parts.size() > 1) {
            settings.mOverrideMassProperties = JPH::EOverrideMassProperties::MassAndInertiaProvided;
            settings.mMassPropertiesOverride = massOf(parts, body.mass);
        } else {
            settings.mOverrideMassProperties = JPH::EOverrideMassProperties::CalculateInertia;
            settings.mMassPropertiesOverride.mMass = body.mass;
        }
    }
}
}  // namespace

CompoundPart makePart(const Collider& collider, float unitsPerMeter, bool isStatic, std::uint64_t entity,
                      const transform::Transform2D& pose) {
    return CompoundPart{.entity = entity,
                        .shape = makeShape(collider, unitsPerMeter),
                        .position = toJolt2D(pose.position / unitsPerMeter),
                        .rotation = toJoltRotation2D(pose.rotation),
                        .layer = layerOf(collider.layer, collider.mask, isStatic, /*spatial=*/false),
                        .sensor = collider.sensor,
                        .friction = collider.friction,
                        .restitution = collider.restitution};
}

CompoundPart makePart3D(const Collider3D& collider, bool isStatic, std::uint64_t entity,
                        const transform::Transform3D& pose, const JPH::RefConst<JPH::Shape>& geometry) {
    return CompoundPart{.entity = entity,
                        .shape = makeShape3D(collider, geometry),
                        .position = toJolt(pose.position),
                        .rotation = toJoltRotation3D(pose.rotation),
                        .layer = layerOf(collider.layer, collider.mask, isStatic, /*spatial=*/true),
                        .sensor = collider.sensor,
                        .friction = collider.friction,
                        .restitution = collider.restitution};
}

JPH::RefConst<JPH::Shape> makeShape3D(const Collider3D& collider, const JPH::RefConst<JPH::Shape>& geometry) {
    JPH::RefConst<JPH::Shape> shape = makeCenteredShape3D(collider, geometry);
    if (collider.offset == glm::vec3{0.0F}) {
        return shape;
    }
    return unwrap(JPH::RotatedTranslatedShapeSettings{toJolt(collider.offset), JPH::Quat::sIdentity(), shape}.Create());
}

JPH::BodyCreationSettings makeBodySettings(std::span<const CompoundPart> parts, const RigidBody* body,
                                           JPH::RVec3Arg position, JPH::QuatArg rotation) {
    const CompoundPart& own = parts.front();
    const bool compound = parts.size() > 1;
    const JPH::EMotionType motion = body != nullptr ? toMotionType(body->type) : JPH::EMotionType::Static;
    const JPH::RefConst<JPH::Shape> shape = compound ? makeCompound(parts) : own.shape;
    const bool triangles = shape->MustBeStatic();
    if (triangles && motion == JPH::EMotionType::Dynamic) {
        throw exceptions::PhysicsException{
            "A mesh or a height field cannot be a dynamic body: triangles have no inside, so no weight. Make it static "
            "or kinematic, or give the body a box, a sphere or a capsule"};
    }
    JPH::BodyCreationSettings settings{shape, position, rotation, motion, compound ? layerOf(parts) : own.layer};
    settings.mUserData = own.entity;
    settings.mIsSensor = std::ranges::all_of(parts, [](const CompoundPart& part) { return part.sensor; });
    settings.mFriction = own.friction;
    settings.mRestitution = own.restitution;
    if (motion != JPH::EMotionType::Static) {
        applyMotion(settings, *body, layers::isSpatial(own.layer), parts);
    }
    if (compound) {
        // Jolt merges the contacts of coplanar sub-shapes into one, which would name one part for them all.
        settings.mUseManifoldReduction = false;
        // A sensor among solid parts sees what a sensor body would: Jolt only lets those meet non-dynamic bodies.
        settings.mCollideKinematicVsNonDynamic =
            !settings.mIsSensor && std::ranges::any_of(parts, [](const CompoundPart& part) { return part.sensor; });
    }
    if (triangles) {
        // Without it, a body that slides or rolls over the triangles bumps on the edges between them.
        settings.mEnhancedInternalEdgeRemoval = true;
        // Jolt asks every body that may move for a mass, which triangles do not give; a kinematic body never uses it.
        settings.mOverrideMassProperties = JPH::EOverrideMassProperties::MassAndInertiaProvided;
        settings.mMassPropertiesOverride.mMass = 1.0F;
        settings.mMassPropertiesOverride.mInertia = JPH::Mat44::sIdentity();
    }
    return settings;
}

}  // namespace aylo::plugins::physics::detail
