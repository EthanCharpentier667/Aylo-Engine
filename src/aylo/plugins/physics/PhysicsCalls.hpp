/*
** EPITECH PROJECT, 2026
** aylo
** File description:
** PhysicsCalls
*/

#pragma once

#include <cstdint>
#include <glm/ext/vector_float2.hpp>
#include <glm/ext/vector_float3.hpp>
#include <glm/ext/vector_float4.hpp>
#include <string_view>
#include <vector>

#include "aylo/ecs/app/App.hpp"
#include "aylo/ecs/app/PluginRegistry.hpp"
#include "aylo/ecs/call/CallTraits.hpp"
#include "aylo/ecs/entity/Entity.hpp"
#include "aylo/ecs/type/String.hpp"
#include "core/asset/AssetId.hpp"
#include "plugins/AssetIdReflection.hpp"  // IWYU pragma: keep
#include "plugins/GlmReflection.hpp"      // IWYU pragma: keep
#include "plugins/physics/Collider.hpp"
#include "plugins/physics/Collider3D.hpp"

namespace aylo::plugins::physics {

inline constexpr std::string_view kRaycastCall = "aylo.physics.raycast";            ///< PhysicsWorld::raycast().
inline constexpr std::string_view kShapeCastCall = "aylo.physics.shapeCast";        ///< PhysicsWorld::shapeCast().
inline constexpr std::string_view kOverlapCall = "aylo.physics.overlap";            ///< PhysicsWorld::overlap().
inline constexpr std::string_view kMoveAndSlideCall = "aylo.physics.moveAndSlide";  ///< moveAndSlide() an entity.
inline constexpr std::string_view kApplyForceCall = "aylo.physics.applyForce";      ///< PhysicsWorld::applyForce().
inline constexpr std::string_view kApplyImpulseCall = "aylo.physics.applyImpulse";  ///< PhysicsWorld::applyImpulse().
inline constexpr std::string_view kApplyTorqueCall = "aylo.physics.applyTorque";    ///< PhysicsWorld::applyTorque().
inline constexpr std::string_view kSetGravityCall = "aylo.physics.setGravity";      ///< PhysicsWorld::setGravity().
inline constexpr std::string_view kRaycast3DCall = "aylo.physics.raycast3D";        ///< PhysicsWorld::raycast3D().
inline constexpr std::string_view kApplyForce3DCall = "aylo.physics.applyForce3D";  ///< PhysicsWorld::applyForce3D().
inline constexpr std::string_view kApplyImpulse3DCall =
    "aylo.physics.applyImpulse3D";  ///< PhysicsWorld::applyImpulse3D().
inline constexpr std::string_view kApplyTorque3DCall =
    "aylo.physics.applyTorque3D";                                                   ///< PhysicsWorld::applyTorque3D().
inline constexpr std::string_view kSetGravity3DCall = "aylo.physics.setGravity3D";  ///< PhysicsWorld::setGravity3D().
inline constexpr std::string_view kShapeCast3DCall = "aylo.physics.shapeCast3D";    ///< PhysicsWorld::shapeCast3D().
inline constexpr std::string_view kOverlap3DCall = "aylo.physics.overlap3D";        ///< PhysicsWorld::overlap3D().
inline constexpr std::string_view kMoveAndSlide3DCall =
    "aylo.physics.moveAndSlide3D";  ///< moveAndSlide3D() an entity: a character controller.
inline constexpr std::string_view kLoadColliderCall = "aylo.physics.loadCollider";  ///< ColliderAssets::load().
inline constexpr std::string_view kAddHeightsCall = "aylo.physics.addHeights";      ///< ColliderAssets::add().

/// @brief The arguments of `aylo.physics.raycast`: a ray and the QueryFilter of the bodies it sees.
struct RaycastArguments {
    glm::vec2 origin{0.0F, 0.0F};     ///< Where the ray starts, in world units, Y down.
    glm::vec2 direction{1.0F, 0.0F};  ///< Where it goes, Y down; its length does not matter.
    float maxDistance{0.0F};          ///< How far it goes, in world units.
    std::uint32_t mask{kAllLayers};   ///< QueryFilter::mask: the categories it sees.
    ecs::Entity ignore;               ///< QueryFilter::ignore: an entity to skip; null skips none.
    bool includeSensors{false};       ///< QueryFilter::includeSensors.
};
AYLO_ECS_CALL_DATA(RaycastArguments, "aylo.physics.RaycastArguments", origin, direction, maxDistance, mask, ignore,
                   includeSensors);

/// @brief The arguments of `aylo.physics.shapeCast`: a shape, named by Collider's shape fields, swept along a
/// direction.
struct ShapeCastArguments {
    ShapeType shape{ShapeType::kBox};  ///< Collider::shape: "box", "circle" or "capsule" in a script.
    glm::vec2 size{32.0F, 32.0F};      ///< Collider::size.
    float radius{16.0F};               ///< Collider::radius.
    float halfHeight{16.0F};           ///< Collider::halfHeight.
    glm::vec2 offset{0.0F, 0.0F};      ///< Collider::offset.
    glm::vec2 from{0.0F, 0.0F};        ///< Where the shape starts, in world units, Y down.
    glm::vec2 direction{1.0F, 0.0F};   ///< Where it goes, Y down; its length does not matter.
    float maxDistance{0.0F};           ///< How far it goes, in world units.
    std::uint32_t mask{kAllLayers};    ///< QueryFilter::mask.
    ecs::Entity ignore;                ///< QueryFilter::ignore; null skips none.
    bool includeSensors{false};        ///< QueryFilter::includeSensors.
};
AYLO_ECS_CALL_DATA(ShapeCastArguments, "aylo.physics.ShapeCastArguments", shape, size, radius, halfHeight, offset, from,
                   direction, maxDistance, mask, ignore, includeSensors);

/// @brief The result of `aylo.physics.raycast` and `aylo.physics.shapeCast`: PhysicsWorld::RayHit, and whether
/// there is one.
struct HitResult {
    bool hit{false};               ///< Whether something was hit; the other fields are zero when not.
    ecs::Entity entity;            ///< The hit entity: the one whose collider was hit.
    glm::vec2 point{0.0F, 0.0F};   ///< Where, in world units, Y down.
    glm::vec2 normal{0.0F, 0.0F};  ///< The surface normal there, pointing out of the hit body, Y down.
    float distance{0.0F};          ///< How far the ray or the shape went before the hit, in world units.
    ecs::Entity body;              ///< The entity of its body: itself, or the parent it is part of.
};
AYLO_ECS_CALL_DATA(HitResult, "aylo.physics.HitResult", hit, entity, point, normal, distance, body);

/// @brief The arguments of `aylo.physics.overlap`: a shape, named by Collider's shape fields, placed somewhere.
struct OverlapArguments {
    ShapeType shape{ShapeType::kBox};  ///< Collider::shape: "box", "circle" or "capsule" in a script.
    glm::vec2 size{32.0F, 32.0F};      ///< Collider::size.
    float radius{16.0F};               ///< Collider::radius.
    float halfHeight{16.0F};           ///< Collider::halfHeight.
    glm::vec2 offset{0.0F, 0.0F};      ///< Collider::offset.
    glm::vec2 at{0.0F, 0.0F};          ///< Where the shape is, in world units, Y down.
    std::uint32_t mask{kAllLayers};    ///< QueryFilter::mask.
    ecs::Entity ignore;                ///< QueryFilter::ignore; null skips none.
    bool includeSensors{false};        ///< QueryFilter::includeSensors.
};
AYLO_ECS_CALL_DATA(OverlapArguments, "aylo.physics.OverlapArguments", shape, size, radius, halfHeight, offset, at, mask,
                   ignore, includeSensors);

/// @brief The result of `aylo.physics.overlap`: call data holds no list, so it gives how many entities overlap and
/// one of them.
struct OverlapResult {
    std::uint32_t count{0};  ///< How many entities overlap the shape.
    ecs::Entity first;       ///< One of them, null when there is none.
};
AYLO_ECS_CALL_DATA(OverlapResult, "aylo.physics.OverlapResult", count, first);

/// @brief The arguments of `aylo.physics.moveAndSlide`: moves an entity's Collider, as moveAndSlide() with an entity.
struct MoveAndSlideArguments {
    ecs::Entity entity;           ///< The entity that moves: its Collider is the shape and its mask the filter.
    glm::vec2 from{0.0F, 0.0F};   ///< Where it starts (its Transform2D's position), in world units, Y down.
    glm::vec2 delta{0.0F, 0.0F};  ///< How far it would move without obstacles, in world units, Y down.
    float skin{0.5F};             ///< SlideSettings::skin.
    std::uint32_t maxSlides{4U};  ///< SlideSettings::maxSlides.
};
AYLO_ECS_CALL_DATA(MoveAndSlideArguments, "aylo.physics.MoveAndSlideArguments", entity, from, delta, skin, maxSlides);

/// @brief The result of `aylo.physics.moveAndSlide`.
struct MoveAndSlideResult {
    glm::vec2 position{0.0F, 0.0F};  ///< Where the entity ends, in world units, Y down.
};
AYLO_ECS_CALL_DATA(MoveAndSlideResult, "aylo.physics.MoveAndSlideResult", position);

/// @brief The arguments of `aylo.physics.applyForce` and `aylo.physics.applyImpulse`.
struct PushArguments {
    ecs::Entity entity;           ///< The entity, with a dynamic RigidBody.
    glm::vec2 value{0.0F, 0.0F};  ///< The force or the impulse, in world units, Y down.
};
AYLO_ECS_CALL_DATA(PushArguments, "aylo.physics.PushArguments", entity, value);

/// @brief The arguments of `aylo.physics.applyTorque`.
struct TorqueArguments {
    ecs::Entity entity;  ///< The entity, with a dynamic RigidBody.
    float torque{0.0F};  ///< The torque, clockwise on screen.
};
AYLO_ECS_CALL_DATA(TorqueArguments, "aylo.physics.TorqueArguments", entity, torque);

/// @brief The arguments of `aylo.physics.setGravity`.
struct GravityArguments {
    glm::vec2 gravity{0.0F, 0.0F};  ///< The new gravity, in world units per second squared, Y down.
};
AYLO_ECS_CALL_DATA(GravityArguments, "aylo.physics.GravityArguments", gravity);

/// @brief The arguments of `aylo.physics.raycast3D`: a ray among the 3D bodies and the QueryFilter of those it sees.
struct Raycast3DArguments {
    glm::vec3 origin{0.0F};                  ///< Where the ray starts, in metres.
    glm::vec3 direction{0.0F, 0.0F, -1.0F};  ///< Where it goes; its length does not matter.
    float maxDistance{0.0F};                 ///< How far it goes, in metres.
    std::uint32_t mask{kAllLayers};          ///< QueryFilter::mask: the categories it sees.
    ecs::Entity ignore;                      ///< QueryFilter::ignore: an entity to skip; null skips none.
    bool includeSensors{false};              ///< QueryFilter::includeSensors.
};
AYLO_ECS_CALL_DATA(Raycast3DArguments, "aylo.physics.Raycast3DArguments", origin, direction, maxDistance, mask, ignore,
                   includeSensors);

/// @brief The result of `aylo.physics.raycast3D`: PhysicsWorld::RayHit3D, and whether there is one.
struct Hit3DResult {
    bool hit{false};         ///< Whether something was hit; the other fields are zero when not.
    ecs::Entity entity;      ///< The hit entity: the one whose collider was hit.
    glm::vec3 point{0.0F};   ///< Where, in metres.
    glm::vec3 normal{0.0F};  ///< The surface normal there, pointing out of the hit body.
    float distance{0.0F};    ///< How far the ray went before the hit, in metres.
    ecs::Entity body;        ///< The entity of its body: itself, or the parent it is part of.
};
AYLO_ECS_CALL_DATA(Hit3DResult, "aylo.physics.Hit3DResult", hit, entity, point, normal, distance, body);

/// @brief The arguments of `aylo.physics.applyForce3D`, `applyImpulse3D` and `applyTorque3D`.
struct Push3DArguments {
    ecs::Entity entity;     ///< The entity, with a dynamic RigidBody and a Collider3D.
    glm::vec3 value{0.0F};  ///< The force (newtons), impulse (kg m/s) or torque (N m, around the world axes).
};
AYLO_ECS_CALL_DATA(Push3DArguments, "aylo.physics.Push3DArguments", entity, value);

/// @brief The arguments of `aylo.physics.setGravity3D`.
struct Gravity3DArguments {
    glm::vec3 gravity{0.0F, -9.81F, 0.0F};  ///< The 3D bodies' new gravity, in metres per second squared, Y up.
};
AYLO_ECS_CALL_DATA(Gravity3DArguments, "aylo.physics.Gravity3DArguments", gravity);

/// @brief The arguments of `aylo.physics.shapeCast3D`: a 3D shape (the shape fields of a Collider3D), where it starts,
/// how it is turned, where it goes, and the QueryFilter of the bodies it sees.
struct ShapeCast3DArguments {
    Shape3DType shape{Shape3DType::kBox};        ///< Collider3D::shape.
    glm::vec3 size{1.0F};                        ///< Collider3D::size.
    float radius{0.5F};                          ///< Collider3D::radius.
    float halfHeight{0.5F};                      ///< Collider3D::halfHeight.
    glm::vec3 offset{0.0F};                      ///< Collider3D::offset.
    glm::vec3 from{0.0F};                        ///< Where the shape starts, in metres.
    glm::vec4 rotation{0.0F, 0.0F, 0.0F, 1.0F};  ///< How it is turned, a quaternion x, y, z, w: none by default.
    glm::vec3 direction{0.0F, 0.0F, -1.0F};      ///< Where it goes; its length does not matter.
    float maxDistance{0.0F};                     ///< How far it goes, in metres.
    std::uint32_t mask{kAllLayers};              ///< QueryFilter::mask.
    ecs::Entity ignore;                          ///< QueryFilter::ignore; null skips none.
    bool includeSensors{false};                  ///< QueryFilter::includeSensors.
};
AYLO_ECS_CALL_DATA(ShapeCast3DArguments, "aylo.physics.ShapeCast3DArguments", shape, size, radius, halfHeight, offset,
                   from, rotation, direction, maxDistance, mask, ignore, includeSensors);

/// @brief The arguments of `aylo.physics.overlap3D`: a 3D shape placed somewhere and the QueryFilter of the bodies it
/// sees. The result is an OverlapResult.
struct Overlap3DArguments {
    Shape3DType shape{Shape3DType::kBox};        ///< Collider3D::shape.
    glm::vec3 size{1.0F};                        ///< Collider3D::size.
    float radius{0.5F};                          ///< Collider3D::radius.
    float halfHeight{0.5F};                      ///< Collider3D::halfHeight.
    glm::vec3 offset{0.0F};                      ///< Collider3D::offset.
    glm::vec3 at{0.0F};                          ///< Where the shape is, in metres.
    glm::vec4 rotation{0.0F, 0.0F, 0.0F, 1.0F};  ///< How it is turned, a quaternion x, y, z, w: none by default.
    std::uint32_t mask{kAllLayers};              ///< QueryFilter::mask.
    ecs::Entity ignore;                          ///< QueryFilter::ignore; null skips none.
    bool includeSensors{false};                  ///< QueryFilter::includeSensors.
};
AYLO_ECS_CALL_DATA(Overlap3DArguments, "aylo.physics.Overlap3DArguments", shape, size, radius, halfHeight, offset, at,
                   rotation, mask, ignore, includeSensors);

/// @brief The arguments of `aylo.physics.moveAndSlide3D`: the entity whose Collider3D moves, and Slide3DSettings.
struct MoveAndSlide3DArguments {
    ecs::Entity entity;           ///< The entity that moves: its Collider3D is the shape and its mask the filter.
    glm::vec3 from{0.0F};         ///< Where it starts (its Transform3D's position), in metres.
    glm::vec3 delta{0.0F};        ///< How far it would move without obstacles, in metres, the gravity included.
    float skin{0.02F};            ///< Slide3DSettings::skin.
    std::uint32_t maxSlides{4U};  ///< Slide3DSettings::maxSlides.
    float stepHeight{0.0F};       ///< Slide3DSettings::stepHeight.
    float maxSlope{45.0F};        ///< Slide3DSettings::maxSlope, in degrees.
};
AYLO_ECS_CALL_DATA(MoveAndSlide3DArguments, "aylo.physics.MoveAndSlide3DArguments", entity, from, delta, skin,
                   maxSlides, stepHeight, maxSlope);

/// @brief The result of `aylo.physics.moveAndSlide3D`: Slide3DResult.
struct MoveAndSlide3DResult {
    glm::vec3 position{0.0F};      ///< Where the entity ends, in metres.
    bool grounded{false};          ///< Whether it stands on ground no steeper than maxSlope.
    glm::vec3 groundNormal{0.0F};  ///< That ground's normal; zero when not grounded.
    ecs::Entity ground;            ///< The entity it stands on; null when not grounded.
    ecs::Entity groundBody;        ///< The entity of its body: itself, or the parent it is part of.
};
AYLO_ECS_CALL_DATA(MoveAndSlide3DResult, "aylo.physics.MoveAndSlide3DResult", position, grounded, groundNormal, ground,
                   groundBody);

/// @brief The arguments of `aylo.physics.loadCollider`: asks for the geometry of a mesh or height field collider.
struct LoadColliderArguments {
    ecs::String path;  ///< The model (`.gltf`, `.glb`, `.fbx`, `.obj`) or the image, from the assets folder.
};
AYLO_ECS_CALL_DATA(LoadColliderArguments, "aylo.physics.LoadColliderArguments", path);

/// @brief The arguments of `aylo.physics.addHeights`: a height field made by the game (ColliderHeights).
struct AddHeightsArguments {
    ecs::String name;             ///< Its name: the same on the server and the client, for the same id.
    std::uint32_t columns{0};     ///< ColliderHeights::columns; the rows follow from the number of heights.
    std::vector<double> heights;  ///< ColliderHeights::heights.
};
AYLO_ECS_CALL_DATA(AddHeightsArguments, "aylo.physics.AddHeightsArguments", name, columns, heights);

/// @brief The result of `aylo.physics.loadCollider` and `aylo.physics.addHeights`.
struct ColliderAssetResult {
    core::asset::AssetId asset;  ///< For Collider3D::asset.
};
AYLO_ECS_CALL_DATA(ColliderAssetResult, "aylo.physics.ColliderAssetResult", asset);

/// @brief Registers the physics engine calls on @p app, for scripts, on the `aylo.PhysicsWorld` resource: the scene
/// queries (`raycast`, `shapeCast`, `overlap`), `moveAndSlide`, the body pushes (`applyForce`, `applyImpulse`,
/// `applyTorque`), `setGravity`, and their 3D counterparts (`raycast3D`, `applyForce3D`, `applyImpulse3D`,
/// `applyTorque3D`, `setGravity3D`, `shapeCast3D`, `overlap3D`, `moveAndSlide3D`), and the
/// geometry of the colliders on `aylo.ColliderAssets` (`loadCollider`, `addHeights`). A body's velocity and position
/// are set by writing its Velocity and Transform2D. Called by the PhysicsPlugin.
void addPhysicsCalls(ecs::App& app);

/// @brief Registers the plugin's forms on @p registry: `engine.physics`, one form per call above, for a system's `run`,
/// `engine.assets.collider` and `engine.assets.heightfield` (PhysicsForms.luau). Its library does it on every side, and
/// so does building the plugin, for a program without libraries.
void addPhysicsForms(ecs::PluginRegistry& registry);

}  // namespace aylo::plugins::physics
