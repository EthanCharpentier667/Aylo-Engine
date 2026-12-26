/*
** EPITECH PROJECT, 2026
** aylo
** File description:
** WorldImpl
*/

#pragma once

#include <Jolt/Jolt.h>  // IWYU pragma: keep
#include <Jolt/Core/Core.h>
#include <Jolt/Core/JobSystemSingleThreaded.h>
#include <Jolt/Core/TempAllocator.h>
#include <Jolt/Math/MathTypes.h>
#include <Jolt/Math/Real.h>
#include <Jolt/Math/Vec3.h>
#include <Jolt/Physics/Body/Body.h>
#include <Jolt/Physics/Body/BodyCreationSettings.h>
#include <Jolt/Physics/Body/BodyID.h>
#include <Jolt/Physics/Body/BodyInterface.h>
#include <Jolt/Physics/Body/BodyLock.h>
#include <Jolt/Physics/Body/BodyManager.h>
#include <Jolt/Physics/Body/BodyType.h>
#include <Jolt/Physics/Body/MotionProperties.h>
#include <Jolt/Physics/Body/MotionType.h>
#include <Jolt/Physics/Collision/BackFaceMode.h>
#include <Jolt/Physics/Collision/NarrowPhaseQuery.h>
#include <Jolt/Physics/Collision/RayCast.h>
#include <Jolt/Physics/Collision/Shape/Shape.h>
#include <Jolt/Physics/Collision/Shape/SubShapeID.h>
#include <Jolt/Physics/PhysicsSettings.h>
#include <Jolt/Physics/PhysicsSystem.h>

#include <cstdint>
#include <glm/ext/vector_float2.hpp>
#include <glm/ext/vector_float3.hpp>
#include <glm/ext/vector_float4.hpp>
#include <optional>
#include <string>
#include <unordered_map>
#include <vector>

#include "aylo/ecs/entity/Entity.hpp"
#include "plugins/physics/ColliderPart.hpp"
#include "plugins/physics/PhysicsSettings.hpp"
#include "plugins/physics/PhysicsWorld.hpp"
#include "plugins/physics/QueryFilter.hpp"
#include "plugins/physics/Velocity.hpp"
#include "plugins/physics/Velocity3D.hpp"
#include "plugins/physics/detail/CompoundBodies.hpp"
#include "plugins/physics/detail/ContactCollector.hpp"
#include "plugins/physics/detail/GeometryShapes.hpp"
#include "plugins/physics/detail/JointStore.hpp"
#include "plugins/physics/detail/JoltMath.hpp"
#include "plugins/physics/detail/Layers.hpp"
#include "plugins/physics/detail/QueryFilters.hpp"

/// @file
/// @brief The Jolt objects behind a PhysicsWorld. Internal: only the PhysicsWorld sources include it.

namespace aylo::plugins::physics {

namespace detail {
/// @return The entity whose Entity::getBits() gave these bits.
inline ecs::Entity entityFromBits(std::uint64_t bits) noexcept {
    return ecs::Entity{static_cast<std::uint32_t>(bits), static_cast<std::uint32_t>(bits >> 32U)};
}

}  // namespace detail

/// @brief The world's Jolt objects. Destroyed in reverse order: the system first, then what it points to.
// The member order is what keeps destruction safe, so it is not reordered to save the padding (a few dozen bytes per
// world): the field order clang-analyzer suggests would destroy the layer filters before the system that uses them.
// NOLINTNEXTLINE(clang-analyzer-optin.performance.Padding)
struct PhysicsWorld::Impl {
    /// @brief What the world knows of an entity's body.
    struct BodyEntry {
        JPH::BodyID body;                ///< The body.
        bool hasRigidBody = false;       ///< Whether it was built with a RigidBody: catches one added or removed.
        bool spatial = false;            ///< Whether it is a 3D body (Collider3D): its pose is in the 3D fields.
        float gravityScale = 1.0F;       ///< A 3D body's RigidBody::gravityScale, for the 3D gravity.
        glm::vec3 lastPosition3D{0.0F};  ///< A 3D body's last position given or read, in metres.
        glm::vec4 lastRotation3D{0.0F, 0.0F, 0.0F, 1.0F};  ///< A 3D body's last rotation given or read.
        std::optional<Velocity3D> lastVelocity3D;          ///< A 3D body's last velocity given or read.
        std::uint64_t seenPass = 0;                        ///< The last body pass that saw the entity.
        glm::vec2 lastPosition{0.0F, 0.0F};  ///< The last position given to the body or read from it, in world units.
        float lastRotation = 0.0F;           ///< The last rotation given to the body or read from it.
        std::optional<glm::vec2> lastLocalPosition;  ///< A child's last relative position; nothing if not recorded.
        float lastLocalRotation = 0.0F;              ///< A child's last relative rotation.
        std::optional<Velocity>
            lastVelocity;                     ///< The last velocity given to the body or read from it; none if unknown.
        std::vector<ColliderPart> parts;      ///< The children's colliders merged into a 2D body, as given.
        std::vector<ColliderPart3D> parts3D;  ///< The children's colliders merged into a 3D body, as given.
        std::uint64_t kinematicMoveStep = 0;  ///< The step (as getStepCount() counts it after it) of the last
                                              ///< moveKinematic(): its pose is the Transform2D's, not written back.

        /// @return Whether this is the last pose given or read. Exact float equality on purpose: the Transform2D holds
        /// exactly the floats read from the body.
        [[nodiscard]] bool isAt(glm::vec2 position, float rotation) const noexcept {
            return lastPosition == position && lastRotation == rotation;
        }
        /// @brief Records the pose given to the body or read from it.
        void remember(glm::vec2 position, float rotation) noexcept {
            lastPosition = position;
            lastRotation = rotation;
        }
        /// @return Whether this is the last 3D pose given or read, exactly.
        [[nodiscard]] bool isAt3D(const glm::vec3& position, const glm::vec4& rotation) const noexcept {
            return lastPosition3D == position && lastRotation3D == rotation;
        }
        /// @brief Records the 3D pose given to the body or read from it.
        void remember3D(const glm::vec3& position, const glm::vec4& rotation) noexcept {
            lastPosition3D = position;
            lastRotation3D = rotation;
        }
    };

    /// @brief Why an entity has no body.
    struct Refusal {
        std::string reason;          ///< What is wrong with its components, reported once.
        std::uint64_t seenPass = 0;  ///< The last body pass that refused it.
    };

    /// @brief What a push does to a body.
    enum class PushKind : std::uint8_t {
        kForce,    ///< JPH::BodyInterface::AddForce.
        kImpulse,  ///< JPH::BodyInterface::AddImpulse.
        kTorque,   ///< JPH::BodyInterface::AddTorque.
    };
    /// @brief A force, impulse or torque queued for the next step.
    struct Push {
        std::uint64_t entity;  ///< Entity::getBits() of the pushed entity.
        PushKind kind;         ///< What the push does.
        JPH::Vec3 value;       ///< Already in Jolt's units and axes.
        bool spatial;          ///< Whether it pushes a 3D body: a push of the other family is ignored.
    };

    explicit Impl(const PhysicsSettings& settings)
        : unitsPerMeter{settings.unitsPerMeter},
          gravity3D{settings.gravity3D},
          tempAllocator{static_cast<JPH::uint>(settings.tempAllocatorBytes)},
          jobSystem{JPH::cMaxPhysicsJobs} {
        system.Init(settings.maxBodies, 0, settings.maxBodyPairs, settings.maxContactConstraints, broadPhaseLayers,
                    objectVsBroadPhaseFilter, objectLayerPairFilter);
        system.SetContactListener(&contacts);
        system.SetSimShapeFilter(&partPairFilter);
        system.SetGravity(detail::toJolt2D(settings.gravity / unitsPerMeter));
    }
    ~Impl() = default;
    Impl(const Impl& other) = delete;
    Impl& operator=(const Impl& other) = delete;
    Impl(Impl&& other) noexcept = delete;
    Impl& operator=(Impl&& other) noexcept = delete;

    float unitsPerMeter;                                        ///< World units in one meter.
    std::uint64_t steps = 0;                                    ///< Steps done.
    std::uint64_t pass = 0;                                     ///< The current body pass.
    bool droppedContacts = false;                               ///< Whether the last step ignored contacts.
    bool broadPhaseDirty = false;                               ///< Whether bodies came or went since the last release.
    JPH::TempAllocatorImpl tempAllocator;                       ///< Scratch memory for the steps.
    JPH::JobSystemSingleThreaded jobSystem;                     ///< Runs Jolt's jobs on the caller's thread.
    detail::BroadPhaseLayers broadPhaseLayers;                  ///< Object layer to broad phase layer.
    detail::ObjectVsBroadPhaseFilter objectVsBroadPhaseFilter;  ///< Object layer vs broad phase layer.
    detail::ObjectLayerPairFilter objectLayerPairFilter;        ///< Object layer vs object layer.
    detail::CompoundBodies compounds;                           ///< The parts of the bodies with several colliders.
    detail::PartPairFilter partPairFilter{compounds};           ///< Collider vs collider, for those bodies.
    detail::ContactCollector contacts{compounds};               ///< Records the contacts during the steps.
    JPH::PhysicsSystem system;                                  ///< Points to the ones above: declared after them.
    detail::JointStore joints;                                  ///< Holds the system's constraints: declared after it.
    std::unordered_map<std::uint64_t, BodyEntry> bodies;        ///< The bodies by Entity::getBits().
    std::unordered_map<std::uint64_t, Refusal> refused;         ///< The entities refused a body, by getBits().
    detail::GeometryShapes geometry;                            ///< The shapes of the meshes and height fields.
    glm::vec3 gravity3D;                                        ///< The 3D bodies' gravity, in m/s².
    std::vector<Push> pushes;                                   ///< Queued for the next step, in call order.

    /// @return The entity's body if it is of the family asked for, else bodies.end().
    [[nodiscard]] std::unordered_map<std::uint64_t, BodyEntry>::iterator find(ecs::Entity entity, bool spatial) {
        const auto found = bodies.find(entity.getBits());
        return found != bodies.end() && found->second.spatial == spatial ? found : bodies.end();
    }
    /// @return The entity's body if it is of the family asked for, else bodies.end().
    [[nodiscard]] std::unordered_map<std::uint64_t, BodyEntry>::const_iterator find(ecs::Entity entity,
                                                                                    bool spatial) const {
        const auto found = bodies.find(entity.getBits());
        return found != bodies.end() && found->second.spatial == spatial ? found : bodies.end();
    }

    /// @return The body of an entity in a family; an invalid id when it has none.
    [[nodiscard]] JPH::BodyID bodyOf(ecs::Entity entity, bool spatial) const {
        const auto found = find(entity, spatial);
        return found == bodies.end() ? JPH::BodyID{} : found->second.body;
    }

    /// @brief Gives a joint of a family to the store, with the bodies it holds.
    /// @return False when the entity it was connected to is gone: see JointStore::set().
    [[nodiscard]] bool setJoint(ecs::Entity owner, ecs::Entity connected, const detail::JointSpec& spec, bool spatial) {
        const std::uint64_t before = joints.connectedOf(owner.getBits());
        return joints.set(system, contacts, owner.getBits(), spec, bodyOf(owner, spatial), bodyOf(connected, spatial),
                          before != 0 && !bodies.contains(before));
    }

    /// @brief Queues a push for the next step.
    void queue(ecs::Entity entity, PushKind kind, JPH::Vec3Arg value, bool spatial = false) {
        pushes.push_back(Push{.entity = entity.getBits(), .kind = kind, .value = value, .spatial = spatial});
    }

    /// @brief Applies the queued pushes to the dynamic bodies they name, then forgets them.
    void applyPushes() {
        JPH::BodyInterface& bodyInterface = system.GetBodyInterface();
        for (const Push& push : pushes) {
            const auto found = bodies.find(bodyEntityOf(push.entity));
            if (found == bodies.end() || found->second.spatial != push.spatial ||
                bodyInterface.GetMotionType(found->second.body) != JPH::EMotionType::Dynamic) {
                continue;
            }
            switch (push.kind) {
                case PushKind::kForce:
                    bodyInterface.AddForce(found->second.body, push.value);
                    break;
                case PushKind::kImpulse:
                    bodyInterface.AddImpulse(found->second.body, push.value);
                    break;
                case PushKind::kTorque:
                    bodyInterface.AddTorque(found->second.body, push.value);
                    break;
            }
        }
        pushes.clear();
    }

    /// @return The bits of the entity whose body @p entity is in: itself, unless it is a child merged into another
    /// one's.
    [[nodiscard]] std::uint64_t bodyEntityOf(std::uint64_t entity) const {
        const std::uint64_t owner = compounds.bodyEntityOf(entity);
        return owner != 0 ? owner : entity;
    }

    /// @return The filter of a query among the colliders of a body with several ones.
    [[nodiscard]] detail::QueryPartFilter partFilter(const QueryFilter& filter) const {
        return detail::QueryPartFilter{compounds, system.GetBodyLockInterfaceNoLock(), filter.mask,
                                       filter.includeSensors};
    }

    /// @brief What a query touched: a collider's entity, its body's, and the normal of its surface.
    struct Touched {
        ecs::Entity entity;                     ///< The collider's entity.
        ecs::Entity body;                       ///< The entity of its body.
        JPH::Vec3 normal = JPH::Vec3::sZero();  ///< The surface normal at the point asked, if any.
    };
    /// @return What the sub-shape @p id of @p body is; nothing if the body went away.
    /// @param point Where to read the surface normal; null for none.
    [[nodiscard]] std::optional<Touched> touchedBy(JPH::BodyID body, const JPH::SubShapeID& id,
                                                   const JPH::RVec3* point = nullptr) const {
        const JPH::BodyLockRead lock{system.GetBodyLockInterface(), body};
        if (!lock.Succeeded()) {
            return std::nullopt;
        }
        const detail::ContactSide side = compounds.sideOf(lock.GetBody(), id);
        return Touched{
            .entity = detail::entityFromBits(side.entity),
            .body = detail::entityFromBits(side.body),
            .normal = point != nullptr ? lock.GetBody().GetWorldSpaceSurfaceNormal(id, *point) : JPH::Vec3::sZero()};
    }

    /// @brief Casts a ray among the bodies of a family.
    /// @param collector Gets the hits: the closest, or all of them.
    void castRay(const JPH::RRayCast& ray, const QueryFilter& filter, bool spatial,
                 JPH::CastRayCollector& collector) const {
        const detail::MaskLayerFilter layerFilter{filter.mask, spatial};
        const detail::QueryBodyFilter bodyFilter{ignoredBody(filter), filter.includeSensors};
        JPH::RayCastSettings settings;
        settings.SetBackFaceMode(JPH::EBackFaceMode::CollideWithBackFaces);
        system.GetNarrowPhaseQuery().CastRay(ray, settings, collector, {}, layerFilter, bodyFilter, partFilter(filter));
    }

    /// @brief Puts a new body in the world for an entity, in place of the one it had, whose velocity it keeps when it
    /// was of the same family.
    /// @param parts Its colliders, its own first.
    /// @return Its id.
    /// @throws exceptions::PhysicsException When the world holds maxBodies bodies.
    JPH::BodyID replaceBody(const JPH::BodyCreationSettings& settings, std::vector<detail::CompoundPart> parts,
                            bool spatial);

    /// @brief Gives a body the shape its parts make once some of them moved, waking it up.
    void refreshCompound(JPH::BodyID body);

    /// @return The body of the entity a query ignores; an invalid id when none is ignored or it has no body.
    [[nodiscard]] JPH::BodyID ignoredBody(const QueryFilter& filter) const {
        if (!filter.ignore) {
            return JPH::BodyID{};
        }
        const auto found = bodies.find(bodyEntityOf(filter.ignore->getBits()));
        return found == bodies.end() ? JPH::BodyID{} : found->second.body;
    }

    /// @brief Pushes the active dynamic 3D bodies with the 3D gravity (times their gravityScale) for the next step.
    /// @details Jolt's gravity is the 2D one, so the 3D bodies get theirs as a force; sleeping bodies get none, as
    /// with Jolt's gravity.
    void applyGravity3D() {
        if (gravity3D == glm::vec3{0.0F}) {
            return;
        }
        JPH::BodyIDVector active;
        system.GetActiveBodies(JPH::EBodyType::RigidBody, active);
        const JPH::BodyLockInterface& locks = system.GetBodyLockInterfaceNoLock();
        for (const JPH::BodyID id : active) {
            const JPH::BodyLockWrite lock{locks, id};
            if (!lock.Succeeded() || !lock.GetBody().IsDynamic() ||
                !detail::layers::isSpatial(lock.GetBody().GetObjectLayer())) {
                continue;
            }
            JPH::Body& body = lock.GetBody();
            const auto found = bodies.find(body.GetUserData());
            const float inverseMass = body.GetMotionProperties()->GetInverseMass();
            if (found == bodies.end() || !(inverseMass > 0.0F)) {
                continue;
            }
            body.AddForce(detail::toJolt(gravity3D * (found->second.gravityScale / inverseMass)));
        }
    }

    /// @brief Removes a body from the simulation, with the joints that hold it, and frees it.
    void destroy(JPH::BodyID id) {
        joints.release(system, contacts, id);
        contacts.forget(id);
        compounds.remove(id);
        JPH::BodyInterface& bodyInterface = system.GetBodyInterface();
        bodyInterface.RemoveBody(id);
        bodyInterface.DestroyBody(id);
        broadPhaseDirty = true;
    }
};

}  // namespace aylo::plugins::physics
