/*
** EPITECH PROJECT, 2026
** aylo
** File description:
** Pose
*/

#include "plugins/animation/Pose.hpp"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <glm/common.hpp>
#include <glm/ext/matrix_float4x4.hpp>
#include <glm/ext/quaternion_common.hpp>
#include <glm/ext/quaternion_float.hpp>
#include <glm/ext/quaternion_geometric.hpp>
#include <glm/ext/vector_float3.hpp>
#include <glm/ext/vector_float4.hpp>
#include <glm/geometric.hpp>
#include <iterator>
#include <optional>
#include <span>
#include <stdexcept>
#include <string>
#include <vector>

#include "aylo/model/Clip.hpp"
#include "aylo/model/Skeleton.hpp"

namespace aylo::plugins::animation {
namespace {
/// @return @p value, a quaternion stored as (x, y, z, w).
glm::quat quatOf(const glm::vec4& value) noexcept { return glm::quat{value.w, value.x, value.y, value.z}; }

/// @return The spherical interpolation from @p from to @p to, the shorter way, unit length.
glm::quat slerpShort(const glm::quat& from, glm::quat to, float weight) noexcept {
    if (glm::dot(from, to) < 0.0F) {
        to = -to;
    }
    return glm::normalize(glm::slerp(from, to, weight));
}

/// @brief Where a time falls among the keys of a track.
struct KeySpan {
    std::size_t first{0};  ///< The key at or before the time.
    std::size_t next{0};   ///< The key after it; the same key at either end.
    float factor{0.0F};    ///< From 0 at `first` to 1 at `next`.
    float length{0.0F};    ///< Seconds between the two keys.
};

/// @return Where @p time falls among @p times (increasing, not empty), clamped to the first and the last key.
KeySpan spanOf(const std::vector<float>& times, float time) {
    const auto after = std::ranges::upper_bound(times, time);
    if (after == times.begin()) {
        return KeySpan{};
    }
    const auto next = static_cast<std::size_t>(std::distance(times.begin(), after));
    if (next == times.size()) {
        return KeySpan{.first = next - 1, .next = next - 1};
    }
    const float start = times.at(next - 1);
    const float length = times.at(next) - start;
    return KeySpan{
        .first = next - 1, .next = next, .factor = length > 0.0F ? (time - start) / length : 0.0F, .length = length};
}

/// @return glTF's cubic Hermite spline between @p from (value, out-tangent) and @p to (in-tangent, value).
glm::vec4 hermite(const glm::vec4& from, const glm::vec4& outTangent, const glm::vec4& inTangent, const glm::vec4& to,
                  float factor, float length) noexcept {
    const float t2 = factor * factor;
    const float t3 = t2 * factor;
    return (((2.0F * t3) - (3.0F * t2) + 1.0F) * from) + ((t3 - (2.0F * t2) + factor) * length * outTangent) +
           (((-2.0F * t3) + (3.0F * t2)) * to) + ((t3 - t2) * length * inTangent);
}

/// @return The value of @p track at @p time.
glm::vec4 sampleTrack(const model::Track& track, float time) {
    const KeySpan span = spanOf(track.times, time);
    const bool rotation = track.target == model::TrackTarget::kRotation;
    switch (track.interpolation) {
        case model::Interpolation::kStep:
            return track.values.at(span.first);
        case model::Interpolation::kCubicSpline: {
            const glm::vec4& from = track.values.at((span.first * 3) + 1);
            if (span.first == span.next) {
                return from;
            }
            const glm::vec4 value = hermite(from, track.values.at((span.first * 3) + 2), track.values.at(span.next * 3),
                                            track.values.at((span.next * 3) + 1), span.factor, span.length);
            return rotation ? glm::normalize(value) : value;
        }
        case model::Interpolation::kLinear:
            break;
    }
    const glm::vec4& from = track.values.at(span.first);
    const glm::vec4& to = track.values.at(span.next);
    if (span.first == span.next) {
        return from;
    }
    if (rotation) {
        const glm::quat blended = slerpShort(quatOf(from), quatOf(to), span.factor);
        return glm::vec4{blended.x, blended.y, blended.z, blended.w};
    }
    return glm::mix(from, to, span.factor);
}

/// @throws std::invalid_argument If @p left and @p right do not have the same size; @p what says which call.
void requireSameSize(std::size_t left, std::size_t right, const char* what) {
    if (left != right) {
        throw std::invalid_argument{std::string{what} + ": the poses do not have the same number of bones"};
    }
}
}  // namespace

Pose restPoseOf(const model::Skeleton& skeleton) {
    Pose pose;
    pose.reserve(skeleton.bones.size());
    for (const model::Bone& bone : skeleton.bones) {
        pose.push_back(BoneTransform{.translation = bone.translation, .rotation = bone.rotation, .scale = bone.scale});
    }
    return pose;
}

float BoundClip::getDuration() const noexcept { return clip != nullptr ? clip->duration : 0.0F; }

BoundClip bindClip(const model::Clip& clip, const model::Skeleton& source, const model::Skeleton& target) {
    BoundClip bound{.clip = &clip};
    bound.bones.reserve(clip.tracks.size());
    for (const model::Track& track : clip.tracks) {
        if (&source == &target) {
            bound.bones.push_back(track.bone < target.bones.size() ? static_cast<std::int32_t>(track.bone) : -1);
            continue;
        }
        if (track.bone >= source.bones.size()) {
            bound.bones.push_back(-1);
            continue;
        }
        const std::string& name = source.bones.at(track.bone).name;
        const std::optional<std::uint32_t> found = target.find(name);
        bound.bones.push_back(found ? static_cast<std::int32_t>(*found) : -1);
        if (!found && !std::ranges::contains(bound.missing, name)) {
            bound.missing.push_back(name);
        }
    }
    return bound;
}

void sampleClip(const BoundClip& clip, float time, Pose& pose) {
    if (clip.clip == nullptr) {
        return;
    }
    for (std::size_t index = 0; index < clip.clip->tracks.size(); ++index) {
        const std::int32_t bone = clip.bones.at(index);
        const model::Track& track = clip.clip->tracks.at(index);
        if (bone < 0 || static_cast<std::size_t>(bone) >= pose.size() || track.times.empty()) {
            continue;
        }
        const glm::vec4 value = sampleTrack(track, time);
        BoneTransform& transform = pose.at(static_cast<std::size_t>(bone));
        switch (track.target) {
            case model::TrackTarget::kTranslation:
                transform.translation = glm::vec3{value};
                break;
            case model::TrackTarget::kRotation:
                transform.rotation = glm::normalize(quatOf(value));
                break;
            case model::TrackTarget::kScale:
                transform.scale = glm::vec3{value};
                break;
        }
    }
}

void blendPoses(const Pose& from, const Pose& to, float weight, Pose& out) {
    requireSameSize(from.size(), to.size(), "blendPoses");
    out.resize(from.size());
    for (std::size_t bone = 0; bone < from.size(); ++bone) {
        const BoneTransform& a = from.at(bone);
        const BoneTransform& b = to.at(bone);
        out.at(bone) = BoneTransform{.translation = glm::mix(a.translation, b.translation, weight),
                                     .rotation = slerpShort(a.rotation, b.rotation, weight),
                                     .scale = glm::mix(a.scale, b.scale, weight)};
    }
}

void blendPoses(const Pose& from, const Pose& to, std::span<const float> weights, Pose& out) {
    requireSameSize(from.size(), to.size(), "blendPoses");
    requireSameSize(from.size(), weights.size(), "blendPoses");
    out.resize(from.size());
    std::size_t bone = 0;
    for (const float weight : weights) {
        const BoneTransform& a = from.at(bone);
        const BoneTransform& b = to.at(bone);
        out.at(bone++) = BoneTransform{.translation = glm::mix(a.translation, b.translation, weight),
                                       .rotation = slerpShort(a.rotation, b.rotation, weight),
                                       .scale = glm::mix(a.scale, b.scale, weight)};
    }
}

void addPose(Pose& base, const Pose& additive, const Pose& reference, float weight) {
    requireSameSize(base.size(), additive.size(), "addPose");
    requireSameSize(base.size(), reference.size(), "addPose");
    const glm::quat identity{1.0F, 0.0F, 0.0F, 0.0F};
    for (std::size_t bone = 0; bone < base.size(); ++bone) {
        BoneTransform& target = base.at(bone);
        const BoneTransform& moved = additive.at(bone);
        const BoneTransform& rest = reference.at(bone);
        target.translation += (moved.translation - rest.translation) * weight;
        const glm::quat delta = glm::normalize(moved.rotation * glm::inverse(rest.rotation));
        target.rotation = glm::normalize(slerpShort(identity, delta, weight) * target.rotation);
        const glm::vec3 ratio = moved.scale / glm::max(glm::abs(rest.scale), glm::vec3{1e-6F}) * glm::sign(rest.scale);
        target.scale *= glm::mix(glm::vec3{1.0F}, ratio, weight);
    }
}

void toModelSpace(const model::Skeleton& skeleton, const Pose& pose, std::vector<glm::mat4>& model) {
    requireSameSize(skeleton.bones.size(), pose.size(), "toModelSpace");
    model.resize(pose.size());
    for (std::size_t bone = 0; bone < pose.size(); ++bone) {
        const std::int32_t parent = skeleton.bones.at(bone).parent;
        const glm::mat4 local = matrixOf(pose.at(bone));
        model.at(bone) = parent == model::kNoParent ? local : model.at(static_cast<std::size_t>(parent)) * local;
    }
}

void jointMatrices(const model::Skeleton& skeleton, std::span<const glm::mat4> model, std::vector<glm::mat4>& joints) {
    requireSameSize(skeleton.bones.size(), model.size(), "jointMatrices");
    joints.resize(model.size());
    std::size_t bone = 0;
    for (const glm::mat4& matrix : model) {
        joints.at(bone) = matrix * skeleton.bones.at(bone).inverseBind;
        ++bone;
    }
}

glm::mat4 matrixOf(const BoneTransform& transform) noexcept {
    return model::composeTransform(transform.translation, transform.rotation, transform.scale);
}

}  // namespace aylo::plugins::animation
