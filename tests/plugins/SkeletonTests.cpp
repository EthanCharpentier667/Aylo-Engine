/*
** EPITECH PROJECT, 2026
** aylo
** File description:
** SkeletonTests
*/

#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <glm/ext/matrix_float4x4.hpp>
#include <glm/ext/quaternion_float.hpp>
#include <glm/ext/quaternion_geometric.hpp>
#include <glm/ext/vector_float3.hpp>
#include <glm/ext/vector_float4.hpp>
#include <glm/geometric.hpp>
#include <glm/gtc/quaternion.hpp>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "SkinnedModels.hpp"
#include "TestModels.hpp"
#include "aylo/model/Clip.hpp"
#include "aylo/model/Model.hpp"
#include "aylo/model/ModelLoader.hpp"
#include "aylo/model/Skeleton.hpp"
#include "aylo/model/detail/SkeletonLayout.hpp"
#include "core/asset/exceptions/AssetExceptions.hpp"
#include "core/vfs/DirectorySource.hpp"

namespace {
using aylo::model::Animations;
using aylo::model::Model;
using aylo::test::plugins::AssetsFolder;
using aylo::test::plugins::bytesOf;

/// @brief The skinned test models, written under models/.
class SkinnedFiles {
  public:
    SkinnedFiles() {
        _assets.write("models/bar.glb", bytesOf(aylo::test::plugins::kSkinnedBarGlb));
        _assets.write("models/bar.fbx", bytesOf(aylo::test::plugins::kSkinnedBarFbx));
        _assets.write("models/bend.fbx", bytesOf(aylo::test::plugins::kBendOnlyFbx));
        _assets.write("models/quad.obj", aylo::test::plugins::kQuadObj);
    }

    [[nodiscard]] const aylo::core::vfs::DirectorySource& source() const { return _source; }

  private:
    AssetsFolder _assets;
    aylo::core::vfs::DirectorySource _source{_assets.root()};
};

/// @return Where vertex @p vertex of @p model goes with its skeleton at rest.
glm::vec3 skinnedAtRest(const Model& model, std::size_t vertex) {
    const std::vector<glm::mat4> rest = model.skeleton.restPose();
    glm::vec4 moved{0.0F};
    for (glm::length_t slot = 0; slot < 4; ++slot) {
        const float weight = model.mesh.weights.at(vertex)[slot];
        const std::size_t bone = model.mesh.joints.at(vertex)[slot];
        moved += weight * (rest.at(bone) * model.skeleton.bones.at(bone).inverseBind *
                           glm::vec4{model.mesh.vertices.at(vertex).position, 1.0F});
    }
    return glm::vec3{moved};
}

/// @brief Checks that @p model's skeleton has Root and Tip, Tip below Root, and that at rest every vertex stays where
/// the file puts it, the bottom of the bar following Root and its top Tip.
void expectRestingBar(const Model& model) {
    const std::optional<std::uint32_t> root = model.skeleton.find("Root");
    const std::optional<std::uint32_t> tip = model.skeleton.find("Tip");
    ASSERT_TRUE(root && tip);
    EXPECT_EQ(model.skeleton.bones.at(*tip).parent, static_cast<std::int32_t>(*root));
    ASSERT_EQ(model.mesh.joints.size(), model.mesh.vertices.size());
    ASSERT_EQ(model.mesh.weights.size(), model.mesh.vertices.size());
    bool sawTop = false;
    bool sawBottom = false;
    for (std::size_t vertex = 0; vertex < model.mesh.vertices.size(); ++vertex) {
        const glm::vec3 position = model.mesh.vertices.at(vertex).position;
        const glm::vec3 skinned = skinnedAtRest(model, vertex);
        EXPECT_NEAR(glm::distance(skinned, position), 0.0F, 1e-4F) << "vertex " << vertex;
        const glm::vec4 weights = model.mesh.weights.at(vertex);
        EXPECT_NEAR(weights.x + weights.y + weights.z + weights.w, 1.0F, 1e-5F);
        if (position.y > 1.9F) {
            sawTop = true;
            EXPECT_EQ(model.mesh.joints.at(vertex).x, *tip);
            EXPECT_NEAR(weights.x, 1.0F, 1e-5F);
        } else if (position.y < 0.1F) {
            sawBottom = true;
            EXPECT_EQ(model.mesh.joints.at(vertex).x, *root);
            EXPECT_NEAR(weights.x, 1.0F, 1e-5F);
        }
    }
    EXPECT_TRUE(sawTop && sawBottom);
}

/// @return The angle in degrees between the first and the last rotation of bone @p bone in @p clip.
float turnOf(const aylo::model::Clip& clip, std::uint32_t bone) {
    for (const aylo::model::Track& track : clip.tracks) {
        if (track.bone == bone && track.target == aylo::model::TrackTarget::kRotation) {
            const glm::vec4 first = track.values.front();
            const glm::vec4 last = track.values.back();
            const glm::quat a{first.w, first.x, first.y, first.z};
            const glm::quat b{last.w, last.x, last.y, last.z};
            const float dot = std::min(1.0F, std::abs(glm::dot(glm::normalize(a), glm::normalize(b))));
            return glm::degrees(2.0F * std::acos(dot));
        }
    }
    return 0.0F;
}

/// @brief Checks that @p animations hold Bend: about a second long, turning Tip by 90 degrees.
void expectBend(const Animations& animations) {
    ASSERT_EQ(animations.clips.size(), 1U);
    const aylo::model::Clip& bend = animations.clips.front();
    EXPECT_NE(bend.name.find("Bend"), std::string::npos) << bend.name;
    EXPECT_NEAR(bend.duration, 1.0F, 0.05F);
    const std::optional<std::uint32_t> tip = animations.skeleton.find("Tip");
    ASSERT_TRUE(tip);
    EXPECT_NEAR(turnOf(bend, *tip), 90.0F, 0.5F);
    for (const aylo::model::Track& track : bend.tracks) {
        EXPECT_LT(track.bone, animations.skeleton.bones.size());
        EXPECT_FALSE(track.times.empty());
        EXPECT_TRUE(std::ranges::is_sorted(track.times));
    }
}
}  // namespace

TEST(Skeleton, AGltfSkinRestsWhereTheFilePutsItsVertices) {
    const SkinnedFiles files;
    expectRestingBar(aylo::model::loadModel("models/bar.glb", files.source()));
}

TEST(Skeleton, AnFbxSkinRestsWhereTheFilePutsItsVertices) {
    const SkinnedFiles files;
    expectRestingBar(aylo::model::loadModel("models/bar.fbx", files.source()));
}

TEST(Skeleton, ReadsTheClipOfAGltfFile) {
    const SkinnedFiles files;
    expectBend(aylo::model::loadAnimations("models/bar.glb", files.source()));
}

TEST(Skeleton, ReadsTheClipOfAnFbxFile) {
    const SkinnedFiles files;
    expectBend(aylo::model::loadAnimations("models/bar.fbx", files.source()));
}

TEST(Skeleton, ReadsAFileOfAnimationsWithoutAMesh) {
    const SkinnedFiles files;
    const Animations bend = aylo::model::loadAnimations("models/bend.fbx", files.source());
    expectBend(bend);
    // Its bones have the names of the model's: a clip of this file drives the bar's skeleton by name.
    const Model bar = aylo::model::loadModel("models/bar.fbx", files.source());
    for (const aylo::model::Bone& bone : bend.skeleton.bones) {
        EXPECT_TRUE(bar.skeleton.find(bone.name)) << bone.name;
    }
    EXPECT_THROW(static_cast<void>(aylo::model::loadModel("models/bend.fbx", files.source())),
                 aylo::core::asset::exceptions::AssetLoadException);
}

TEST(Skeleton, AModelWithNothingThatMovesHasNoSkeleton) {
    const SkinnedFiles files;
    const Model quad = aylo::model::loadModel("models/quad.obj", files.source());
    EXPECT_TRUE(quad.skeleton.bones.empty());
    EXPECT_TRUE(quad.mesh.joints.empty());
    const Animations none = aylo::model::loadAnimations("models/quad.obj", files.source());
    EXPECT_TRUE(none.clips.empty());
}

TEST(Skeleton, KeepsTheFourStrongestInfluencesScaledToOne) {
    const auto made = aylo::model::detail::strongestInfluences({{1, 0.1F}, {2, 0.4F}, {3, 0.2F}, {4, 0.2F}, {5, 0.1F}});
    ASSERT_TRUE(made);
    EXPECT_EQ(made->bones.x, 2);
    EXPECT_NEAR(made->weights.x + made->weights.y + made->weights.z + made->weights.w, 1.0F, 1e-6F);
    EXPECT_NEAR(made->weights.x, 0.4F / 0.9F, 1e-6F);
    EXPECT_FALSE(aylo::model::detail::strongestInfluences({{1, 0.0F}, {2, -1.0F}}));
}

TEST(Skeleton, FindsABoneByNameAndComposesItsRestPose) {
    aylo::model::Skeleton skeleton;
    skeleton.bones.push_back(aylo::model::Bone{.name = "a", .translation = {0.0F, 1.0F, 0.0F}});
    skeleton.bones.push_back(aylo::model::Bone{.name = "b", .parent = 0, .translation = {0.0F, 2.0F, 0.0F}});
    EXPECT_EQ(skeleton.find("b"), 1U);
    EXPECT_FALSE(skeleton.find("c"));
    const std::vector<glm::mat4> rest = skeleton.restPose();
    EXPECT_FLOAT_EQ(rest.at(1)[3].y, 3.0F);
}
