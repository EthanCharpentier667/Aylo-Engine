/*
** EPITECH PROJECT, 2026
** aylo
** File description:
** JointTests
*/

#include <gtest/gtest.h>

#include <cmath>
#include <cstddef>
#include <glm/ext/vector_float2.hpp>
#include <glm/ext/vector_float3.hpp>
#include <glm/geometric.hpp>

#include "aylo/ecs/app/App.hpp"
#include "aylo/ecs/command/Commands.hpp"
#include "aylo/ecs/component/Components.hpp"
#include "aylo/ecs/entity/Entity.hpp"
#include "aylo/ecs/hierarchy/Children.hpp"
#include "aylo/ecs/schedule/Phase.hpp"
#include "aylo/ecs/time/Time.hpp"
#include "aylo/ecs/world/World.hpp"
#include "plugins/capsule/Capsule.hpp"
#include "plugins/capsule/CapsuleSpawn.hpp"
#include "plugins/capsule/Capsules.hpp"
#include "plugins/capsule/format/CapsuleText.hpp"
#include "plugins/physics/Collider.hpp"
#include "plugins/physics/Collider3D.hpp"
#include "plugins/physics/Joint.hpp"
#include "plugins/physics/Joint3D.hpp"
#include "plugins/physics/PhysicsPlugin.hpp"
#include "plugins/physics/PhysicsSettings.hpp"
#include "plugins/physics/PhysicsWorld.hpp"
#include "plugins/physics/RigidBody.hpp"
#include "plugins/physics/Velocity.hpp"
#include "plugins/physics/Velocity3D.hpp"
#include "plugins/transform/Transform.hpp"
#include "plugins/transform/TransformPlugin.hpp"

using aylo::ecs::Entity;
using aylo::plugins::physics::BodyType;
using aylo::plugins::physics::Collider;
using aylo::plugins::physics::Collider3D;
using aylo::plugins::physics::Joint;
using aylo::plugins::physics::Joint3D;
using aylo::plugins::physics::Joint3DType;
using aylo::plugins::physics::JointType;
using aylo::plugins::physics::PhysicsPlugin;
using aylo::plugins::physics::PhysicsSettings;
using aylo::plugins::physics::PhysicsWorld;
using aylo::plugins::physics::RigidBody;
using aylo::plugins::physics::Velocity;
using aylo::plugins::physics::Velocity3D;
using aylo::plugins::transform::Transform2D;
using aylo::plugins::transform::Transform3D;

namespace {
constexpr int kSecond = 60;          ///< Ticks in a second.
constexpr float kSlack = 0.05F;      ///< How far a solved joint may be from its exact place, in metres or radians.
constexpr float kPixelSlack = 2.0F;  ///< The same in 2D world units.
constexpr float kMetre = 100.0F;     ///< World units in one of Jolt's metres.

/// @brief An App with the physics, ticked by hand one fixed step at a time. No 2D gravity unless given.
class JointApp {
  public:
    explicit JointApp(glm::vec2 gravity = {0.0F, 0.0F}, glm::vec3 gravity3D = {0.0F, 0.0F, 0.0F}) {
        _app.addPlugin(aylo::plugins::transform::TransformPlugin{});
        _app.addPlugin(PhysicsPlugin{PhysicsSettings{.gravity = gravity,
                                                     .gravity3D = gravity3D,
                                                     .unitsPerMeter = kMetre,
                                                     .maxBodies = 32,
                                                     .maxBodyPairs = 64,
                                                     .maxContactConstraints = 64,
                                                     .tempAllocatorBytes = 1024 * 1024}});
        _app.getWorld().getResources().insert(aylo::ecs::Time{.fixedDelta = 1.0F / kSecond});
    }

    [[nodiscard]] aylo::ecs::World& world() noexcept { return _app.getWorld(); }
    [[nodiscard]] aylo::ecs::Components& components() { return _app.getWorld().getComponents(); }
    [[nodiscard]] PhysicsWorld& physics() { return *_app.getWorld().getResources().getMut<PhysicsWorld>(); }
    [[nodiscard]] std::size_t joints() { return physics().getJointCount(); }

    /// @return A new entity with @p components.
    template <typename... Components>
    Entity spawn(Components... components) {
        const Entity entity = _app.getWorld().spawn();
        (this->components().add(entity, components), ...);
        return entity;
    }
    void despawn(Entity entity) { _app.getWorld().despawn(entity); }

    void tick(int count = 1) {
        for (int index = 0; index < count; ++index) {
            _app.getSchedules().run(aylo::ecs::Phase::kFixedUpdate);
        }
    }

    template <typename Component>
    [[nodiscard]] Component get(Entity entity) {
        return *components().get<Component>(entity);
    }
    /// @brief Replaces a component's value, as gameplay does.
    template <typename Component>
    void set(Entity entity, const Component& value) {
        *components().getMut<Component>(entity) = value;
    }

  private:
    aylo::ecs::App _app;
};

/// @return A 2D box of a metre.
Collider box2D() { return Collider{.size = {kMetre, kMetre}}; }

/// @return How a 3D body is turned around Y, in radians.
float yawOf(const Transform3D& transform) { return 2.0F * std::atan2(transform.rotation.y, transform.rotation.w); }

/// @return A door panel a metre wide, hinged on its left side to the world.
Entity spawnDoor(JointApp& fixture, Joint3D joint) {
    joint.type = Joint3DType::kHinge;
    joint.anchor = {-0.5F, 0.0F, 0.0F};
    return fixture.spawn(Transform3D{.position = {0.5F, 0.0F, 0.0F}}, Collider3D{.size = {1.0F, 2.0F, 0.1F}},
                         RigidBody{.angularDamping = 0.0F}, joint);
}
}  // namespace

TEST(Joints, RegistersTheComponents) {
    JointApp fixture;
    EXPECT_TRUE(fixture.components().find("aylo.Joint"));
    EXPECT_TRUE(fixture.components().find("aylo.Joint3D"));
}

TEST(Joints, ADoorSwingsOnItsHingeUpToItsLimits) {
    JointApp fixture;
    const Entity door =
        spawnDoor(fixture, Joint3D{.useLimits = true, .lower = 0.0F, .upper = 1.0F, .motor = true, .motorSpeed = 2.0F});
    fixture.tick(15);
    // Half a second at 2 rad/s would be 1 rad: a quarter is half of it, and the door turned the way of the motor.
    EXPECT_NEAR(yawOf(fixture.get<Transform3D>(door)), 0.5F, 0.1F);

    fixture.tick(2 * kSecond);
    const auto open = fixture.get<Transform3D>(door);
    EXPECT_NEAR(yawOf(open), 1.0F, kSlack);
    // Its hinged side never moved: the centre is half a metre from the origin.
    EXPECT_NEAR(glm::length(open.position), 0.5F, kSlack);
    EXPECT_NEAR(open.position.y, 0.0F, kSlack);

    auto joint = fixture.get<Joint3D>(door);
    joint.motorSpeed = -2.0F;
    fixture.set(door, joint);
    fixture.tick(2 * kSecond);
    EXPECT_NEAR(yawOf(fixture.get<Transform3D>(door)), 0.0F, kSlack);
}

TEST(Joints, ChangingALimitOrTheColliderKeepsTheZero) {
    JointApp fixture;
    const Entity door =
        spawnDoor(fixture, Joint3D{.useLimits = true, .lower = 0.0F, .upper = 0.5F, .motor = true, .motorSpeed = 2.0F});
    fixture.tick(kSecond);
    ASSERT_NEAR(yawOf(fixture.get<Transform3D>(door)), 0.5F, kSlack);

    fixture.set(door, Collider3D{.size = {1.0F, 1.0F, 0.1F}});  // The body is rebuilt, the door stays half open.
    fixture.tick(kSecond);
    EXPECT_EQ(fixture.joints(), 1U);
    EXPECT_NEAR(yawOf(fixture.get<Transform3D>(door)), 0.5F, kSlack);

    auto joint = fixture.get<Joint3D>(door);
    joint.upper = 1.0F;
    fixture.set(door, joint);
    fixture.tick(kSecond);
    EXPECT_NEAR(yawOf(fixture.get<Transform3D>(door)), 1.0F, kSlack);
}

TEST(Joints, AFixedBodyFollowsTheOtherOne) {
    JointApp fixture;
    const Entity cart = fixture.spawn(Transform3D{}, Collider3D{}, RigidBody{.type = BodyType::kKinematic},
                                      Velocity3D{.linear = {2.0F, 0.0F, 0.0F}});
    const Entity load = fixture.spawn(Transform3D{.position = {0.0F, 3.0F, 0.0F}}, Collider3D{}, RigidBody{},
                                      Joint3D{.connected = cart});
    fixture.tick(kSecond);
    const auto carried = fixture.get<Transform3D>(load);
    EXPECT_NEAR(carried.position.x, fixture.get<Transform3D>(cart).position.x, 0.1F);
    EXPECT_GT(carried.position.x, 1.5F);
    EXPECT_NEAR(carried.position.y, 3.0F, kSlack);
}

TEST(Joints, ARopeHoldsItsLoadAtItsLength) {
    JointApp fixture{{0.0F, 0.0F}, {0.0F, -10.0F, 0.0F}};
    const Entity load = fixture.spawn(
        Transform3D{.position = {0.0F, 4.0F, 0.0F}}, Collider3D{}, RigidBody{},
        Joint3D{
            .type = Joint3DType::kDistance, .connectedAnchor = {0.0F, 5.0F, 0.0F}, .useLimits = true, .upper = 3.0F});
    fixture.tick(10);
    EXPECT_LT(fixture.get<Transform3D>(load).position.y, 3.95F);  // Slack: it falls.
    fixture.tick(3 * kSecond);
    EXPECT_NEAR(fixture.get<Transform3D>(load).position.y, 2.0F, kSlack);  // Taut, three metres under the hook.
}

TEST(Joints, ADistanceWithoutLimitsKeepsTheOneItStartedAt) {
    JointApp fixture;
    const Entity hub = fixture.spawn(Transform3D{}, Collider3D{});
    const Entity satellite = fixture.spawn(Transform3D{.position = {3.0F, 0.0F, 0.0F}}, Collider3D{},
                                           RigidBody{.linearDamping = 0.0F}, Velocity3D{.linear = {0.0F, 0.0F, 3.0F}},
                                           Joint3D{.type = Joint3DType::kDistance, .connected = hub});
    for (int second = 0; second < 4; ++second) {
        fixture.tick(kSecond);
        EXPECT_NEAR(glm::length(fixture.get<Transform3D>(satellite).position), 3.0F, kSlack);
    }
}

TEST(Joints, ASliderMovesAlongItsAxisOnlyAndStopsAtItsLimit) {
    JointApp fixture{{0.0F, 0.0F}, {0.0F, -10.0F, 0.0F}};
    const Entity drawer = fixture.spawn(Transform3D{.position = {0.0F, 1.0F, 0.0F}}, Collider3D{}, RigidBody{},
                                        Velocity3D{.angular = {0.0F, 3.0F, 0.0F}},
                                        Joint3D{.type = Joint3DType::kSlider,
                                                .axis = {2.0F, 0.0F, 0.0F},
                                                .useLimits = true,
                                                .upper = 1.5F,
                                                .motor = true,
                                                .motorSpeed = 1.0F,
                                                .motorForce = 100.0F});
    fixture.tick(kSecond);
    const auto half = fixture.get<Transform3D>(drawer);
    EXPECT_NEAR(half.position.x, 1.0F, 0.1F);
    EXPECT_NEAR(half.position.y, 1.0F, kSlack);  // It does not fall...
    EXPECT_NEAR(yawOf(half), 0.0F, kSlack);      // ...nor turn.
    fixture.tick(2 * kSecond);
    EXPECT_NEAR(fixture.get<Transform3D>(drawer).position.x, 1.5F, kSlack);
}

TEST(Joints, AConeLetsItsBodySwingUpToItsAngle) {
    JointApp fixture{{0.0F, 0.0F}, {10.0F, 0.0F, 0.0F}};  // Gravity pulls sideways.
    constexpr float kSwing = 0.5F;
    const Entity arm = fixture.spawn(
        Transform3D{.position = {0.0F, -1.0F, 0.0F}}, Collider3D{.size = {0.2F, 2.0F, 0.2F}},
        RigidBody{.angularDamping = 2.0F},
        Joint3D{.type = Joint3DType::kCone, .anchor = {0.0F, 1.0F, 0.0F}, .useLimits = true, .swing = kSwing});
    fixture.tick(5 * kSecond);
    const auto swung = fixture.get<Transform3D>(arm);
    EXPECT_NEAR(std::atan2(swung.position.x, -swung.position.y), kSwing, kSlack);
    EXPECT_NEAR(glm::length(swung.position), 1.0F, kSlack);
}

TEST(Joints, DespawningEitherEntityRemovesTheJoint) {
    JointApp fixture;
    const Entity hub = fixture.spawn(Transform3D{}, Collider3D{});
    const Joint3D link{.type = Joint3DType::kHinge, .connected = hub, .anchor = {-3.0F, 0.0F, 0.0F}};
    const Entity first = fixture.spawn(Transform3D{.position = {3.0F, 0.0F, 0.0F}}, Collider3D{}, RigidBody{}, link);
    const Entity second = fixture.spawn(Transform3D{.position = {0.0F, 3.0F, 0.0F}}, Collider3D{}, RigidBody{},
                                        Velocity3D{.linear = {1.0F, 0.0F, 0.0F}}, link);
    fixture.tick();
    ASSERT_EQ(fixture.joints(), 2U);

    fixture.despawn(first);
    fixture.tick();
    EXPECT_EQ(fixture.joints(), 1U);

    fixture.despawn(hub);
    fixture.tick();
    EXPECT_EQ(fixture.joints(), 0U);
    EXPECT_FALSE(fixture.components().has<Joint3D>(second));  // Else its cleared reference would name the world.
    const float before = fixture.get<Transform3D>(second).position.x;
    fixture.set(second, Velocity3D{.linear = {0.0F, 5.0F, 0.0F}});
    fixture.tick(kSecond);
    EXPECT_NEAR(fixture.get<Transform3D>(second).position.x, before, kSlack);  // Free: it goes straight.
    EXPECT_GT(fixture.get<Transform3D>(second).position.y, 6.0F);
}

TEST(Joints, RemovingTheComponentFreesTheBody) {
    JointApp fixture{{0.0F, 0.0F}, {0.0F, -10.0F, 0.0F}};
    const Entity lamp =
        fixture.spawn(Transform3D{.position = {0.0F, 4.0F, 0.0F}}, Collider3D{}, RigidBody{}, Joint3D{});
    fixture.tick(kSecond);
    EXPECT_NEAR(fixture.get<Transform3D>(lamp).position.y, 4.0F, kSlack);
    fixture.components().remove<Joint3D>(lamp);
    fixture.tick(kSecond / 2);
    EXPECT_EQ(fixture.joints(), 0U);
    EXPECT_LT(fixture.get<Transform3D>(lamp).position.y, 3.5F);
}

TEST(Joints, AJointWaitsForTheOtherBody) {
    JointApp fixture;
    const Entity hub = fixture.spawn(Transform3D{});
    const Entity arm = fixture.spawn(Transform3D{.position = {2.0F, 0.0F, 0.0F}}, Collider3D{}, RigidBody{},
                                     Joint3D{.connected = hub});
    fixture.tick(2);
    EXPECT_EQ(fixture.joints(), 0U);
    fixture.components().add(hub, Collider3D{});
    fixture.tick();
    EXPECT_EQ(fixture.joints(), 1U);
    fixture.set(arm, Joint3D{.connected = arm});  // To itself: nothing to hold.
    fixture.tick();
    EXPECT_EQ(fixture.joints(), 0U);
}

TEST(Joints, JointedBodiesOnlyCollideWhenAskedTo) {
    for (const bool collide : {false, true}) {
        JointApp fixture;
        // Two boxes a metre wide, the second sliding into the first.
        const Entity wall = fixture.spawn(Transform3D{}, Collider3D{});
        const Entity slider = fixture.spawn(Transform3D{.position = {2.0F, 0.0F, 0.0F}}, Collider3D{}, RigidBody{},
                                            Joint3D{.type = Joint3DType::kSlider,
                                                    .connected = wall,
                                                    .axis = {1.0F, 0.0F, 0.0F},
                                                    .motor = true,
                                                    .motorSpeed = -1.0F,
                                                    .motorForce = 50.0F,
                                                    .collide = collide});
        fixture.tick(3 * kSecond);
        const float reached = fixture.get<Transform3D>(slider).position.x;
        if (!collide) {
            EXPECT_NEAR(reached, -1.0F, 0.1F);
            continue;
        }
        EXPECT_NEAR(reached, 1.0F, 0.1F);
        // Asked not to collide while they touch, they stop at once.
        auto joint = fixture.get<Joint3D>(slider);
        joint.collide = false;
        fixture.set(slider, joint);
        fixture.tick(kSecond);
        EXPECT_NEAR(fixture.get<Transform3D>(slider).position.x, 0.0F, 0.2F);
    }
}

TEST(Joints, MisplacedValuesArePutRight) {
    JointApp fixture;
    const float nan = std::nanf("");
    const Entity body = fixture.spawn(Transform3D{.position = {1.0F, 2.0F, 3.0F}}, Collider3D{}, RigidBody{},
                                      Joint3D{.type = Joint3DType::kSlider,
                                              .axis = {0.0F, 0.0F, 0.0F},
                                              .useLimits = true,
                                              .lower = 1.0F,
                                              .upper = -1.0F,
                                              .motor = true,
                                              .motorSpeed = 1.0F,
                                              .friction = nan});
    fixture.tick(3 * kSecond);
    EXPECT_EQ(fixture.joints(), 1U);
    // Along the default axis, up to the greater limit.
    EXPECT_NEAR(fixture.get<Transform3D>(body).position.y, 3.0F, kSlack);
    EXPECT_NEAR(fixture.get<Transform3D>(body).position.x, 1.0F, kSlack);
}

TEST(Joints2D, AHingeTurnsClockwiseForAPositiveAngle) {
    JointApp fixture;
    const Entity flipper =
        fixture.spawn(Transform2D{.position = {250.0F, 200.0F}}, Collider{.size = {100.0F, 20.0F}}, RigidBody{},
                      Joint{.type = JointType::kHinge,
                            .anchor = {-50.0F, 0.0F},
                            .useLimits = true,
                            .lower = -0.5F,
                            .upper = 0.7F,
                            .motor = true,
                            .motorSpeed = 3.0F});
    fixture.tick(2 * kSecond);
    const auto up = fixture.get<Transform2D>(flipper);
    EXPECT_NEAR(up.rotation, 0.7F, kSlack);
    EXPECT_NEAR(up.position.x, 200.0F + (50.0F * std::cos(0.7F)), kPixelSlack);
    EXPECT_NEAR(up.position.y, 200.0F + (50.0F * std::sin(0.7F)), kPixelSlack);  // Clockwise on screen: down.
}

TEST(Joints2D, AWeakMotorCannotLiftItsLoad) {
    // An arm of 1 kg, its centre at 50 units: gravity turns it with 1 * 1000 * 50 = 50000.
    for (const float strength : {20000.0F, 200000.0F}) {
        JointApp fixture{{0.0F, 1000.0F}};
        const Entity arm =
            fixture.spawn(Transform2D{.position = {50.0F, 0.0F}}, Collider{.size = {100.0F, 20.0F}}, RigidBody{},
                          Joint{.type = JointType::kHinge,
                                .anchor = {-50.0F, 0.0F},
                                .useLimits = true,
                                .lower = -1.0F,
                                .upper = 1.0F,
                                .motor = true,
                                .motorSpeed = -2.0F,
                                .motorForce = strength});
        fixture.tick(3 * kSecond);
        EXPECT_NEAR(fixture.get<Transform2D>(arm).rotation, strength > 50000.0F ? -1.0F : 1.0F, kSlack);
    }
}

TEST(Joints2D, FixedAndSliderHoldAgainstGravity) {
    JointApp fixture{{0.0F, 980.0F}};
    const Entity sign = fixture.spawn(Transform2D{.position = {10.0F, 20.0F}, .rotation = 0.3F}, box2D(), RigidBody{},
                                      Joint{.type = JointType::kFixed, .anchor = {40.0F, 0.0F}});
    const Entity lift = fixture.spawn(
        Transform2D{.position = {500.0F, 0.0F}}, box2D(), RigidBody{},
        Joint{.type = JointType::kSlider, .axis = {0.0F, 1.0F}, .useLimits = true, .lower = 0.0F, .upper = 150.0F});
    fixture.tick(3 * kSecond);
    const auto held = fixture.get<Transform2D>(sign);
    EXPECT_NEAR(held.position.x, 10.0F, kPixelSlack);
    EXPECT_NEAR(held.position.y, 20.0F, kPixelSlack);
    EXPECT_NEAR(held.rotation, 0.3F, kSlack);
    const auto low = fixture.get<Transform2D>(lift);
    EXPECT_NEAR(low.position.x, 500.0F, kPixelSlack);
    EXPECT_NEAR(low.position.y, 150.0F, kPixelSlack);
    EXPECT_NEAR(low.rotation, 0.0F, kSlack);
}

TEST(Joints2D, AChainHangsFromItsFirstLink) {
    JointApp fixture{{0.0F, 980.0F}};
    Entity above = fixture.spawn(Transform2D{}, Collider{.size = {20.0F, 20.0F}});
    for (int link = 1; link <= 4; ++link) {
        above = fixture.spawn(Transform2D{.position = {40.0F * static_cast<float>(link), 0.0F}},
                              Collider{.size = {30.0F, 8.0F}}, RigidBody{.linearDamping = 2.0F, .angularDamping = 3.0F},
                              Joint{.type = JointType::kHinge, .connected = above, .anchor = {-20.0F, 0.0F}});
    }
    fixture.tick(12 * kSecond);
    EXPECT_EQ(fixture.joints(), 4U);
    const auto last = fixture.get<Transform2D>(above);
    EXPECT_NEAR(last.position.x, 20.0F, 10.0F);  // The first link hangs under its hinge, 20 units from the hook.
    EXPECT_NEAR(last.position.y, 140.0F, 10.0F);
}

TEST(Joints2D, ABodyThatNeverTurnsCanStillBeHeld) {
    JointApp fixture{{0.0F, 980.0F}};
    const Entity post = fixture.spawn(Transform2D{}, Collider{.size = {10.0F, 10.0F}});
    const Entity held = fixture.spawn(Transform2D{.position = {60.0F, 0.0F}}, Collider{.size = {10.0F, 10.0F}},
                                      RigidBody{.fixedRotation = true}, Joint{.connected = post});
    const Entity swing =
        fixture.spawn(Transform2D{.position = {0.0F, 200.0F}}, Collider{.size = {10.0F, 10.0F}},
                      RigidBody{.fixedRotation = true}, Joint{.type = JointType::kDistance, .connected = post});
    fixture.tick(2 * kSecond);
    EXPECT_NEAR(fixture.get<Transform2D>(held).position.y, 0.0F, kPixelSlack);
    EXPECT_NEAR(fixture.get<Transform2D>(swing).position.y, 200.0F, kPixelSlack);
}

TEST(Joints2D, ABodyThatComesBackIsHeldWhereItIs) {
    JointApp fixture;
    const Entity body = fixture.spawn(Transform2D{}, box2D(), RigidBody{}, Joint{});
    fixture.tick();
    ASSERT_EQ(fixture.joints(), 1U);
    fixture.components().remove<Collider>(body);
    fixture.tick();
    EXPECT_EQ(fixture.joints(), 0U);
    fixture.set(body, Transform2D{.position = {300.0F, 0.0F}});
    fixture.components().add(body, box2D());
    fixture.tick(kSecond);
    EXPECT_EQ(fixture.joints(), 1U);
    EXPECT_NEAR(fixture.get<Transform2D>(body).position.x, 300.0F, kPixelSlack);  // Held where it came back.
}

TEST(Joints, ACapsuleNamesTheOtherBodyByItsNode) {
    // The example of manual/pages/physics.md, "In a capsule".
    namespace capsule = aylo::plugins::capsule;
    JointApp fixture;
    capsule::Capsules capsules;
    capsules.define(capsule::format::readCapsule("actors/gate.actor", R"([node path="."]

[node path="Post"]
aylo.Transform3D = { position = (0, 1, 0) }
aylo.Collider3D = { size = (0.2, 2, 0.2) }

[node path="Panel"]
aylo.Transform3D = { position = (0.6, 1, 0) }
aylo.Collider3D = { size = (1, 2, 0.1) }
aylo.RigidBody = { mass = 20 }
aylo.Joint3D = { type = "hinge", connected = "Post", anchor = (-0.6, 0, 0), friction = 5 }
)",
                                                 fixture.components(), capsules));
    aylo::ecs::Commands commands{fixture.world()};
    const Entity root =
        capsule::spawnCapsule(commands, capsules, capsule::CapsuleId::fromPath("actors/gate.actor")).getEntity();
    commands.flush();
    const auto children = fixture.get<aylo::ecs::Children>(root);
    ASSERT_EQ(children.entities.size(), 2U);
    const Entity panel = children.entities.at(1);
    EXPECT_EQ(fixture.get<Joint3D>(panel).connected, children.entities.at(0));

    fixture.tick();
    EXPECT_EQ(fixture.joints(), 1U);
    fixture.physics().applyImpulse3D(panel, {0.0F, 0.0F, -40.0F});
    fixture.tick(kSecond);
    const auto pushed = fixture.get<Transform3D>(panel);
    EXPECT_GT(yawOf(pushed), 0.3F);
    EXPECT_NEAR(glm::length(glm::vec2{pushed.position.x, pushed.position.z}), 0.6F, kSlack);
}

TEST(Joints, ARestGivenIsTheZeroWhateverTheBodiesDoWhenTheyAreLinked) {
    JointApp fixture;
    const Entity upper =
        fixture.spawn(Transform3D{}, Collider3D{.size = {0.2F, 1.0F, 0.2F}}, RigidBody{.type = BodyType::kStatic});
    // A knee linked while it is bent by 1.2 rad around X, over its limit: it opens back to it.
    const float half = 0.6F;
    const Entity lower =
        fixture.spawn(Transform3D{.position = {0.0F, -0.5F - (0.5F * std::cos(1.2F)), -0.5F * std::sin(1.2F)},
                                  .rotation = {std::sin(half), 0.0F, 0.0F, std::cos(half)}},
                      Collider3D{.size = {0.2F, 1.0F, 0.2F}}, RigidBody{},
                      Joint3D{.type = Joint3DType::kHinge,
                              .connected = upper,
                              .anchor = {0.0F, 0.5F, 0.0F},
                              .connectedAnchor = {0.0F, -0.5F, 0.0F},
                              .axis = {1.0F, 0.0F, 0.0F},
                              .useLimits = true,
                              .lower = 0.0F,
                              .upper = 0.5F,
                              .useRest = true});
    fixture.tick(2 * kSecond);

    const Transform3D now = fixture.get<Transform3D>(lower);
    const float angle = 2.0F * std::atan2(now.rotation.x, now.rotation.w);
    EXPECT_LT(angle, 0.5F + kSlack);
    EXPECT_GT(angle, -kSlack);
    EXPECT_NEAR(now.position.y, -0.5F - (0.5F * std::cos(angle)), kSlack);
}

TEST(Joints, BodiesOfOneCollisionGroupPassThroughEachOther) {
    JointApp fixture;
    const Entity still = fixture.spawn(Transform3D{}, Collider3D{});
    const Entity mover = fixture.spawn(Transform3D{.position = {-3.0F, 0.0F, 0.0F}}, Collider3D{},
                                       RigidBody{.linearDamping = 0.0F}, Velocity3D{.linear = {4.0F, 0.0F, 0.0F}});
    fixture.physics().setCollisionGroup(still, still);
    fixture.physics().setCollisionGroup(mover, still);
    fixture.tick(kSecond);
    EXPECT_NEAR(fixture.get<Transform3D>(mover).position.x, 1.0F, 0.1F);

    fixture.set(mover, Transform3D{.position = {-3.0F, 0.0F, 0.0F}});
    fixture.physics().setCollisionGroup(mover, Entity{});
    fixture.tick(kSecond);
    EXPECT_NEAR(fixture.get<Transform3D>(mover).position.x, -1.0F, 0.1F) << "out of the group, it is stopped";
}
