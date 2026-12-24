/*
** EPITECH PROJECT, 2026
** aylo
** File description:
** RagdollTests
*/

#include <gtest/gtest.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstddef>
#include <functional>
#include <glm/ext/matrix_float4x4.hpp>
#include <glm/ext/quaternion_float.hpp>
#include <glm/ext/quaternion_geometric.hpp>
#include <glm/ext/quaternion_trigonometric.hpp>
#include <glm/ext/scalar_constants.hpp>
#include <glm/ext/vector_float3.hpp>
#include <glm/ext/vector_float4.hpp>
#include <glm/geometric.hpp>
#include <glm/gtc/quaternion.hpp>
#include <glm/trigonometric.hpp>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "SkinnedModels.hpp"
#include "TestModels.hpp"
#include "aylo/ecs/app/App.hpp"
#include "aylo/ecs/component/Components.hpp"
#include "aylo/ecs/entity/Entity.hpp"
#include "aylo/ecs/query/QueryState.hpp"
#include "aylo/ecs/schedule/RunMode.hpp"
#include "aylo/ecs/time/FixedTimestep.hpp"
#include "aylo/ecs/time/TimePlugin.hpp"
#include "aylo/model/Skeleton.hpp"
#include "plugins/AssetDirectory.hpp"
#include "plugins/animation/AnimGraph.hpp"
#include "plugins/animation/AnimGraphAssets.hpp"
#include "plugins/animation/AnimationAssets.hpp"
#include "plugins/animation/AnimationPlugin.hpp"
#include "plugins/animation/Animator.hpp"
#include "plugins/animation/Bone.hpp"
#include "plugins/animation/BoneHitbox.hpp"
#include "plugins/animation/Pose.hpp"
#include "plugins/physics/Collider3D.hpp"
#include "plugins/physics/Joint3D.hpp"
#include "plugins/physics/PhysicsPlugin.hpp"
#include "plugins/physics/PhysicsSettings.hpp"
#include "plugins/physics/RigidBody.hpp"
#include "plugins/ragdoll/Ragdoll.hpp"
#include "plugins/ragdoll/RagdollPlan.hpp"
#include "plugins/ragdoll/RagdollPlugin.hpp"
#include "plugins/transform/Transform.hpp"
#include "plugins/transform/TransformPlugin.hpp"

namespace {
using namespace std::chrono_literals;  // NOLINT(google-build-using-namespace): only the literals
using aylo::ecs::Entity;
using aylo::plugins::animation::AnimatorPose;
using aylo::plugins::animation::boneId;
using aylo::plugins::animation::GraphRagdollBody;
using aylo::plugins::physics::Collider3D;
using aylo::plugins::ragdoll::Place;
using aylo::plugins::ragdoll::PlannedBody;
using aylo::plugins::ragdoll::Ragdoll;
using aylo::plugins::ragdoll::RagdollPart;
using aylo::plugins::ragdoll::RagdollPlan;
using aylo::plugins::ragdoll::RagdollPose;
using aylo::plugins::transform::Transform3D;

constexpr int kSecond = 50;      ///< Frames in a second, one tick each.
constexpr float kHipUp = 1.0F;   ///< The leg's hip over the ground, at rest.
constexpr float kThigh = 0.51F;  ///< From its hip to its knee.
constexpr float kFallen = 0.5F;  ///< Its hip is under this once it fell, its knee bent or not.
/// @brief How far a joint may be from its place while the leg hits the ground, in metres: less than it falls in a tick.
/// The peak lasts a few ticks and depends on the processor (2 to 4 cm).
constexpr float kShockSlack = 0.06F;
constexpr float kRestSlack = 0.005F;  ///< And once it lies still.

constexpr std::string_view kGraph = R"([state name="stand"]
[ragdoll]
body = { bone="Hip", radius=0.05, mass=8 }
body = { bone="Knee", radius=0.05, joint="hinge", min=-10, max=120 }
body = { bone="Foot", radius=0.04, mass=1, swing=30, twist=10 }
)";

/// @brief A server App with a floor at 0 and the leg of kLegGlb standing on it, with a capsule of its own.
struct LegApp {
    aylo::test::plugins::AssetsFolder folder;
    aylo::ecs::App app{aylo::ecs::RunMode::kServer};
    Entity leg;

    explicit LegApp(std::string_view graph = kGraph, const Transform3D& at = {}) {
        folder.write("models/leg.glb", aylo::test::plugins::bytesOf(aylo::test::plugins::kLegGlb));
        folder.write("leg.animgraph", graph);
        app.insertResource(aylo::plugins::AssetDirectory{.path = folder.root()});
        app.addPlugin(aylo::ecs::TimePlugin::manual(20ms, aylo::ecs::FixedTimestep{kSecond, 5}));
        app.addPlugin(aylo::plugins::transform::TransformPlugin{});
        app.addPlugin(aylo::plugins::animation::AnimationPlugin{});
        app.addPlugin(aylo::plugins::physics::PhysicsPlugin{
            aylo::plugins::physics::PhysicsSettings{.gravity3D = {0.0F, -9.81F, 0.0F},
                                                    .maxBodies = 64,
                                                    .maxBodyPairs = 256,
                                                    .maxContactConstraints = 256,
                                                    .tempAllocatorBytes = 4 * 1024 * 1024}});
        app.addPlugin(aylo::plugins::ragdoll::RagdollPlugin{});
        auto& resources = app.getWorld().getResources();
        const aylo::plugins::animation::Animator animator{
            .skeleton = resources.getMut<aylo::plugins::animation::AnimationAssets>()->load("models/leg.glb"),
            .graph = resources.getMut<aylo::plugins::animation::AnimGraphAssets>()->load("leg.animgraph")};
        app.getWorld().spawn(Transform3D{.position = {0.0F, -0.5F, 0.0F}}, Collider3D{.size = {100.0F, 1.0F, 100.0F}});
        leg = app.getWorld().spawn(at, animator, Ragdoll{},
                                   Collider3D{.shape = aylo::plugins::physics::Shape3DType::kCapsule,
                                              .radius = 0.2F,
                                              .halfHeight = 0.3F,
                                              .offset = {0.0F, 0.5F, 0.0F}});
        frames(3);
    }

    [[nodiscard]] aylo::ecs::Components& components() { return app.getWorld().getComponents(); }

    void frames(int count) {
        for (int frame = 0; frame < count; ++frame) {
            app.runFrame();
        }
    }

    void fall(const Ragdoll& ragdoll = {.active = true}) { *components().getMut<Ragdoll>(leg) = ragdoll; }

    void getUp(float blend) { *components().getMut<Ragdoll>(leg) = Ragdoll{.active = false, .blend = blend}; }

    /// @return The entity of the ragdoll's body on @p bone, or a null one.
    [[nodiscard]] Entity part(std::string_view bone) {
        aylo::ecs::QueryState<const RagdollPart> parts{components()};
        for (auto [entity, part] : parts.iter(0)) {
            if (part.animator == leg && part.bone == boneId(bone)) {
                return entity;
            }
        }
        return {};
    }

    [[nodiscard]] std::size_t partCount() {
        aylo::ecs::QueryState<const RagdollPart> parts{components()};
        std::size_t count = 0;
        for ([[maybe_unused]] auto found : parts.iter(0)) {
            ++count;
        }
        return count;
    }

    [[nodiscard]] Transform3D transform() { return *components().get<Transform3D>(leg); }

    /// @return Where the bone @p name is drawn, in the world.
    [[nodiscard]] Place bone(std::string_view name) {
        const AnimatorPose& pose = *components().get<AnimatorPose>(leg);
        const Place place = aylo::plugins::ragdoll::placeOf(pose.model.at(pose.skeleton->skeleton.find(name).value()));
        const Transform3D entity = transform();
        const glm::quat turn = aylo::plugins::ragdoll::toQuaternion(entity.rotation);
        return Place{.position = entity.position + (turn * (place.position * entity.scale)),
                     .rotation = turn * place.rotation};
    }
};

/// @return The angle between two rotations, in degrees.
float degreesBetween(const glm::quat& first, const glm::quat& second) {
    return glm::degrees(2.0F * std::acos(std::min(std::abs(glm::dot(first, second)), 1.0F)));
}

/// @return A skeleton of hips with a spine up and an arm to the side, each bone 0.5 m from its parent.
aylo::model::Skeleton makeTorso() {
    aylo::model::Skeleton skeleton;
    skeleton.bones = {{.name = "Hips", .translation = {0.0F, 1.0F, 0.0F}},
                      {.name = "Spine", .parent = 0, .translation = {0.0F, 0.5F, 0.0F}},
                      {.name = "Arm", .parent = 1, .translation = {0.5F, 0.0F, 0.0F}},
                      {.name = "Hand", .parent = 2, .translation = {0.5F, 0.0F, 0.0F}}};
    return skeleton;
}
}  // namespace

TEST(RagdollPlan, HangsEachBodyFromItsNearestAncestorWithABody) {
    // The arm first, as a file may list them; the spine between has no body.
    const std::vector<GraphRagdollBody> bodies{{.bone = "Arm"}, {.bone = "Tail"}, {.bone = "Hips"}};
    const RagdollPlan plan = aylo::plugins::ragdoll::makeRagdollPlan(makeTorso(), bodies);

    ASSERT_EQ(plan.bodies.size(), 2U);
    EXPECT_EQ(plan.listed, 3U);
    EXPECT_EQ(plan.problems.size(), 1U) << "the skeleton has no tail";
    EXPECT_EQ(plan.bodies.at(0).description.bone, "Hips");
    EXPECT_EQ(plan.bodies.at(0).listed, 2U);
    EXPECT_FALSE(plan.bodies.at(0).parent);
    EXPECT_EQ(plan.bodies.at(1).parent, std::optional<std::size_t>{0});
}

TEST(RagdollPlan, ABodyIsACapsuleFromItsBoneToItsTip) {
    const std::vector<GraphRagdollBody> bodies{{.bone = "Hips", .radius = 0.1F}, {.bone = "Arm", .radius = 0.1F}};
    const RagdollPlan plan = aylo::plugins::ragdoll::makeRagdollPlan(makeTorso(), bodies);
    ASSERT_EQ(plan.bodies.size(), 2U);
    const PlannedBody& arm = plan.bodies.at(1);

    const Place place = aylo::plugins::ragdoll::bodyPlaceOf(arm, arm.rest, 1.0F);
    EXPECT_NEAR(glm::distance(place.position, glm::vec3{0.75F, 1.5F, 0.0F}), 0.0F, 1e-5F);
    EXPECT_NEAR(glm::distance(place.rotation * glm::vec3{0.0F, 1.0F, 0.0F}, glm::vec3{1.0F, 0.0F, 0.0F}), 0.0F, 1e-5F);
    const Collider3D collider = aylo::plugins::ragdoll::colliderOf(arm, 2.0F);
    EXPECT_FLOAT_EQ(collider.radius, 0.2F);
    EXPECT_FLOAT_EQ(collider.halfHeight, 0.3F) << "half a metre long at scale 1, its round ends included";

    const Place back = aylo::plugins::ragdoll::bonePlaceOf(arm, place, 1.0F);
    EXPECT_NEAR(glm::distance(back.position, arm.rest.position), 0.0F, 1e-5F);
    EXPECT_NEAR(degreesBetween(back.rotation, arm.rest.rotation), 0.0F, 0.1F);

    // Both sides of the joint are the arm's bone, at rest.
    const auto joint = aylo::plugins::ragdoll::jointOf(arm, plan.bodies.at(0), Entity{}, 1.0F);
    const Place hips = aylo::plugins::ragdoll::bodyPlaceOf(plan.bodies.at(0), plan.bodies.at(0).rest, 1.0F);
    EXPECT_NEAR(glm::distance(place.position + (place.rotation * joint.anchor), arm.rest.position), 0.0F, 1e-5F);
    EXPECT_NEAR(glm::distance(hips.position + (hips.rotation * joint.connectedAnchor), arm.rest.position), 0.0F, 1e-5F);
}

TEST(RagdollPlan, TheHeadingOfAFallenBodyIsWhereItWouldFaceStanding) {
    const glm::quat left = glm::angleAxis(1.0F, glm::vec3{0.0F, 1.0F, 0.0F});
    const glm::quat onItsBack = glm::angleAxis(-glm::pi<float>() / 2.0F, glm::vec3{1.0F, 0.0F, 0.0F});

    const auto heading = aylo::plugins::ragdoll::headingOf(left * onItsBack);
    ASSERT_TRUE(heading);
    EXPECT_NEAR(degreesBetween(*heading, left), 0.0F, 0.1F);
    EXPECT_FALSE(aylo::plugins::ragdoll::headingOf(glm::quat{0.0F, 1.0F, 0.0F, 0.0F})) << "upside down";
}

TEST(Ragdoll, ACharacterFallsInOnePieceAndItsEntityFollows) {
    LegApp fixture;
    ASSERT_NEAR(fixture.bone("Hip").position.y, kHipUp, 1e-3F);
    fixture.fall({.active = true, .velocity = {0.0F, 0.0F, 1.5F}});
    fixture.frames(1);
    EXPECT_EQ(fixture.partCount(), 3U);
    fixture.frames(3 * kSecond);

    EXPECT_LT(fixture.bone("Hip").position.y, kFallen) << "it lies on the ground";
    EXPECT_GT(fixture.bone("Hip").position.y, 0.0F) << "and not under it";
    EXPECT_NEAR(glm::distance(fixture.bone("Hip").position, fixture.bone("Knee").position), kThigh, 1e-3F);
    const Transform3D body = *fixture.components().get<Transform3D>(fixture.part("Knee"));
    EXPECT_LT(glm::distance(body.position, fixture.bone("Knee").position), 0.3F);

    const Transform3D entity = fixture.transform();
    EXPECT_NEAR(entity.position.x, fixture.bone("Hip").position.x, 1e-3F);
    EXPECT_NEAR(entity.position.z, fixture.bone("Hip").position.z, 1e-3F);
    EXPECT_NEAR(entity.position.y, 0.0F, 0.02F) << "the entity stays on the ground under the hips";
    EXPECT_FALSE(fixture.components().get<Collider3D>(fixture.leg)) << "its own body is out of the way";
}

TEST(Ragdoll, TheBodiesStayTogetherAndWithinTheirLimits) {
    LegApp fixture;
    fixture.fall({.active = true, .velocity = {1.0F, 2.0F, -3.0F}});
    fixture.frames(1);
    const aylo::plugins::animation::AnimatorPose& pose = *fixture.components().get<AnimatorPose>(fixture.leg);
    const RagdollPlan plan = aylo::plugins::ragdoll::makeRagdollPlan(
        pose.skeleton->skeleton, aylo::plugins::animation::readAnimGraph(kGraph, "leg.animgraph").ragdoll);
    const glm::quat kneeAtRest = glm::inverse(plan.bodies.at(0).rest.rotation) * plan.bodies.at(1).rest.rotation;
    float apart = 0.0F;
    float last = 0.0F;
    float bent = 0.0F;
    for (int frame = 0; frame < 2 * kSecond; ++frame) {
        fixture.frames(1);
        const auto placeOf = [&](std::string_view name, std::size_t index) {
            const Transform3D body = *fixture.components().get<Transform3D>(fixture.part(name));
            return aylo::plugins::ragdoll::bonePlaceOf(
                plan.bodies.at(index),
                Place{.position = body.position, .rotation = aylo::plugins::ragdoll::toQuaternion(body.rotation)},
                1.0F);
        };
        const Place hip = placeOf("Hip", 0);
        const Place knee = placeOf("Knee", 1);
        const glm::vec3 jointOnHip =
            hip.position + (hip.rotation * (glm::inverse(plan.bodies.at(0).rest.rotation) *
                                            (plan.bodies.at(1).rest.position - plan.bodies.at(0).rest.position)));
        last = glm::distance(jointOnHip, knee.position);
        apart = std::max(apart, last);
        bent = std::max(bent, degreesBetween(glm::inverse(hip.rotation) * knee.rotation, kneeAtRest));
    }
    EXPECT_LT(apart, kShockSlack);
    EXPECT_LT(last, kRestSlack);
    EXPECT_LT(bent, 125.0F);
}

TEST(Ragdoll, ItGetsUpWhereItLiesWithABlend) {
    LegApp fixture;
    fixture.fall({.active = true, .velocity = {0.0F, 0.0F, 1.5F}});
    fixture.frames(3 * kSecond);
    const Place lying = fixture.bone("Hip");
    const glm::vec3 before = fixture.transform().position;

    fixture.getUp(0.5F);
    fixture.frames(2);
    EXPECT_NEAR(glm::distance(fixture.bone("Hip").position, lying.position), 0.0F, 0.05F) << "no jump";
    EXPECT_LT(degreesBetween(fixture.bone("Hip").rotation, lying.rotation), 5.0F);
    EXPECT_EQ(fixture.partCount(), 0U);
    EXPECT_TRUE(fixture.components().get<Collider3D>(fixture.leg)) << "its own body is back";
    EXPECT_NEAR(glm::distance(fixture.transform().position, before), 0.0F, 0.02F);
    EXPECT_NEAR(fixture.transform().rotation.x, 0.0F, 1e-5F) << "the entity stands";
    EXPECT_NEAR(fixture.transform().rotation.z, 0.0F, 1e-5F);

    fixture.frames(kSecond / 4);
    const float halfway = fixture.bone("Hip").position.y;
    EXPECT_GT(halfway, lying.position.y + 0.1F);
    EXPECT_LT(halfway, kHipUp - 0.1F);

    fixture.frames(kSecond / 2);
    EXPECT_NEAR(fixture.bone("Hip").position.y, fixture.transform().position.y + kHipUp, 1e-3F);
    EXPECT_NEAR(glm::distance(fixture.bone("Hip").position, fixture.bone("Knee").position), kThigh, 1e-3F);
}

TEST(Ragdoll, ItFallsAgainFromAnUnfinishedBlend) {
    LegApp fixture;
    fixture.fall({.active = true, .velocity = {0.0F, 0.0F, 1.5F}});
    fixture.frames(3 * kSecond);
    fixture.getUp(1.0F);
    fixture.frames(kSecond / 2);
    const float halfway = fixture.bone("Hip").position.y;

    fixture.fall();
    fixture.frames(2);
    EXPECT_EQ(fixture.partCount(), 3U);
    EXPECT_NEAR(fixture.bone("Hip").position.y, halfway, 0.1F) << "from the pose it was drawn in";
    fixture.frames(2 * kSecond);
    EXPECT_LT(fixture.bone("Hip").position.y, kFallen);
}

TEST(Ragdoll, ItKeepsTheSpeedItsEntityHad) {
    LegApp fixture;
    for (int frame = 0; frame < 5; ++frame) {
        fixture.components().getMut<Transform3D>(fixture.leg)->position.x += 0.1F;  // 5 m/s
        fixture.frames(1);
    }
    fixture.fall();
    const float start = fixture.transform().position.x;
    fixture.components().getMut<Transform3D>(fixture.leg)->position.x += 0.1F;
    fixture.frames(1 + (kSecond / 5));

    EXPECT_NEAR(fixture.bone("Hip").position.x - start, 1.0F, 0.25F) << "a fifth of a second at 5 m/s";
}

TEST(Ragdoll, AScaledAndTurnedCharacterFallsAtItsSize) {
    const glm::quat turn = glm::angleAxis(1.0F, glm::vec3{0.0F, 1.0F, 0.0F});
    LegApp fixture{kGraph, Transform3D{.position = {3.0F, 0.0F, 4.0F},
                                       .rotation = {turn.x, turn.y, turn.z, turn.w},
                                       .scale = glm::vec3{2.0F}}};
    fixture.fall({.active = true, .velocity = {1.0F, 0.0F, 1.0F}});
    fixture.frames(1);
    EXPECT_FLOAT_EQ(fixture.components().get<Collider3D>(fixture.part("Knee"))->radius, 0.1F);
    fixture.frames(3 * kSecond);

    EXPECT_LT(fixture.bone("Hip").position.y, 0.6F);
    EXPECT_NEAR(glm::distance(fixture.bone("Hip").position, fixture.bone("Knee").position), 2.0F * kThigh, 1e-2F);
    EXPECT_NEAR(glm::distance(fixture.transform().scale, glm::vec3{2.0F}), 0.0F, 1e-5F);
}

TEST(Ragdoll, TheHitboxesOfTheCharacterDoNotPushItsBodies) {
    LegApp fixture;
    const Entity hitbox = fixture.app.getWorld().spawn(
        Transform3D{}, aylo::plugins::animation::BoneHitbox{.animator = fixture.leg, .bone = boneId("Knee")},
        Collider3D{.shape = aylo::plugins::physics::Shape3DType::kSphere, .radius = 0.3F},
        aylo::plugins::physics::RigidBody{.type = aylo::plugins::physics::BodyType::kKinematic});
    fixture.frames(3);
    fixture.fall({.active = true, .velocity = {0.0F, 0.0F, 1.5F}});
    fixture.frames(3 * kSecond);

    EXPECT_LT(fixture.bone("Hip").position.y, kFallen);
    EXPECT_NEAR(glm::distance(fixture.components().get<Transform3D>(hitbox)->position, fixture.bone("Knee").position),
                0.0F, 1e-3F)
        << "the hitbox follows the fallen bone";
}

TEST(Ragdoll, ItsBodiesGoWithItsEntity) {
    LegApp fixture;
    fixture.fall();
    fixture.frames(5);
    ASSERT_EQ(fixture.partCount(), 3U);
    fixture.app.getWorld().despawn(fixture.leg);
    fixture.frames(2);
    EXPECT_EQ(fixture.partCount(), 0U);
}

TEST(Ragdoll, ARemovedRagdollEndsAtOnce) {
    LegApp fixture;
    fixture.fall();
    fixture.frames(5);
    fixture.components().remove<Ragdoll>(fixture.leg);
    fixture.frames(3);
    EXPECT_EQ(fixture.partCount(), 0U);
    EXPECT_NEAR(fixture.bone("Hip").position.y, fixture.transform().position.y + kHipUp, 1e-3F);
    EXPECT_TRUE(fixture.components().get<Collider3D>(fixture.leg));
}

TEST(Ragdoll, WithoutASectionTheAnimationGoesOn) {
    LegApp fixture{"[state name=\"stand\"]\n"};
    fixture.fall();
    fixture.frames(5);
    EXPECT_EQ(fixture.partCount(), 0U);
    EXPECT_NEAR(fixture.bone("Hip").position.y, kHipUp, 1e-3F);
    EXPECT_TRUE(fixture.components().get<Collider3D>(fixture.leg));
}

TEST(Ragdoll, ARagdollAtRestIsNotSentAgain) {
    LegApp fixture;
    fixture.fall({.active = true, .velocity = {0.0F, 0.0F, 1.5F}});
    fixture.frames(8 * kSecond);
    const RagdollPose settled = *fixture.components().get<RagdollPose>(fixture.leg);
    EXPECT_EQ(settled.rotations.size(), 3U);
    fixture.frames(kSecond);
    EXPECT_EQ(*fixture.components().get<RagdollPose>(fixture.leg), settled);
}

TEST(Ragdoll, AGraphEditedMeanwhileChangesTheNextFallOnly) {
    LegApp fixture;
    const auto edit = [&fixture](std::string_view text) {
        auto& resources = fixture.app.getWorld().getResources();
        const auto graph = fixture.components().get<aylo::plugins::animation::Animator>(fixture.leg)->graph;
        return resources.getMut<aylo::plugins::animation::AnimGraphAssets>()->replace(
            graph, aylo::plugins::animation::readAnimGraph(text, "leg.animgraph"));
    };
    fixture.fall({.active = true, .velocity = {0.0F, 0.0F, 1.5F}});
    fixture.frames(kSecond);
    ASSERT_TRUE(edit("[state name=\"stand\"]\n[ragdoll]\nbody = { bone=\"Hip\" }\n"));
    fixture.frames(kSecond);
    EXPECT_EQ(fixture.partCount(), 3U) << "it is down with the bodies it had";
    EXPECT_LT(fixture.bone("Hip").position.y, kFallen);

    fixture.getUp(0.5F);
    fixture.frames(kSecond);
    EXPECT_NEAR(fixture.bone("Hip").position.y, fixture.transform().position.y + kHipUp, 1e-3F);
    fixture.fall();
    fixture.frames(2);
    EXPECT_EQ(fixture.partCount(), 1U);

    // In the middle of a blend too.
    fixture.frames(kSecond);
    fixture.getUp(0.5F);
    fixture.frames(5);
    ASSERT_TRUE(edit(kGraph));
    fixture.frames(2);
    EXPECT_NEAR(fixture.bone("Hip").position.y, fixture.transform().position.y + kHipUp, 1e-3F);
}
