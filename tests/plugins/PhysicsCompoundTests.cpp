/*
** EPITECH PROJECT, 2026
** aylo
** File description:
** PhysicsCompoundTests
*/

#include <gtest/gtest.h>

#include <cstdint>
#include <glm/ext/vector_float2.hpp>
#include <glm/ext/vector_float3.hpp>
#include <glm/ext/vector_float4.hpp>
#include <numbers>
#include <optional>
#include <string>
#include <vector>

#include "aylo/ecs/app/App.hpp"
#include "aylo/ecs/entity/Entity.hpp"
#include "aylo/ecs/hierarchy/Parent.hpp"
#include "aylo/ecs/resource/ResourceTraits.hpp"
#include "aylo/ecs/schedule/Phase.hpp"
#include "aylo/ecs/system/EventReader.hpp"
#include "aylo/ecs/system/ResourceParam.hpp"
#include "aylo/ecs/time/Time.hpp"
#include "plugins/physics/Collider.hpp"
#include "plugins/physics/Collider3D.hpp"
#include "plugins/physics/CollisionEvents.hpp"
#include "plugins/physics/MoveAndSlide.hpp"
#include "plugins/physics/PhysicsHandle.hpp"
#include "plugins/physics/PhysicsPlugin.hpp"
#include "plugins/physics/PhysicsSettings.hpp"
#include "plugins/physics/PhysicsWorld.hpp"
#include "plugins/physics/RigidBody.hpp"
#include "plugins/physics/Velocity.hpp"
#include "plugins/physics/Velocity3D.hpp"
#include "plugins/transform/Transform.hpp"
#include "plugins/transform/TransformPlugin.hpp"

namespace {
using aylo::ecs::Entity;
using aylo::ecs::Parent;
using aylo::plugins::physics::BodyType;
using aylo::plugins::physics::Collider;
using aylo::plugins::physics::Collider3D;
using aylo::plugins::physics::CollisionEnded;
using aylo::plugins::physics::CollisionStarted;
using aylo::plugins::physics::PhysicsHandle;
using aylo::plugins::physics::PhysicsPlugin;
using aylo::plugins::physics::PhysicsSettings;
using aylo::plugins::physics::PhysicsWorld;
using aylo::plugins::physics::QueryFilter;
using aylo::plugins::physics::RigidBody;
using aylo::plugins::physics::Shape3DType;
using aylo::plugins::physics::ShapeType;
using aylo::plugins::physics::TriggerEntered;
using aylo::plugins::physics::TriggerExited;
using aylo::plugins::physics::Velocity;
using aylo::plugins::physics::Velocity3D;
using aylo::plugins::transform::Transform2D;
using aylo::plugins::transform::Transform3D;

constexpr float kFixedDelta = 1.0F / 60.0F;
constexpr int kOneSecond = 60;
constexpr float kTolerance = 0.02F;
/// @brief Rotations, as quaternions (x, y, z, w): none, and a quarter turn around z.
constexpr glm::vec4 kUpright{0.0F, 0.0F, 0.0F, 1.0F};
constexpr glm::vec4 kQuarterTurn{0.0F, 0.0F, std::numbers::sqrt2_v<float> / 2.0F, std::numbers::sqrt2_v<float> / 2.0F};

/// @brief Every contact event the physics plugin sent, in order.
struct Seen {
    std::vector<CollisionStarted> started;  ///< CollisionStarted events.
    std::vector<CollisionEnded> ended;      ///< CollisionEnded events.
    std::vector<TriggerEntered> entered;    ///< TriggerEntered events.
    std::vector<TriggerExited> exited;      ///< TriggerExited events.
};
AYLO_ECS_RESOURCE(Seen, "test.CompoundSeen");

/// @brief FixedUpdate, after the physics: records the contact events.
void see(aylo::ecs::ResMut<Seen> seen, aylo::ecs::EventReader<CollisionStarted> started,
         aylo::ecs::EventReader<CollisionEnded> ended, aylo::ecs::EventReader<TriggerEntered> entered,
         aylo::ecs::EventReader<TriggerExited> exited) {
    for (const CollisionStarted& event : started) {
        seen->started.push_back(event);
    }
    for (const CollisionEnded& event : ended) {
        seen->ended.push_back(event);
    }
    for (const TriggerEntered& event : entered) {
        seen->entered.push_back(event);
    }
    for (const TriggerExited& event : exited) {
        seen->exited.push_back(event);
    }
}

/// @brief An App with the physics, one unit per metre and no gravity, ticked by hand, recording the contact events.
class CompoundApp {
  public:
    explicit CompoundApp(const glm::vec3& gravity3D = glm::vec3{0.0F}) {
        _app.addPlugin(aylo::plugins::transform::TransformPlugin{});
        _app.addPlugin(PhysicsPlugin{PhysicsSettings{.gravity = {0.0F, 0.0F},
                                                     .gravity3D = gravity3D,
                                                     .unitsPerMeter = 1.0F,
                                                     .maxBodies = 32,
                                                     .maxBodyPairs = 64,
                                                     .maxContactConstraints = 64,
                                                     .tempAllocatorBytes = 1024 * 1024}});
        _app.getWorld().getResources().insert(aylo::ecs::Time{.fixedDelta = kFixedDelta});
        _app.insertResource(Seen{});
        _app.addSystem(aylo::ecs::Phase::kFixedUpdate, "test.See", &see)
            .after(std::string{PhysicsPlugin::kEventsSystem});
    }

    [[nodiscard]] aylo::ecs::World& world() noexcept { return _app.getWorld(); }
    [[nodiscard]] PhysicsWorld& physics() { return *world().getResources().getMut<PhysicsWorld>(); }
    [[nodiscard]] Seen& seen() { return *world().getResources().getMut<Seen>(); }
    template <typename Component>
    [[nodiscard]] Component& get(Entity entity) {
        return *world().getComponents().getMut<Component>(entity);
    }

    /// @return A new entity with @p components.
    template <typename... Components>
    Entity spawn(Components... components) {
        const Entity entity = world().spawn();
        (world().getComponents().add(entity, components), ...);
        return entity;
    }
    template <typename Component>
    void add(Entity entity, Component component) {
        world().getComponents().add(entity, component);
    }

    /// @brief Runs the given number of fixed ticks.
    void tick(int count = 1) {
        for (int index = 0; index < count; ++index) {
            _app.getSchedules().run(aylo::ecs::Phase::kFixedUpdate);
        }
    }

    /// @return The body of an entity; nothing when it has none.
    [[nodiscard]] std::optional<PhysicsHandle> body(Entity entity) { return physics().findBody(entity); }
    /// @return What a ray hits going down at @p x, in 3D.
    [[nodiscard]] std::optional<PhysicsWorld::RayHit3D> down(float x, const QueryFilter& filter = {}) {
        return physics().raycast3D({x, 50.0F, 0.0F}, {0.0F, -1.0F, 0.0F}, 100.0F, filter);
    }

  private:
    aylo::ecs::App _app;
};

/// @return A 3D box of one metre.
Collider3D cube(const glm::vec3& size = glm::vec3{1.0F}) {
    return Collider3D{.shape = Shape3DType::kBox, .size = size};
}
/// @return A 2D box of one unit.
Collider square(const glm::vec2& size = {1.0F, 1.0F}) { return Collider{.shape = ShapeType::kBox, .size = size}; }
/// @return A body nothing slows down.
RigidBody freeBody(BodyType type = BodyType::kDynamic) {
    return RigidBody{.type = type, .linearDamping = 0.0F, .angularDamping = 0.0F};
}

/// @brief A dynamic cube at the origin with a second one three metres to its right.
struct Dumbbell {
    Entity body;  ///< The entity with the RigidBody.
    Entity part;  ///< Its child.

    explicit Dumbbell(CompoundApp& app, const Collider3D& partCollider = cube())
        : body{app.spawn(Transform3D{}, cube(), freeBody(), Velocity3D{})},
          part{app.spawn(Transform3D{.position = {3.0F, 0.0F, 0.0F}}, partCollider, Parent{body})} {}
};
}  // namespace

TEST(PhysicsCompound, AChildWithoutARigidBodyIsPartOfItsParentsBody) {
    CompoundApp app;
    const Dumbbell shape{app};
    app.tick();

    EXPECT_TRUE(app.body(shape.body).has_value());
    EXPECT_FALSE(app.body(shape.part).has_value());
    EXPECT_EQ(app.world().getComponents().get<PhysicsHandle>(shape.part), nullptr);
}

TEST(PhysicsCompound, AHitOnAPartReportsThatPartAndItsBody) {
    CompoundApp app;
    const Dumbbell shape{app};
    app.tick();

    const auto part = app.down(3.0F);
    ASSERT_TRUE(part.has_value());
    EXPECT_EQ(part->entity, shape.part);
    EXPECT_EQ(part->body, shape.body);
    EXPECT_NEAR(part->point.y, 0.5F, kTolerance);
    EXPECT_NEAR(part->normal.y, 1.0F, kTolerance);
    const auto own = app.down(0.0F);
    ASSERT_TRUE(own.has_value());
    EXPECT_EQ(own->entity, shape.body);
    EXPECT_EQ(own->body, shape.body);
    EXPECT_FALSE(app.down(1.5F).has_value());  // nothing between the two
}

TEST(PhysicsCompound, ARayThroughABodyHitsEachOfItsColliders) {
    CompoundApp app;
    const Dumbbell shape{app};
    app.tick();

    const auto hits = app.physics().raycastAll3D({-10.0F, 0.0F, 0.0F}, {1.0F, 0.0F, 0.0F}, 50.0F);
    ASSERT_EQ(hits.size(), 2U);
    EXPECT_EQ(hits.at(0).entity, shape.body);
    EXPECT_NEAR(hits.at(0).distance, 9.5F, kTolerance);
    EXPECT_EQ(hits.at(1).entity, shape.part);
    EXPECT_NEAR(hits.at(1).distance, 12.5F, kTolerance);
}

TEST(PhysicsCompound, AnOverlapNamesThePartsItTouches) {
    CompoundApp app;
    const Dumbbell shape{app};
    app.tick();

    const auto onPart = app.physics().overlap3D(cube(), {3.0F, 0.6F, 0.0F}, kUpright);
    EXPECT_EQ(onPart, std::vector{shape.part});
    const auto onBoth = app.physics().overlap3D(cube({8.0F, 1.0F, 1.0F}), glm::vec3{0.0F}, kUpright);
    EXPECT_EQ(onBoth.size(), 2U);
}

TEST(PhysicsCompound, ThePartsMoveAndTurnWithTheBody) {
    CompoundApp app;
    const Dumbbell shape{app};
    app.get<Velocity3D>(shape.body).linear = {0.0F, 2.0F, 0.0F};
    app.tick(kOneSecond);
    const auto lifted = app.down(3.0F);
    ASSERT_TRUE(lifted.has_value());
    EXPECT_NEAR(lifted->point.y, 2.5F, 0.1F);

    app.get<Velocity3D>(shape.body).linear = glm::vec3{0.0F};
    app.get<Transform3D>(shape.body) = Transform3D{.rotation = kQuarterTurn};
    app.tick();
    const auto turned = app.down(0.0F);  // the part is now above the body
    ASSERT_TRUE(turned.has_value());
    EXPECT_EQ(turned->entity, shape.part);
    EXPECT_NEAR(turned->point.y, 3.5F, 0.1F);
}

TEST(PhysicsCompound, APartUnderAGroupIsPlacedByEveryParentBetween) {
    CompoundApp app;
    const Entity body = app.spawn(Transform3D{}, cube(), freeBody());
    const Entity group = app.spawn(Transform3D{.position = {0.0F, 2.0F, 0.0F}, .scale = glm::vec3{2.0F}}, Parent{body});
    const Entity part = app.spawn(Transform3D{.position = {2.0F, 0.0F, 0.0F}}, cube(), Parent{group});
    app.tick();

    EXPECT_FALSE(app.body(part).has_value());
    const auto hit = app.down(4.0F);  // the scale of the group moves the part, and never resizes a collider
    ASSERT_TRUE(hit.has_value());
    EXPECT_EQ(hit->entity, part);
    EXPECT_NEAR(hit->point.y, 2.5F, kTolerance);
}

TEST(PhysicsCompound, AChildKeepsItsOwnBodyWithoutABodyAboveIt) {
    CompoundApp app;
    const Entity still = app.spawn(Transform3D{}, cube());  // a collider, and no RigidBody
    const Entity underStill = app.spawn(Transform3D{.position = {3.0F, 0.0F, 0.0F}}, cube(), Parent{still});
    const Entity bodyless = app.spawn(Transform3D{}, freeBody());  // a RigidBody, and no collider
    const Entity underBodyless = app.spawn(Transform3D{.position = {6.0F, 0.0F, 0.0F}}, cube(), Parent{bodyless});
    const Entity body = app.spawn(Transform3D{.position = {0.0F, 10.0F, 0.0F}}, cube(), freeBody());
    const Entity ownBody =
        app.spawn(Transform3D{.position = {9.0F, 0.0F, 0.0F}}, cube(), freeBody(BodyType::kKinematic), Parent{body});
    app.tick();

    EXPECT_TRUE(app.body(underStill).has_value());
    EXPECT_TRUE(app.body(underBodyless).has_value());
    EXPECT_TRUE(app.body(ownBody).has_value());
}

TEST(PhysicsCompound, MovingAPartKeepsTheBodyAndItsVelocity) {
    CompoundApp app;
    const Dumbbell shape{app};
    app.get<Velocity3D>(shape.body).linear = {0.0F, 0.0F, 1.0F};
    app.tick();
    const auto before = app.body(shape.body);
    app.get<Transform3D>(shape.part).position = {5.0F, 0.0F, 0.0F};
    app.tick();

    EXPECT_EQ(app.body(shape.body), before);
    EXPECT_NEAR(app.get<Velocity3D>(shape.body).linear.z, 1.0F, kTolerance);
    EXPECT_FALSE(app.down(3.0F).has_value());
    const auto moved = app.down(5.0F);
    ASSERT_TRUE(moved.has_value());
    EXPECT_EQ(moved->entity, shape.part);
}

TEST(PhysicsCompound, ChangingAPartRebuildsTheShape) {
    CompoundApp app;
    const Dumbbell shape{app};
    app.tick();
    app.get<Collider3D>(shape.part).size = {1.0F, 4.0F, 1.0F};
    app.tick();
    const auto taller = app.down(3.0F);
    ASSERT_TRUE(taller.has_value());
    EXPECT_NEAR(taller->point.y, 2.0F, kTolerance);

    const Entity added = app.spawn(Transform3D{.position = {-3.0F, 0.0F, 0.0F}}, cube(), Parent{shape.body});
    app.tick();
    const auto third = app.down(-3.0F);
    ASSERT_TRUE(third.has_value());
    EXPECT_EQ(third->entity, added);
    EXPECT_EQ(third->body, shape.body);
}

TEST(PhysicsCompound, ARemovedPartLeavesTheBody) {
    CompoundApp app;
    const Dumbbell shape{app};
    app.tick();
    app.world().despawn(shape.part);
    app.tick();
    EXPECT_FALSE(app.down(3.0F).has_value());
    const auto own = app.down(0.0F);
    ASSERT_TRUE(own.has_value());
    EXPECT_EQ(own->entity, shape.body);
}

TEST(PhysicsCompound, APartGivenARigidBodyLeavesAndOneThatLosesItJoins) {
    CompoundApp app;
    const Dumbbell shape{app};
    app.tick();
    app.add(shape.part, freeBody());
    app.tick();
    EXPECT_TRUE(app.body(shape.part).has_value());
    const auto apart = app.down(3.0F);
    ASSERT_TRUE(apart.has_value());
    EXPECT_EQ(apart->body, shape.part);

    app.world().getComponents().remove<RigidBody>(shape.part);
    app.tick(2);
    EXPECT_FALSE(app.body(shape.part).has_value());
    EXPECT_EQ(app.world().getComponents().get<PhysicsHandle>(shape.part), nullptr);
    const auto joined = app.down(3.0F);
    ASSERT_TRUE(joined.has_value());
    EXPECT_EQ(joined->body, shape.body);
}

TEST(PhysicsCompound, ACollisionNamesThePartThatTouched) {
    CompoundApp app;
    const Dumbbell shape{app};
    const Entity wall = app.spawn(Transform3D{.position = {3.0F, -2.0F, 0.0F}}, cube());
    app.get<Velocity3D>(shape.body).linear = {0.0F, -4.0F, 0.0F};
    app.tick(kOneSecond / 2);

    ASSERT_EQ(app.seen().started.size(), 1U);
    const CollisionStarted& hit = app.seen().started.front();
    const bool partFirst = hit.first == shape.part;
    EXPECT_EQ(partFirst ? hit.first : hit.second, shape.part);
    EXPECT_EQ(partFirst ? hit.firstBody : hit.secondBody, shape.body);
    EXPECT_EQ(partFirst ? hit.second : hit.first, wall);
    EXPECT_EQ(partFirst ? hit.secondBody : hit.firstBody, wall);
}

TEST(PhysicsCompound, EachPartHasItsOwnContactAndItsOwnEnd) {
    CompoundApp app{{0.0F, -9.81F, 0.0F}};
    const Dumbbell shape{app};
    app.spawn(Transform3D{.position = {0.0F, -1.0F, 0.0F}}, cube({20.0F, 1.0F, 20.0F}));
    app.tick(kOneSecond / 2);
    EXPECT_EQ(app.seen().started.size(), 2U);  // the two cubes landed on the same floor
    EXPECT_TRUE(app.seen().ended.empty());

    app.get<Transform3D>(shape.part).position = {3.0F, 3.0F, 0.0F};
    app.tick(kOneSecond / 4);
    ASSERT_EQ(app.seen().ended.size(), 1U);  // the part went up, the body still stands
    const CollisionEnded& end = app.seen().ended.front();
    EXPECT_TRUE(end.first == shape.part || end.second == shape.part);
    EXPECT_TRUE(end.firstBody == shape.body || end.secondBody == shape.body);
    EXPECT_EQ(app.seen().started.size(), 2U);
}

TEST(PhysicsCompound, ASensorPartDetectsWithoutColliding) {
    CompoundApp app;
    Collider3D zone = cube({2.0F, 2.0F, 2.0F});
    zone.sensor = true;
    const Dumbbell shape{app, zone};
    const Entity ball = app.spawn(Transform3D{.position = {3.0F, 4.0F, 0.0F}}, cube(), freeBody(),
                                  Velocity3D{.linear = {0.0F, -8.0F, 0.0F}});
    app.tick(kOneSecond);

    ASSERT_EQ(app.seen().entered.size(), 1U);
    EXPECT_EQ(app.seen().entered.front().trigger, shape.part);
    EXPECT_EQ(app.seen().entered.front().triggerBody, shape.body);
    EXPECT_EQ(app.seen().entered.front().other, ball);
    EXPECT_EQ(app.seen().exited.size(), 1U);
    EXPECT_TRUE(app.seen().started.empty());
    EXPECT_NEAR(app.get<Transform3D>(ball).position.y, -4.0F, 0.2F);  // it went through
    EXPECT_NEAR(app.get<Transform3D>(shape.body).position.y, 0.0F, kTolerance);
}

TEST(PhysicsCompound, ASensorPartOfAKinematicBodySeesTheLevel) {
    CompoundApp app;
    Collider3D feet = cube({0.5F, 0.5F, 0.5F});
    feet.sensor = true;
    const Entity body = app.spawn(Transform3D{}, cube(), freeBody(BodyType::kKinematic));
    const Entity sensor = app.spawn(Transform3D{.position = {0.0F, -0.6F, 0.0F}}, feet, Parent{body});
    const Entity floor = app.spawn(Transform3D{.position = {0.0F, -1.2F, 0.0F}}, cube({10.0F, 1.0F, 10.0F}));
    app.tick(2);

    ASSERT_EQ(app.seen().entered.size(), 1U);
    EXPECT_EQ(app.seen().entered.front().trigger, sensor);
    EXPECT_EQ(app.seen().entered.front().other, floor);
    EXPECT_TRUE(app.seen().started.empty());  // two bodies that do not move by themselves never collide
}

TEST(PhysicsCompound, EachPartFiltersWithItsOwnLayers) {
    CompoundApp app;
    Collider3D ghost = cube();
    ghost.layer = 1U << 3U;
    ghost.mask = 0;
    const Dumbbell shape{app, ghost};
    app.spawn(Transform3D{.position = {3.0F, -2.0F, 0.0F}}, cube());
    app.get<Velocity3D>(shape.body).linear = {0.0F, -4.0F, 0.0F};
    app.tick(kOneSecond);
    EXPECT_TRUE(app.seen().started.empty());  // the part's mask accepts nothing
    EXPECT_LT(app.get<Transform3D>(shape.body).position.y, -3.0F);

    const auto hits = app.physics().raycastAll3D({-10.0F, app.get<Transform3D>(shape.body).position.y, 0.0F},
                                                 {1.0F, 0.0F, 0.0F}, 50.0F, QueryFilter{.mask = ghost.layer});
    ASSERT_EQ(hits.size(), 1U);
    EXPECT_EQ(hits.front().entity, shape.part);
}

TEST(PhysicsCompound, IgnoringAPartIgnoresItsWholeBody) {
    CompoundApp app;
    const Dumbbell shape{app};
    app.tick();
    EXPECT_FALSE(app.down(0.0F, QueryFilter{.ignore = shape.part}).has_value());
    EXPECT_FALSE(app.down(3.0F, QueryFilter{.ignore = shape.body}).has_value());
}

TEST(PhysicsCompound, AnImpulseOnAPartMovesItsBody) {
    CompoundApp app;
    const Dumbbell shape{app};
    app.tick();
    app.physics().applyImpulse3D(shape.part, {0.0F, 0.0F, 3.0F});
    app.tick(2);
    EXPECT_GT(app.get<Transform3D>(shape.body).position.z, 0.0F);
}

TEST(PhysicsCompound, ASensorPartWeighsNothing) {
    CompoundApp app;
    Collider3D zone = cube({4.0F, 4.0F, 4.0F});
    zone.sensor = true;
    const Dumbbell shape{app, zone};
    app.get<Velocity3D>(shape.body).angular = {0.0F, 0.0F, 3.0F};
    app.tick(kOneSecond);
    // A body turns around its centre of mass: its origin only stays where it is when that is the centre.
    EXPECT_NEAR(app.get<Transform3D>(shape.body).position.x, 0.0F, kTolerance);
    EXPECT_NEAR(app.get<Transform3D>(shape.body).position.y, 0.0F, kTolerance);
}

TEST(PhysicsCompound, ACharacterStandsOnAPartAndIsToldItsBody) {
    CompoundApp app;
    const Entity lift = app.spawn(Transform3D{}, cube(), freeBody(BodyType::kKinematic));
    const Entity deck = app.spawn(Transform3D{.position = {5.0F, 0.0F, 0.0F}}, cube({4.0F, 1.0F, 4.0F}), Parent{lift});
    const Entity hero = app.spawn(Transform3D{.position = {5.0F, 1.52F, 0.0F}},
                                  Collider3D{.shape = Shape3DType::kCapsule, .radius = 0.4F, .halfHeight = 0.6F},
                                  freeBody(BodyType::kKinematic));
    app.tick();
    const auto slide = aylo::plugins::physics::moveAndSlide3D(app.physics(), hero, app.get<Collider3D>(hero),
                                                              app.get<Transform3D>(hero).position, {0.0F, -0.1F, 0.0F});
    ASSERT_TRUE(slide.grounded);
    EXPECT_EQ(slide.ground, deck);
    EXPECT_EQ(slide.groundBody, lift);
}

TEST(PhysicsCompound, IsTheSameIn2D) {
    CompoundApp app;
    const Entity body = app.spawn(Transform2D{}, square(), freeBody(), Velocity{});
    const Entity part = app.spawn(Transform2D{.position = {3.0F, 0.0F}}, square(), Parent{body});
    const Entity wall = app.spawn(Transform2D{.position = {3.0F, 3.0F}}, square());
    app.tick();
    EXPECT_FALSE(app.body(part).has_value());
    const auto hit = app.physics().raycast({3.0F, -10.0F}, {0.0F, 1.0F}, 50.0F);
    ASSERT_TRUE(hit.has_value());
    EXPECT_EQ(hit->entity, part);
    EXPECT_EQ(hit->body, body);
    EXPECT_NEAR(hit->point.y, -0.5F, kTolerance);

    app.get<Velocity>(body).linear = {0.0F, 4.0F};
    app.tick(kOneSecond);
    ASSERT_EQ(app.seen().started.size(), 1U);
    const CollisionStarted& touch = app.seen().started.front();
    EXPECT_EQ(touch.first == wall ? touch.second : touch.first, part);
    EXPECT_EQ(touch.first == wall ? touch.secondBody : touch.firstBody, body);

    const auto before = app.body(body);
    app.get<Transform2D>(part).position = {-3.0F, 0.0F};
    app.tick();
    EXPECT_EQ(app.body(body), before);
}

TEST(PhysicsCompound, ABodyThatGoesLeavesItsPartOnItsOwn) {
    CompoundApp app;
    const Dumbbell shape{app};
    app.tick();
    app.world().getComponents().remove<Collider3D>(shape.body);
    app.tick(2);
    EXPECT_FALSE(app.body(shape.body).has_value());
    EXPECT_TRUE(app.body(shape.part).has_value());
}
