/*
** EPITECH PROJECT, 2026
** aylo
** File description:
** PhysicsWorld
*/

#pragma once

#include <cstddef>
#include <cstdint>
#include <glm/ext/vector_float2.hpp>
#include <glm/ext/vector_float3.hpp>
#include <glm/ext/vector_float4.hpp>
#include <memory>
#include <optional>
#include <span>
#include <string_view>
#include <vector>

#include "aylo/ecs/entity/Entity.hpp"
#include "aylo/ecs/resource/ResourceTraits.hpp"
#include "plugins/physics/Collider.hpp"
#include "plugins/physics/Collider3D.hpp"
#include "plugins/physics/ColliderAssets.hpp"
#include "plugins/physics/ColliderPart.hpp"
#include "plugins/physics/Export.hpp"
#include "plugins/physics/Joint.hpp"
#include "plugins/physics/Joint3D.hpp"
#include "plugins/physics/PhysicsHandle.hpp"
#include "plugins/physics/PhysicsSettings.hpp"
#include "plugins/physics/QueryFilter.hpp"
#include "plugins/physics/RigidBody.hpp"
#include "plugins/physics/Velocity.hpp"
#include "plugins/physics/Velocity3D.hpp"
#include "plugins/transform/Transform.hpp"

namespace aylo::plugins::physics {

namespace detail {
class JoltRuntime;
}  // namespace detail

/// @brief One physics world: a resource the PhysicsPlugin inserts, stepped once per fixed tick.
///
/// @details Each App (each room on a server) has its own world, stepped on the App's thread with no thread of its
/// own. Its 2D API is in world units, Y down, like Transform2D; it converts to Jolt's meters
/// (PhysicsSettings::unitsPerMeter) and axes inside. Its 3D API (the functions ending in 3D) is in metres, Y up, like
/// Transform3D, with no conversion. 2D and 3D bodies share the world but never touch, and a 2D function ignores a 3D
/// body (and the other way round). The Jolt objects live behind a pointer, so moving the resource
/// never moves what Jolt points to, and this header includes no Jolt. A moved-from world can only be destroyed or
/// assigned to.
/// @code
/// void stop(aylo::ecs::ResMut<aylo::plugins::physics::PhysicsWorld> world) { world->setGravity({0.0F, 0.0F}); }
/// @endcode
class AYLO_PLUGIN_PHYSICS_API PhysicsWorld {
  public:
    /// @brief Where a body is, as a Transform2D sees it.
    struct BodyPose {
        ecs::Entity entity;  ///< The entity the body belongs to.
        glm::vec2 position;  ///< In world units, Y down.
        float rotation;      ///< In radians, clockwise on screen.
    };
    /// @brief How fast a body moves, as a Velocity sees it.
    struct BodyVelocity {
        ecs::Entity entity;  ///< The entity the body belongs to.
        Velocity velocity;   ///< In world units and radians per second.
    };
    /// @brief A contact that started or ended during the last step, between the bodies of two entities.
    struct Contact {
        /// @brief What happened.
        enum class Kind : std::uint8_t {
            kCollisionStarted,  ///< Two solid bodies started touching.
            kCollisionEnded,    ///< They stopped.
            kTriggerEntered,    ///< A body entered a sensor: first is the sensor's entity.
            kTriggerExited,     ///< It left.
        };

        Kind kind = Kind::kCollisionStarted;  ///< What happened.
        ecs::Entity first;                    ///< The first entity: the sensor's, for a trigger.
        ecs::Entity second;                   ///< The other entity.
        ecs::Entity firstBody;         ///< The entity of the first one's body: itself, or the parent it is part of.
        ecs::Entity secondBody;        ///< The entity of the second one's body.
        glm::vec2 point{0.0F, 0.0F};   ///< Where they touched, in world units, Y down; zero for an end.
        glm::vec2 normal{0.0F, 0.0F};  ///< Unit vector from first to second, Y down; zero for an end.
        bool spatial = false;          ///< Whether it is between 3D bodies: point3D and normal3D are set.
        glm::vec3 point3D{0.0F};       ///< Between 3D bodies: where they touched, in metres; else zero.
        glm::vec3 normal3D{0.0F};      ///< Between 3D bodies: unit vector from first to second; else zero.
    };

    /// @brief Where a 3D body is, as a Transform3D sees it.
    struct BodyPose3D {
        ecs::Entity entity;  ///< The entity the body belongs to.
        glm::vec3 position;  ///< In metres.
        glm::vec4 rotation;  ///< A unit quaternion, x, y, z, w.
    };
    /// @brief How fast a 3D body moves, as a Velocity3D sees it.
    struct BodyVelocity3D {
        ecs::Entity entity;   ///< The entity the body belongs to.
        Velocity3D velocity;  ///< In metres and radians per second.
    };
    /// @brief What a 3D ray hit.
    struct RayHit3D {
        ecs::Entity entity;      ///< The hit entity: the one whose collider was hit.
        glm::vec3 point{0.0F};   ///< Where, in metres.
        glm::vec3 normal{0.0F};  ///< The surface normal there, unit, pointing out of the hit body.
        float distance = 0.0F;   ///< From the origin, in metres.
        ecs::Entity body;        ///< The entity of its body: itself, or the parent it is part of.
    };

    /// @brief What a ray or a moving shape hit.
    struct RayHit {
        ecs::Entity entity;            ///< The hit entity: the one whose collider was hit.
        glm::vec2 point{0.0F, 0.0F};   ///< Where, in world units, Y down.
        glm::vec2 normal{0.0F, 0.0F};  ///< The surface normal there, unit, pointing out of the hit body, Y down.
        float distance = 0.0F;         ///< From the origin, in world units.
        ecs::Entity body;              ///< The entity of its body: itself, or the parent it is part of.
    };

    /// @brief Builds the world, setting Jolt up if this is the process's first world.
    /// @throws exceptions::PhysicsException When unitsPerMeter is not positive or a capacity is zero.
    explicit PhysicsWorld(const PhysicsSettings& settings);
    ~PhysicsWorld();
    PhysicsWorld(const PhysicsWorld& other) = delete;
    PhysicsWorld& operator=(const PhysicsWorld& other) = delete;
    PhysicsWorld(PhysicsWorld&& other) noexcept;
    PhysicsWorld& operator=(PhysicsWorld&& other) noexcept;

    /// @return The gravity, in world units per second squared, Y down.
    [[nodiscard]] glm::vec2 getGravity() const noexcept;
    /// @return World units in one of Jolt's meters.
    [[nodiscard]] float getUnitsPerMeter() const noexcept;
    /// @return The bodies in the world.
    [[nodiscard]] std::size_t getBodyCount() const noexcept;
    /// @return The steps done since the world was built.
    [[nodiscard]] std::uint64_t getStepCount() const noexcept;
    /// @return Whether the last step ignored contacts because a capacity (maxBodyPairs, maxContactConstraints) was
    /// reached: raise it in the PhysicsSettings.
    [[nodiscard]] bool didLastStepDropContacts() const noexcept;

    /// @return The entity's body, or nothing if it has none.
    [[nodiscard]] std::optional<PhysicsHandle> findBody(ecs::Entity entity) const;
    /// @return The entity a body belongs to, or nothing if the handle names no body of this world.
    [[nodiscard]] std::optional<ecs::Entity> findEntity(PhysicsHandle handle) const;
    /// @return Where the entity's body is, in world units, Y down; nothing if it has no body.
    [[nodiscard]] std::optional<glm::vec2> getBodyPosition(ecs::Entity entity) const;
    /// @return Where the entity's body is and how it is turned; nothing if it has no body.
    [[nodiscard]] std::optional<BodyPose> getBodyPose(ecs::Entity entity) const;
    /// @return How fast the entity's body moves; nothing if it has no body.
    [[nodiscard]] std::optional<Velocity> getBodyVelocity(ecs::Entity entity) const;
    /// @return Whether the Transform2D differs from the last pose the world gave the body or read from it: gameplay
    /// moved the entity. False for an entity without a body.
    [[nodiscard]] bool isOutOfSync(ecs::Entity entity, const transform::Transform2D& transform) const;
    /// @return Whether a child's Transform2D, relative to its parent, differs from the last one rememberLocal()
    /// recorded: gameplay moved the entity. False when none was recorded, or for an entity without a body.
    [[nodiscard]] bool isLocalOutOfSync(ecs::Entity entity, const transform::Transform2D& local) const;
    /// @return Whether the Velocity differs from the last velocity the world gave the body or read from it: gameplay
    /// changed it, or the body was rebuilt or moved to a Transform2D since. False for an entity without a moving body.
    [[nodiscard]] bool isVelocityOutOfSync(ecs::Entity entity, const Velocity& velocity) const;

    /// @param gravity In world units per second squared, Y down.
    void setGravity(glm::vec2 gravity) noexcept;
    /// @return The 3D bodies' gravity, in metres per second squared, Y up.
    [[nodiscard]] glm::vec3 getGravity3D() const noexcept;
    /// @param gravity The 3D bodies' gravity, in metres per second squared, Y up.
    void setGravity3D(const glm::vec3& gravity) noexcept;

    /// @brief Advances the simulation by one step.
    /// @details Applies the forces, impulses and torques queued since the last step first, then forgets them.
    /// @param deltaSeconds The step's duration; the PhysicsPlugin passes Time::fixedDelta.
    void step(float deltaSeconds);

    /// @brief Frees the broad phase nodes of the bodies removed since the last step or release.
    /// @details Jolt only does it when it steps; a world that is never stepped (a client) calls this after changing
    /// its bodies, or its node pool runs out. Does nothing when no body came or went.
    void releaseBroadPhase();

    /// @brief Creates the entity's body from its components, replacing the one it had.
    /// @details A replaced moving body keeps its velocity. The body counts as seen by the current body pass.
    /// @param entity The entity, stored on the body to find it back from contacts.
    /// @param collider Its shape and material.
    /// @param body How it moves, or nullptr for a static body.
    /// @param at Where it is, in world units, Y down.
    /// @return The new body.
    /// @param parts The colliders of children merged into the body, in a stable order: it moves as one, and the events
    /// and the queries name the part that is touched.
    /// @throws exceptions::PhysicsException When the components are invalid or the world holds maxBodies bodies.
    PhysicsHandle createBody(ecs::Entity entity, const Collider& collider, const RigidBody* body,
                             const transform::Transform2D& at, std::span<const ColliderPart> parts = {});
    /// @brief Moves the parts of the entity's body to where @p parts puts them, keeping the body and its contacts.
    /// @return False when its body must be created again: it has none, or its parts are not these colliders.
    [[nodiscard]] bool syncParts(ecs::Entity entity, std::span<const ColliderPart> parts);
    /// @brief Destroys the entity's body.
    /// @return Whether it had one.
    bool destroyBody(ecs::Entity entity);

    /// @brief Starts a body pass: the bodies that are not touched or created before endBodyPass() are destroyed.
    /// @details This is how bodies follow despawned entities and removed Colliders, which the ECS does not report: the
    /// physics plugin touches every entity that still has a Collider and a Transform2D, once per tick.
    void beginBodyPass() noexcept;
    /// @brief Marks the entity's body as seen by the current body pass.
    /// @param entity The entity, which still has a Collider and a Transform2D.
    /// @param hasRigidBody Whether it has a RigidBody now.
    /// @return False when its body must be created: it has none, or it gained or lost its RigidBody since.
    [[nodiscard]] bool touchBody(ecs::Entity entity, bool hasRigidBody) noexcept;
    /// @brief Ends the body pass: destroys the bodies it did not see.
    /// @return The entities whose body was destroyed.
    std::vector<ecs::Entity> endBodyPass();

    /// @return The joints that hold two bodies, or a body and the world, 2D and 3D: a joint whose body is missing does
    /// not count.
    [[nodiscard]] std::size_t getJointCount() const noexcept;
    /// @brief Starts a joint pass: the joints that are not set before endJointPass() are removed.
    /// @details As the body pass, this is how joints follow the entities that lost theirs; run it after the bodies are
    /// created and placed, since a joint is made where they are.
    void beginJointPass() noexcept;
    /// @brief Makes the joint of an entity's 2D body what the component says.
    /// @details Does nothing when nothing changed. Until both bodies exist the joint waits; when one goes away, the
    /// joint is removed at once and waits again. Limits out of order or out of range are put right, and an axis
    /// without a length is the default one. A joint of an entity to itself holds nothing.
    /// @return False when the entity it was connected to is gone and the ECS cleared the reference: the joint is
    /// removed instead of being tied to the world, and its component is to be removed too.
    [[nodiscard]] bool setJoint(ecs::Entity owner, const Joint& joint);
    /// @brief Makes the joint of an entity's 3D body what the component says, as setJoint().
    [[nodiscard]] bool setJoint3D(ecs::Entity owner, const Joint3D& joint);
    /// @brief Ends the joint pass: removes the joints it did not set.
    void endJointPass();

    /// @brief Puts an entity in a group whose bodies never touch each other: the parts of a ragdoll.
    /// @details It lasts while the entity has a body, whatever rebuilds it, and may be given before it has one; the
    /// body pass forgets the entities without a body. Queries see the bodies as before.
    /// @param group What the group is named after; null takes the entity out of its group.
    void setCollisionGroup(ecs::Entity entity, ecs::Entity group);

    /// @brief Moves a kinematic body to the entity's Transform2D during the next step.
    /// @details Gives the body the velocity that reaches the Transform2D in deltaSeconds, so it pushes the dynamic
    /// bodies on its way instead of passing through them; called every tick, it stops when the Transform2D stops. Its
    /// Velocity counts as out of sync afterwards, so setVelocity() gives it back. Does nothing for an entity without a
    /// kinematic body.
    void moveKinematic(ecs::Entity entity, const transform::Transform2D& transform, float deltaSeconds);
    /// @brief Puts the entity's body at its Transform2D at once, waking it up: a respawn, a moved wall.
    /// @details Keeps the body's velocity. Does nothing for an entity without a body.
    void teleport(ecs::Entity entity, const transform::Transform2D& transform);
    /// @brief Records the pose isOutOfSync() compares to, without moving the body: the pose a child's Transform2D gives
    /// back, which can differ from the body's by a rounding. Does nothing for an entity without a body.
    void rememberPose(ecs::Entity entity, const transform::Transform2D& pose);
    /// @brief Records a child's Transform2D, relative to its parent, for isLocalOutOfSync(). Does nothing for an entity
    /// without a body.
    void rememberLocal(ecs::Entity entity, const transform::Transform2D& local);
    /// @brief Sets how fast the entity's body moves, waking it up when the velocity is not zero.
    /// @details An axis the body cannot move along (RigidBody::fixedRotation) stays at zero. Does nothing for an entity
    /// without a dynamic or kinematic body.
    void setVelocity(ecs::Entity entity, const Velocity& velocity);

    /// @brief Pushes the entity's body during the next step: a thrust, a wind.
    /// @details Queued, applied by step(), then forgotten: call it every tick to keep pushing. Does nothing to an
    /// entity without a dynamic body at the next step.
    /// @param force In kilogram world units per second squared, Y down.
    void applyForce(ecs::Entity entity, glm::vec2 force);
    /// @brief Changes the entity's body's velocity at once, at the next step: a jump, a knock-back, a recoil.
    /// @details Queued, applied by step() before it integrates. Does nothing to an entity without a dynamic body at the
    /// next step.
    /// @param impulse In kilogram world units per second, Y down: divided by the mass, the change of velocity.
    void applyImpulse(ecs::Entity entity, glm::vec2 impulse);
    /// @brief Turns the entity's body during the next step.
    /// @details Queued, applied by step(), then forgotten. Does nothing to an entity without a dynamic body at the next
    /// step, or whose RigidBody has fixedRotation.
    /// @param torque In kilogram square world units per second squared, clockwise on screen.
    void applyTorque(ecs::Entity entity, float torque);

    /// @brief Reads the bodies the last step moved, for their Transforms.
    /// @details The dynamic bodies and the kinematic ones moving at their velocity, not those moveKinematic() moved to
    /// their Transform2D. Only the bodies Jolt keeps active, and only those whose pose changed: sleeping bodies never
    /// mark their Transform2D as changed, so replication does not send them. Each pose is remembered, so isOutOfSync()
    /// does not take the Transform2D written from it for a move by gameplay.
    [[nodiscard]] std::vector<BodyPose> collectMovedBodies();
    /// @brief Reads the dynamic bodies whose velocity the last step changed, for their Velocity.
    /// @details Only the bodies Jolt keeps active. Each velocity is remembered, so isVelocityOutOfSync() does not take
    /// the Velocity written from it for a change by gameplay.
    [[nodiscard]] std::vector<BodyVelocity> collectChangedVelocities();
    /// @brief Takes the contacts the steps reported since the last call: one start and one end per pair of colliders,
    /// whatever the number of contact points.
    /// @details A pair whose body was destroyed (entity despawned, collider removed, body rebuilt) reports no end.
    [[nodiscard]] std::vector<Contact> takeContacts();

    /// @brief Casts a ray and returns the closest body it hits.
    /// @details Reads the world as of the last step, plus the bodies created since. A ray starting inside a body hits
    /// it at distance 0.
    /// @param origin Where the ray starts, in world units, Y down.
    /// @param direction Where it goes, Y down; normalized here, so its length does not matter.
    /// @param maxDistance How far it goes, in world units.
    /// @param filter Which bodies it sees.
    /// @return The closest hit, or nothing.
    [[nodiscard]] std::optional<RayHit> raycast(glm::vec2 origin, glm::vec2 direction, float maxDistance,
                                                const QueryFilter& filter = {}) const;
    /// @brief Casts a ray and returns every collider it hits, closest first: one hit per collider.
    [[nodiscard]] std::vector<RayHit> raycastAll(glm::vec2 origin, glm::vec2 direction, float maxDistance,
                                                 const QueryFilter& filter = {}) const;
    /// @brief Sweeps a shape along a direction and returns the first body it would touch.
    /// @param shape The shape to sweep: only its shape fields are read (shape, size, radius, halfHeight, offset).
    /// @param from Where the shape starts, in world units, Y down.
    /// @param direction Where it goes, Y down; normalized here.
    /// @param maxDistance How far it goes, in world units.
    /// @param filter Which bodies it sees.
    /// @return The first hit, its distance being how far the shape travels before touching; or nothing.
    /// @throws exceptions::PhysicsException When the shape is invalid (as for a Collider).
    [[nodiscard]] std::optional<RayHit> shapeCast(const Collider& shape, glm::vec2 from, glm::vec2 direction,
                                                  float maxDistance, const QueryFilter& filter = {}) const;
    /// @brief Lists the entities whose bodies overlap a shape placed somewhere: one entry per entity.
    /// @param shape The shape: only its shape fields are read.
    /// @param at Where it is, in world units, Y down.
    /// @param filter Which bodies it sees.
    /// @throws exceptions::PhysicsException When the shape is invalid (as for a Collider).
    [[nodiscard]] std::vector<ecs::Entity> overlap(const Collider& shape, glm::vec2 at,
                                                   const QueryFilter& filter = {}) const;

    /// @name 3D bodies
    /// The 3D family's functions, the 2D ones' counterparts: in metres, Y up, rotations as quaternions (x, y, z, w).
    /// @{

    /// @brief Creates the entity's 3D body from its components, replacing the body it had (of either family).
    /// @param geometry For a mesh or a height field, the entry of its Collider3D::asset, read (ColliderAssets::read());
    /// null when there is none. Read during the call only; its triangles are shared by the bodies that use it.
    /// @throws exceptions::PhysicsException When the components are invalid (a dynamic mesh, a geometry that is missing
    /// or could not be read) or the world holds maxBodies bodies.
    PhysicsHandle createBody3D(ecs::Entity entity, const Collider3D& collider, const RigidBody* body,
                               const transform::Transform3D& at, const ColliderAssets::Entry* geometry = nullptr,
                               std::span<const ColliderPart3D> parts = {});
    /// @brief Moves the parts of the entity's 3D body, as syncParts().
    [[nodiscard]] bool syncParts3D(ecs::Entity entity, std::span<const ColliderPart3D> parts);
    /// @brief Leaves an entity without a body in the current body pass, because its components cannot make one.
    /// @return Whether the reason is new for this entity, to report it once.
    bool refuseBody3D(ecs::Entity entity, std::string_view reason);
    /// @brief Marks the entity's 3D body as seen by the current body pass, as touchBody().
    /// @return False when its body must be created: it has none, its body is a 2D one, or it gained or lost its
    /// RigidBody since.
    [[nodiscard]] bool touchBody3D(ecs::Entity entity, bool hasRigidBody) noexcept;
    /// @return Where the entity's 3D body is and how it is turned; nothing if it has no 3D body.
    [[nodiscard]] std::optional<BodyPose3D> getBodyPose3D(ecs::Entity entity) const;
    /// @return How fast the entity's 3D body moves; nothing if it has no 3D body.
    [[nodiscard]] std::optional<Velocity3D> getBodyVelocity3D(ecs::Entity entity) const;
    /// @return Whether the Transform3D differs from the last pose the world gave the 3D body or read from it.
    [[nodiscard]] bool isOutOfSync3D(ecs::Entity entity, const transform::Transform3D& transform) const;
    /// @return Whether the Velocity3D differs from the last one the world gave the moving 3D body or read from it.
    [[nodiscard]] bool isVelocityOutOfSync3D(ecs::Entity entity, const Velocity3D& velocity) const;
    /// @brief Moves a kinematic 3D body to the Transform3D during the next step, as moveKinematic().
    void moveKinematic3D(ecs::Entity entity, const transform::Transform3D& transform, float deltaSeconds);
    /// @brief Puts the entity's 3D body at its Transform3D at once, waking it up, as teleport().
    void teleport3D(ecs::Entity entity, const transform::Transform3D& transform);
    /// @brief Sets how fast the entity's moving 3D body moves, as setVelocity(); an axis it cannot turn around
    /// (fixedRotation) stays at zero.
    void setVelocity3D(ecs::Entity entity, const Velocity3D& velocity);
    /// @brief Pushes the entity's dynamic 3D body during the next step, as applyForce(). @param force In newtons.
    void applyForce3D(ecs::Entity entity, const glm::vec3& force);
    /// @brief Changes the entity's dynamic 3D body's velocity at the next step, as applyImpulse().
    /// @param impulse In kilogram metres per second.
    void applyImpulse3D(ecs::Entity entity, const glm::vec3& impulse);
    /// @brief Turns the entity's dynamic 3D body during the next step, as applyTorque().
    /// @param torque In newton metres, around each world axis.
    void applyTorque3D(ecs::Entity entity, const glm::vec3& torque);
    /// @brief Reads the 3D bodies the last step moved, for their Transform3D, as collectMovedBodies().
    [[nodiscard]] std::vector<BodyPose3D> collectMovedBodies3D();
    /// @brief Reads the dynamic 3D bodies whose velocity the last step changed, as collectChangedVelocities().
    [[nodiscard]] std::vector<BodyVelocity3D> collectChangedVelocities3D();
    /// @brief Casts a ray among the 3D bodies and returns the closest one it hits, as raycast().
    /// @param origin Where the ray starts, in metres.
    /// @param direction Where it goes; normalized here.
    /// @param maxDistance How far it goes, in metres.
    /// @param filter Which bodies it sees.
    [[nodiscard]] std::optional<RayHit3D> raycast3D(const glm::vec3& origin, const glm::vec3& direction,
                                                    float maxDistance, const QueryFilter& filter = {}) const;
    /// @brief Casts a ray among the 3D bodies and returns every collider it hits, closest first: one hit per collider.
    [[nodiscard]] std::vector<RayHit3D> raycastAll3D(const glm::vec3& origin, const glm::vec3& direction,
                                                     float maxDistance, const QueryFilter& filter = {}) const;
    /// @brief Sweeps a 3D shape along a direction among the 3D bodies and returns the first it would touch, as
    /// shapeCast(). The shape keeps its rotation along the sweep.
    /// @param shape The shape to sweep: only its shape fields are read (shape, size, radius, halfHeight, offset).
    /// @param from Where the shape starts (its Transform3D's position), in metres.
    /// @param rotation How it is turned, a quaternion x, y, z, w (normalized here; zero is the identity).
    /// @param direction Where it goes; normalized here, so its length does not matter.
    /// @param maxDistance How far it goes, in metres.
    /// @param filter Which bodies it sees.
    /// @return The first hit, its distance being how far the shape travels before touching (0 if it starts inside a
    /// body); or nothing.
    /// @throws exceptions::PhysicsException When the shape is invalid (as for a Collider3D).
    [[nodiscard]] std::optional<RayHit3D> shapeCast3D(const Collider3D& shape, const glm::vec3& from,
                                                      const glm::vec4& rotation, const glm::vec3& direction,
                                                      float maxDistance, const QueryFilter& filter = {}) const;
    /// @brief Lists the entities whose 3D bodies overlap a 3D shape placed somewhere, as overlap(): one per entity.
    /// @param shape The shape: only its shape fields are read.
    /// @param at Where it is (its Transform3D's position), in metres.
    /// @param rotation How it is turned, a quaternion x, y, z, w (normalized here; zero is the identity).
    /// @param filter Which bodies it sees.
    /// @throws exceptions::PhysicsException When the shape is invalid (as for a Collider3D).
    [[nodiscard]] std::vector<ecs::Entity> overlap3D(const Collider3D& shape, const glm::vec3& at,
                                                     const glm::vec4& rotation, const QueryFilter& filter = {}) const;
    /// @}

  private:
    struct Impl;

    std::shared_ptr<const detail::JoltRuntime> _runtime;  ///< Keeps Jolt set up while the world lives.
    std::unique_ptr<Impl> _impl;                          ///< The Jolt objects, at a stable address.
};
AYLO_ECS_RESOURCE(PhysicsWorld, "aylo.PhysicsWorld");

}  // namespace aylo::plugins::physics
