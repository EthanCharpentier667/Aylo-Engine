/*
** EPITECH PROJECT, 2026
** aylo
** File description:
** Animator
*/

#include "plugins/animation/Animator.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <exception>
#include <filesystem>
#include <format>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "aylo/model/Clip.hpp"
#include "aylo/model/Skeleton.hpp"
#include "core/asset/AssetId.hpp"
#include "plugins/animation/AnimGraph.hpp"
#include "plugins/animation/AnimationAssets.hpp"
#include "plugins/animation/Pose.hpp"
#include "plugins/animation/StateMachine.hpp"

namespace aylo::plugins::animation {
namespace {
using core::asset::AssetId;

/// @brief How many clips an animator binds in one frame, at most.
constexpr std::size_t kMostBoundClips = 4;

/// @return The clip @p clip of the file @p file bound to @p pose's skeleton, kept in @p pose; null while the file is
/// not loaded, or if it has no such clip (then a warning, once).
const BoundClip* boundClip(AnimatorPose& pose, AnimationAssets& assets, AssetId file, AssetId clip,
                           AnimateResult& result) {
    if (clip == AssetId{}) {
        return nullptr;
    }
    const auto kept = std::ranges::find_if(pose.clips, [file, clip](const BoundAnimatorClip& bound) {
        return bound.animations == file && bound.clip == clip;
    });
    if (kept != pose.clips.end()) {
        return kept->bound.clip != nullptr ? &kept->bound : nullptr;
    }
    const AnimationAssets::Entry* entry = assets.read(file);
    if (entry == nullptr || entry->state == AnimationState::kQueued) {
        return nullptr;  // asked for later, or read at the next frame: tried again then
    }
    BoundAnimatorClip bound{.animations = file, .clip = clip, .file = entry->animations, .bound = {}};
    const std::string path = entry->path;
    if (entry->state == AnimationState::kFailed) {
        result.warnings.push_back(std::format("An animator plays a clip of '{}', which could not be read", path));
    } else {
        const auto found = std::ranges::find_if(
            entry->animations->clips, [clip](const model::Clip& candidate) { return clipId(candidate.name) == clip; });
        if (found == entry->animations->clips.end()) {
            result.warnings.push_back(std::format("An animator plays a clip '{}' does not have", path));
        } else {
            bound.bound = bindClip(*found, entry->animations->skeleton, pose.skeleton->skeleton);
            if (!bound.bound.missing.empty()) {
                std::string names;
                for (const std::string& name : bound.bound.missing) {
                    names += names.empty() ? name : ", " + name;
                }
                result.warnings.push_back(
                    std::format("The clip '{}' of '{}' moves bones the skeleton lacks: {}", found->name, path, names));
            }
        }
    }
    pose.clips.push_back(std::move(bound));
    const BoundClip& keptBound = pose.clips.back().bound;
    return keptBound.clip != nullptr ? &keptBound : nullptr;
}

/// @return @p time wrapped into [0, @p duration).
float wrapped(float time, float duration) {
    if (duration <= 0.0F) {
        return 0.0F;
    }
    const float wrappedTime = std::fmod(time, duration);
    return wrappedTime < 0.0F ? wrappedTime + duration : wrappedTime;
}

/// @brief Writes into @p out the skeleton at rest, moved by @p clip at @p time (wrapped when @p loop).
void sample(const model::Skeleton& skeleton, const BoundClip* clip, float time, bool loop, Pose& out) {
    out = restPoseOf(skeleton);
    if (clip != nullptr) {
        const float duration = clip->getDuration();
        sampleClip(*clip, loop ? wrapped(time, duration) : std::clamp(time, 0.0F, duration), out);
    }
}

/// @brief Moves the time of @p animator by @p delta, stopping a clip that does not loop at its ends.
/// @return Whether it stopped at an end in this call.
bool advance(Animator& animator, const BoundClip* clip, float delta) {
    if (!animator.playing) {
        return false;
    }
    animator.time += delta * animator.speed;
    if (clip == nullptr) {
        return false;
    }
    const float duration = clip->getDuration();
    if (animator.loop) {
        animator.time = wrapped(animator.time, duration);  // keeps the time small, so precise, however long it plays
        return false;
    }
    if (animator.speed > 0.0F && animator.time >= duration) {
        animator.time = duration;
    } else if (animator.speed < 0.0F && animator.time <= 0.0F) {
        animator.time = 0.0F;
    } else {
        return false;
    }
    animator.playing = false;
    return true;
}

/// @brief Asks @p assets for the file of the clip of @p state, so it is read: a graph names it by path.
void askForFile(AnimationAssets& assets, const GraphState& state, AnimateResult& result) {
    if (state.animationsPath.empty()) {
        return;
    }
    try {
        static_cast<void>(assets.load(state.animationsPath));
    } catch (const std::exception& error) {
        result.warnings.emplace_back(error.what());
    }
}

/// @return The file a clip comes from: @p file, or the skeleton's when it is none.
AssetId fileOf(AssetId file, AssetId skeleton) { return file != AssetId{} ? file : skeleton; }
}  // namespace

AssetId clipId(std::string_view name) { return AssetId::fromPath(std::filesystem::path{name}); }

AnimateResult animate(Animator& animator, AnimatorPose& pose, AnimationAssets& assets, float delta,
                      const AnimGraph* graph) {
    AnimateResult result;
    const AnimationAssets::Entry* skeleton = assets.read(animator.skeleton);
    if (skeleton == nullptr || skeleton->state != AnimationState::kLoaded) {
        return result;
    }
    if (pose.skeleton != skeleton->animations) {
        pose = AnimatorPose{.skeleton = skeleton->animations};
    }
    const model::Skeleton& bones = pose.skeleton->skeleton;
    // At most the clip of the last frame, the new one and the one faded out are bound at once: no reallocation moves
    // the clips the pointers below see.
    pose.clips.reserve(kMostBoundClips);
    const BoundClip* current =
        boundClip(pose, assets, fileOf(animator.animations, animator.skeleton), animator.clip, result);
    if (graph != nullptr && !animator.direct) {
        const std::optional<float> duration = current != nullptr ? std::optional{current->getDuration()} : std::nullopt;
        if (const std::optional<std::size_t> entered = stepGraph(animator, *graph, duration)) {
            askForFile(assets, graph->states.at(*entered), result);
            current = boundClip(pose, assets, fileOf(animator.animations, animator.skeleton), animator.clip, result);
        }
    }
    result.finished = advance(animator, current, delta);
    sample(bones, current, animator.time, animator.loop, pose.local);

    if (animator.fadeDuration > 0.0F) {
        const BoundClip* from =
            boundClip(pose, assets, fileOf(animator.fromAnimations, animator.skeleton), animator.fromClip, result);
        animator.fade += delta;
        animator.fromTime += animator.playing ? delta * animator.speed : 0.0F;
        if (animator.fade >= animator.fadeDuration) {
            animator.fade = 0.0F;
            animator.fadeDuration = 0.0F;
            animator.fromClip = AssetId{};
            animator.fromAnimations = AssetId{};
            animator.fromTime = 0.0F;
        } else {
            sample(bones, from, animator.fromTime, animator.loop, pose.from);
            blendPoses(pose.from, pose.local, animator.fade / animator.fadeDuration, pose.local);
        }
    }
    // Only the current clip and the one faded out stay bound: a game that plays many clips does not keep them all.
    std::erase_if(pose.clips, [&animator](const BoundAnimatorClip& bound) {
        const bool current =
            bound.animations == fileOf(animator.animations, animator.skeleton) && bound.clip == animator.clip;
        const bool from = animator.fadeDuration > 0.0F &&
                          bound.animations == fileOf(animator.fromAnimations, animator.skeleton) &&
                          bound.clip == animator.fromClip;
        return !current && !from;
    });
    toModelSpace(bones, pose.local, pose.model);
    jointMatrices(bones, pose.model, pose.joints);
    return result;
}

}  // namespace aylo::plugins::animation
