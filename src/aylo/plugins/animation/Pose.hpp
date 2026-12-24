/*
** EPITECH PROJECT, 2026
** aylo
** File description:
** Pose
*/

#pragma once

#include <cstdint>
#include <glm/ext/matrix_float4x4.hpp>
#include <glm/ext/quaternion_float.hpp>
#include <glm/ext/vector_float3.hpp>
#include <span>
#include <string>
#include <vector>

#include "aylo/model/Clip.hpp"
#include "aylo/model/Skeleton.hpp"
#include "plugins/animation/Export.hpp"

namespace aylo::plugins::animation {

/// @brief Where one bone is, relative to its parent.
struct BoneTransform {
    glm::vec3 translation{0.0F};                 ///< Position, in metres.
    glm::quat rotation{1.0F, 0.0F, 0.0F, 0.0F};  ///< Rotation (w, x, y, z), unit length.
    glm::vec3 scale{1.0F};                       ///< Scale.
};

/// @brief A pose: one BoneTransform per bone of a skeleton, in its order, each relative to its parent.
using Pose = std::vector<BoneTransform>;

/// @return The rest pose of @p skeleton: each bone where the file puts it.
[[nodiscard]] AYLO_PLUGIN_ANIMATION_API Pose restPoseOf(const model::Skeleton& skeleton);

/// @brief A clip ready to move the bones of one skeleton: each of its tracks names a bone of that skeleton, found by
/// name in the clip's own file (decision A13 of docs/animation/design.md: no retargeting).
/// @details It points to the clip: the clip must outlive it.
struct AYLO_PLUGIN_ANIMATION_API BoundClip {
    const model::Clip* clip{nullptr};  ///< The clip.
    std::vector<std::int32_t> bones;   ///< Per track of the clip, the bone it moves in the target; -1: none.
    std::vector<std::string> missing;  ///< The bones the clip moves that the target lacks, once each, to report.

    /// @return The clip's length in seconds; 0 without a clip.
    [[nodiscard]] float getDuration() const noexcept;
};

/// @return @p clip, of a file whose skeleton is @p source, bound to the bones of @p target of the same names.
/// @details A track of a bone @p target lacks is left out, and the bone's name is in BoundClip::missing; a bone of
/// @p target the clip does not move keeps the pose it is sampled over. With @p source and @p target the same skeleton,
/// every track keeps its bone.
[[nodiscard]] AYLO_PLUGIN_ANIMATION_API BoundClip bindClip(const model::Clip& clip, const model::Skeleton& source,
                                                           const model::Skeleton& target);

/// @brief Sets the bones @p clip moves in @p pose to their values at @p time seconds, clamped to the keys; leaves the
/// other bones and properties as they are (start from restPoseOf() for a clip alone).
/// @details Step keeps the previous key, linear interpolates (a rotation spherically, the shorter way), cubic spline
/// follows glTF's Hermite curve (a rotation normalized after). At a key's time, the key's value exactly.
AYLO_PLUGIN_ANIMATION_API void sampleClip(const BoundClip& clip, float time, Pose& pose);

/// @brief Writes into @p out the blend of @p from and @p to: @p weight 0 is @p from, 1 is @p to; translations and
/// scales interpolate linearly, rotations spherically the shorter way.
/// @throws std::invalid_argument If the poses do not have the same number of bones.
AYLO_PLUGIN_ANIMATION_API void blendPoses(const Pose& from, const Pose& to, float weight, Pose& out);

/// @brief Writes into @p out the blend of @p from and @p to bone by bone: each bone's weight is in @p weights, in the
/// skeleton's order (a layer's mask times its weight).
/// @throws std::invalid_argument If the poses and the weights do not have the same number of bones.
AYLO_PLUGIN_ANIMATION_API void blendPoses(const Pose& from, const Pose& to, std::span<const float> weights, Pose& out);

/// @brief Adds to @p base what @p additive does on top of @p reference, scaled by @p weight: the translation
/// difference, the rotation difference and the scale ratio (an additive layer: a breath, a recoil).
/// @throws std::invalid_argument If the poses do not have the same number of bones.
AYLO_PLUGIN_ANIMATION_API void addPose(Pose& base, const Pose& additive, const Pose& reference, float weight);

/// @brief Writes into @p model the model-space matrix of each bone of @p pose, a parent applied before its children.
/// @throws std::invalid_argument If @p pose does not have one transform per bone of @p skeleton.
AYLO_PLUGIN_ANIMATION_API void toModelSpace(const model::Skeleton& skeleton, const Pose& pose,
                                            std::vector<glm::mat4>& model);

/// @brief Writes into @p joints the matrix that moves the vertices of each bone: its model-space matrix times its
/// inverse bind matrix (the identity for every bone at the bind pose).
/// @throws std::invalid_argument If @p model does not have one matrix per bone of @p skeleton.
AYLO_PLUGIN_ANIMATION_API void jointMatrices(const model::Skeleton& skeleton, std::span<const glm::mat4> model,
                                             std::vector<glm::mat4>& joints);

/// @return The matrix of @p transform: translate, then rotate, then scale.
[[nodiscard]] AYLO_PLUGIN_ANIMATION_API glm::mat4 matrixOf(const BoneTransform& transform) noexcept;

}  // namespace aylo::plugins::animation
