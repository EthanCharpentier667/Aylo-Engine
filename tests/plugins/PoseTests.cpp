/*
** EPITECH PROJECT, 2026
** aylo
** File description:
** PoseTests
*/

#include <gtest/gtest.h>

#include <chrono>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <format>
#include <glm/ext/matrix_float4x4.hpp>
#include <glm/ext/quaternion_float.hpp>
#include <glm/ext/quaternion_geometric.hpp>
#include <glm/ext/quaternion_trigonometric.hpp>
#include <glm/ext/scalar_constants.hpp>
#include <glm/ext/vector_float3.hpp>
#include <glm/ext/vector_float4.hpp>
#include <glm/geometric.hpp>
#include <iostream>
#include <optional>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

#include "SkinnedModels.hpp"
#include "TestModels.hpp"
#include "aylo/model/Clip.hpp"
#include "aylo/model/Model.hpp"
#include "aylo/model/ModelLoader.hpp"
#include "aylo/model/Skeleton.hpp"
#include "core/vfs/DirectorySource.hpp"
#include "plugins/animation/Pose.hpp"

namespace {
using aylo::model::Interpolation;
using aylo::model::TrackTarget;
using aylo::plugins::animation::BoneTransform;
using aylo::plugins::animation::Pose;

/// @return A skeleton of one bone named @p name, at the origin.
aylo::model::Skeleton oneBone(const std::string& name = "bone") {
    aylo::model::Skeleton skeleton;
    skeleton.bones.push_back(aylo::model::Bone{.name = name});
    return skeleton;
}

/// @return A clip of one track of bone 0.
aylo::model::Clip clipOf(aylo::model::Track track) {
    track.bone = 0;
    aylo::model::Clip clip{.name = "test", .duration = track.times.back()};
    clip.tracks.push_back(std::move(track));
    return clip;
}

/// @return The translation of the only bone of a skeleton after sampling @p clip at @p time.
glm::vec3 translationAt(const aylo::model::Clip& clip, float time) {
    const aylo::model::Skeleton skeleton = oneBone();
    Pose pose = aylo::plugins::animation::restPoseOf(skeleton);
    aylo::plugins::animation::sampleClip(aylo::plugins::animation::bindClip(clip, skeleton, skeleton), time, pose);
    return pose.at(0).translation;
}

/// @return The angle in degrees between two rotations.
float degreesBetween(const glm::quat& a, const glm::quat& b) {
    return glm::degrees(2.0F * std::acos(std::min(1.0F, std::abs(glm::dot(a, b)))));
}

/// @brief A skinned test model, `models/bar.glb` or `models/bar.fbx`, with its own animations and those of the FBX
/// file holding only the armature and its action, `models/bend.fbx`.
struct SkinnedBar {
    aylo::test::plugins::AssetsFolder assets;
    aylo::core::vfs::DirectorySource source{assets.root()};
    aylo::model::Model model;
    aylo::model::Animations own;
    aylo::model::Animations fbxOnly;

    explicit SkinnedBar(const std::string& path = "models/bar.glb") {
        assets.write("models/bar.glb", aylo::test::plugins::bytesOf(aylo::test::plugins::kSkinnedBarGlb));
        assets.write("models/bar.fbx", aylo::test::plugins::bytesOf(aylo::test::plugins::kSkinnedBarFbx));
        assets.write("models/bend.fbx", aylo::test::plugins::bytesOf(aylo::test::plugins::kBendOnlyFbx));
        model = aylo::model::loadModel(path, source);
        own = aylo::model::loadAnimations(path, source);
        fbxOnly = aylo::model::loadAnimations("models/bend.fbx", source);
    }

    /// @return Where vertex @p vertex of the bar goes with the joint matrices @p joints.
    [[nodiscard]] glm::vec3 skinned(std::size_t vertex, const std::vector<glm::mat4>& joints) const {
        glm::vec4 moved{0.0F};
        for (glm::length_t slot = 0; slot < 4; ++slot) {
            moved += model.mesh.weights.at(vertex)[slot] * (joints.at(model.mesh.joints.at(vertex)[slot]) *
                                                            glm::vec4{model.mesh.vertices.at(vertex).position, 1.0F});
        }
        return glm::vec3{moved};
    }

    /// @return The joint matrices of the bar's skeleton with @p clip, of a file whose skeleton is @p from, at @p time.
    [[nodiscard]] std::vector<glm::mat4> jointsAt(const aylo::model::Clip& clip, const aylo::model::Skeleton& from,
                                                  float time) const {
        Pose pose = aylo::plugins::animation::restPoseOf(model.skeleton);
        aylo::plugins::animation::sampleClip(aylo::plugins::animation::bindClip(clip, from, model.skeleton), time,
                                             pose);
        std::vector<glm::mat4> world;
        std::vector<glm::mat4> joints;
        aylo::plugins::animation::toModelSpace(model.skeleton, pose, world);
        aylo::plugins::animation::jointMatrices(model.skeleton, world, joints);
        return joints;
    }

    /// @return The index of a vertex at the top of the bar.
    [[nodiscard]] std::size_t topVertex() const {
        for (std::size_t vertex = 0; vertex < model.mesh.vertices.size(); ++vertex) {
            if (model.mesh.vertices.at(vertex).position.y > 1.9F) {
                return vertex;
            }
        }
        return 0;
    }
};
}  // namespace

TEST(Pose, SamplesStepLinearAndCubicKeys) {
    aylo::model::Track track{.target = TrackTarget::kTranslation,
                             .interpolation = Interpolation::kLinear,
                             .times = {1.0F, 3.0F},
                             .values = {glm::vec4{0.0F}, glm::vec4{4.0F, 0.0F, 0.0F, 0.0F}}};
    const aylo::model::Clip linear = clipOf(track);
    EXPECT_FLOAT_EQ(translationAt(linear, 2.0F).x, 2.0F);
    EXPECT_FLOAT_EQ(translationAt(linear, 0.0F).x, 0.0F);   // before the first key: the first key
    EXPECT_FLOAT_EQ(translationAt(linear, 10.0F).x, 4.0F);  // after the last: the last
    EXPECT_FLOAT_EQ(translationAt(linear, 3.0F).x, 4.0F);

    track.interpolation = Interpolation::kStep;
    const aylo::model::Clip step = clipOf(track);
    EXPECT_FLOAT_EQ(translationAt(step, 2.9F).x, 0.0F);
    EXPECT_FLOAT_EQ(translationAt(step, 3.0F).x, 4.0F);

    // Hermite: in-tangent, value, out-tangent per key; the out-tangent of the first key is 1 unit per second.
    track.interpolation = Interpolation::kCubicSpline;
    track.values = {glm::vec4{0.0F},
                    glm::vec4{0.0F},
                    glm::vec4{1.0F, 0.0F, 0.0F, 0.0F},
                    glm::vec4{0.0F},
                    glm::vec4{4.0F, 0.0F, 0.0F, 0.0F},
                    glm::vec4{0.0F}};
    const aylo::model::Clip cubic = clipOf(track);
    EXPECT_FLOAT_EQ(translationAt(cubic, 1.0F).x, 0.0F);
    EXPECT_FLOAT_EQ(translationAt(cubic, 3.0F).x, 4.0F);
    // t = 0.5 over 2 s: 0.5 * 4 + (0.125 - 0.5 + 0.5) * 2 * 1 = 2.25.
    EXPECT_FLOAT_EQ(translationAt(cubic, 2.0F).x, 2.25F);
}

TEST(Pose, InterpolatesRotationsTheShorterWay) {
    const glm::quat quarter = glm::angleAxis(glm::half_pi<float>(), glm::vec3{0.0F, 1.0F, 0.0F});
    const glm::quat negated = -quarter;  // the same rotation, the other side of the sphere
    const aylo::model::Clip clip = clipOf(aylo::model::Track{
        .target = TrackTarget::kRotation,
        .interpolation = Interpolation::kLinear,
        .times = {0.0F, 1.0F},
        .values = {glm::vec4{0.0F, 0.0F, 0.0F, 1.0F}, glm::vec4{negated.x, negated.y, negated.z, negated.w}}});
    const aylo::model::Skeleton skeleton = oneBone();
    Pose pose = aylo::plugins::animation::restPoseOf(skeleton);
    aylo::plugins::animation::sampleClip(aylo::plugins::animation::bindClip(clip, skeleton, skeleton), 0.5F, pose);
    EXPECT_NEAR(degreesBetween(pose.at(0).rotation, glm::angleAxis(glm::quarter_pi<float>(), glm::vec3{0, 1, 0})), 0.0F,
                0.1F);
}

TEST(Pose, ASampledPoseMatchesTheKeysOfTheFile) {
    const SkinnedBar bar;
    const aylo::model::Clip& bend = bar.own.clips.at(0);
    const auto bound = aylo::plugins::animation::bindClip(bend, bar.own.skeleton, bar.own.skeleton);
    for (const aylo::model::Track& track : bend.tracks) {
        const std::size_t perKey = track.interpolation == Interpolation::kCubicSpline ? 3 : 1;
        const std::size_t valueOf = perKey == 3 ? 1 : 0;
        for (std::size_t key = 0; key < track.times.size(); ++key) {
            Pose pose = aylo::plugins::animation::restPoseOf(bar.own.skeleton);
            aylo::plugins::animation::sampleClip(bound, track.times.at(key), pose);
            const glm::vec4 expected = track.values.at((key * perKey) + valueOf);
            const BoneTransform& got = pose.at(track.bone);
            switch (track.target) {
                case TrackTarget::kTranslation:
                    EXPECT_NEAR(glm::distance(got.translation, glm::vec3{expected}), 0.0F, 1e-5F);
                    break;
                case TrackTarget::kScale:
                    EXPECT_NEAR(glm::distance(got.scale, glm::vec3{expected}), 0.0F, 1e-5F);
                    break;
                case TrackTarget::kRotation:
                    EXPECT_NEAR(degreesBetween(got.rotation, glm::normalize(glm::quat{expected.w, expected.x,
                                                                                      expected.y, expected.z})),
                                0.0F, 0.05F);
                    break;
            }
        }
    }
}

TEST(Pose, AtRestEveryJointMatrixIsTheIdentity) {
    const SkinnedBar bar;
    std::vector<glm::mat4> world;
    std::vector<glm::mat4> joints;
    aylo::plugins::animation::toModelSpace(bar.model.skeleton, aylo::plugins::animation::restPoseOf(bar.model.skeleton),
                                           world);
    aylo::plugins::animation::jointMatrices(bar.model.skeleton, world, joints);
    for (const glm::mat4& joint : joints) {
        for (glm::length_t column = 0; column < 4; ++column) {
            EXPECT_NEAR(glm::distance(joint[column], glm::mat4{1.0F}[column]), 0.0F, 1e-4F);
        }
    }
}

TEST(Pose, TheBendClipFoldsTheTopOfTheBar) {
    for (const char* path : {"models/bar.glb", "models/bar.fbx"}) {
        SCOPED_TRACE(path);
        const SkinnedBar bar{path};
        const aylo::model::Clip& bend = bar.own.clips.at(0);
        const std::size_t top = bar.topVertex();
        const glm::vec3 rest = bar.model.mesh.vertices.at(top).position;
        const glm::vec3 folded = bar.skinned(top, bar.jointsAt(bend, bar.own.skeleton, bend.duration));
        // A quarter turn of Tip around X, about its head at (0, 1, 0): the top ring (0.1 m wide), 1 m above it, ends
        // 1 m beside it.
        const glm::vec3 joint{0.0F, 1.0F, 0.0F};
        EXPECT_NEAR(glm::distance(folded, joint), glm::distance(rest, joint), 1e-3F);
        EXPECT_NEAR(folded.y, 1.0F, 0.15F);
        EXPECT_NEAR(std::abs(folded.z), 1.0F, 0.15F);
    }
}

// The workflow of Mixamo: the character in one FBX file, each animation in another, from the same exporter. Files of
// different exporters may give the same bones other rest frames (Blender's FBX turns and scales its armature, its glTF
// does not): with no retargeting, a character's files come from one exporter.
TEST(Pose, AClipOfAnotherFileMovesTheBonesOfTheSameNames) {
    const SkinnedBar bar{"models/bar.fbx"};
    const aylo::model::Clip& own = bar.own.clips.at(0);
    const aylo::model::Clip& other = bar.fbxOnly.clips.at(0);
    const auto bound = aylo::plugins::animation::bindClip(other, bar.fbxOnly.skeleton, bar.model.skeleton);
    EXPECT_TRUE(bound.missing.empty()) << bound.missing.front();
    const std::size_t top = bar.topVertex();
    for (const float time : {0.0F, 0.5F, 1.0F}) {
        const glm::vec3 byOwn = bar.skinned(top, bar.jointsAt(own, bar.own.skeleton, time));
        const glm::vec3 byOther = bar.skinned(top, bar.jointsAt(other, bar.fbxOnly.skeleton, time));
        EXPECT_NEAR(glm::distance(byOwn, byOther), 0.0F, 0.02F) << "at " << time << " s";
    }
}

TEST(Pose, ReportsEachBoneTheTargetLacksOnce) {
    aylo::model::Skeleton source = oneBone("Tail");
    source.bones.push_back(aylo::model::Bone{.name = "Head"});
    aylo::model::Clip clip{.name = "wag", .duration = 1.0F};
    for (const std::uint32_t bone : {0U, 0U, 1U}) {
        clip.tracks.push_back(aylo::model::Track{.bone = bone, .times = {0.0F}, .values = {glm::vec4{1.0F}}});
    }
    const auto bound = aylo::plugins::animation::bindClip(clip, source, oneBone("Head"));
    EXPECT_EQ(bound.missing, std::vector<std::string>{"Tail"});
    EXPECT_EQ(bound.bones, (std::vector<std::int32_t>{-1, -1, 0}));
    EXPECT_FLOAT_EQ(bound.getDuration(), 1.0F);
}

TEST(Pose, BlendsAndAddsPoses) {
    const Pose a{BoneTransform{.translation = {0.0F, 0.0F, 0.0F}}};
    const Pose b{BoneTransform{.translation = {2.0F, 0.0F, 0.0F},
                               .rotation = glm::angleAxis(glm::half_pi<float>(), glm::vec3{0, 0, 1}),
                               .scale = glm::vec3{3.0F}}};
    Pose out;
    aylo::plugins::animation::blendPoses(a, b, 0.5F, out);
    EXPECT_FLOAT_EQ(out.at(0).translation.x, 1.0F);
    EXPECT_FLOAT_EQ(out.at(0).scale.x, 2.0F);
    EXPECT_NEAR(degreesBetween(out.at(0).rotation, glm::angleAxis(glm::quarter_pi<float>(), glm::vec3{0, 0, 1})), 0.0F,
                0.1F);

    Pose base{BoneTransform{.translation = {1.0F, 0.0F, 0.0F}}};
    aylo::plugins::animation::addPose(base, b, a, 0.5F);  // half of b's difference from a, on top of base
    EXPECT_FLOAT_EQ(base.at(0).translation.x, 2.0F);
    EXPECT_FLOAT_EQ(base.at(0).scale.x, 2.0F);
    EXPECT_NEAR(degreesBetween(base.at(0).rotation, glm::angleAxis(glm::quarter_pi<float>(), glm::vec3{0, 0, 1})), 0.0F,
                0.1F);

    EXPECT_THROW(aylo::plugins::animation::blendPoses(a, Pose{}, 0.5F, out), std::invalid_argument);
    std::vector<glm::mat4> world;
    EXPECT_THROW(aylo::plugins::animation::toModelSpace(oneBone(), Pose{}, world), std::invalid_argument);
}

// Not run by default: `plugins-tests --gtest_also_run_disabled_tests --gtest_filter=*PoseBenchmark*`, in release.
// 100 characters of 60 bones, each sampling a clip of 30 keys per track, composing and making its joint matrices.
TEST(DISABLED_PoseBenchmark, AHundredCharactersOfSixtyBones) {
    constexpr std::size_t kBones = 60;
    constexpr std::size_t kCharacters = 100;
    constexpr std::size_t kKeys = 30;
    constexpr int kFrames = 1000;
    aylo::model::Skeleton skeleton;
    aylo::model::Clip clip{.name = "walk", .duration = 1.0F};
    for (std::size_t bone = 0; bone < kBones; ++bone) {
        skeleton.bones.push_back(aylo::model::Bone{.name = std::format("bone{}", bone),
                                                   .parent = static_cast<std::int32_t>(bone) - 1,
                                                   .translation = {0.0F, 0.1F, 0.0F}});
        for (const TrackTarget target : {TrackTarget::kTranslation, TrackTarget::kRotation, TrackTarget::kScale}) {
            aylo::model::Track track{.bone = static_cast<std::uint32_t>(bone), .target = target};
            for (std::size_t key = 0; key < kKeys; ++key) {
                const float time = static_cast<float>(key) / static_cast<float>(kKeys - 1);
                const glm::quat turn = glm::angleAxis(time, glm::vec3{0.0F, 0.0F, 1.0F});
                track.times.push_back(time);
                track.values.push_back(target == TrackTarget::kRotation ? glm::vec4{turn.x, turn.y, turn.z, turn.w}
                                                                        : glm::vec4{1.0F, time, 0.0F, 0.0F});
            }
            clip.tracks.push_back(std::move(track));
        }
    }
    const auto bound = aylo::plugins::animation::bindClip(clip, skeleton, skeleton);
    std::vector<Pose> poses(kCharacters, aylo::plugins::animation::restPoseOf(skeleton));
    std::vector<glm::mat4> world;
    std::vector<glm::mat4> joints;
    float checksum = 0.0F;
    const auto start = std::chrono::steady_clock::now();
    for (int frame = 0; frame < kFrames; ++frame) {
        for (std::size_t character = 0; character < kCharacters; ++character) {
            const float time =
                std::fmod((static_cast<float>(frame) / 60.0F) + (static_cast<float>(character) * 0.01F), clip.duration);
            aylo::plugins::animation::sampleClip(bound, time, poses.at(character));
            aylo::plugins::animation::toModelSpace(skeleton, poses.at(character), world);
            aylo::plugins::animation::jointMatrices(skeleton, world, joints);
            checksum += joints.back()[3].y;
        }
    }
    const std::chrono::duration<double, std::micro> elapsed = std::chrono::steady_clock::now() - start;
    std::cout << std::format("[PoseBenchmark] {} characters of {} bones: {:.1f} us per frame (checksum {})\n",
                             kCharacters, kBones, elapsed.count() / kFrames, checksum);
    EXPECT_GT(elapsed.count(), 0.0);
}
