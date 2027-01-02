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
#include <cstdint>
#include <exception>
#include <filesystem>
#include <format>
#include <glm/ext/matrix_float4x4.hpp>
#include <glm/ext/quaternion_common.hpp>
#include <glm/ext/quaternion_float.hpp>
#include <glm/ext/quaternion_geometric.hpp>
#include <glm/ext/quaternion_trigonometric.hpp>
#include <glm/ext/scalar_constants.hpp>
#include <glm/ext/vector_float3.hpp>
#include <glm/matrix.hpp>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "aylo/model/Clip.hpp"
#include "aylo/model/Skeleton.hpp"
#include "core/asset/AssetId.hpp"
#include "plugins/animation/AnimGraph.hpp"
#include "plugins/animation/AnimationAssets.hpp"
#include "plugins/animation/Bone.hpp"
#include "plugins/animation/Markers.hpp"
#include "plugins/animation/Pose.hpp"
#include "plugins/animation/StateMachine.hpp"
#include "plugins/transform/Transform.hpp"

namespace aylo::plugins::animation {
namespace {
using core::asset::AssetId;

/// @return The clip @p clip of the file @p file bound to @p pose's skeleton, kept in @p pose; null while the file is
/// not loaded, or if it has no such clip (then a warning, once).
const BoundClip* boundClip(AnimatorPose& pose, AnimationAssets& assets, AssetId file, AssetId clip,
                           AnimateResult& result) {
    if (clip == AssetId{}) {
        return nullptr;
    }
    const auto kept =
        std::ranges::find_if(pose.clips, [file, clip](const std::shared_ptr<const BoundAnimatorClip>& bound) {
            return bound->animations == file && bound->clip == clip;
        });
    if (kept != pose.clips.end()) {
        return (*kept)->bound.clip != nullptr ? &(*kept)->bound : nullptr;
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
    pose.clips.push_back(std::make_shared<const BoundAnimatorClip>(std::move(bound)));
    const BoundClip& keptBound = pose.clips.back()->bound;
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

/// @brief One clip of what an animator plays, and its share of the pose.
struct Motion {
    const BoundClip* clip{nullptr};  ///< Bound; never null.
    float weight = 1.0F;             ///< Its share; the motions' sum to 1.
    AssetId file;                    ///< The clip's file.
    AssetId named;                   ///< The file the graph names for it, which `file` may replace.
    AssetId name;                    ///< clipId() of the clip.
};

/// @brief What an animator plays: one clip, the clips of a blend state, or nothing (the rest pose).
struct Playing {
    std::vector<Motion> motions;  ///< Those bound; empty: the rest pose.
    bool blend = false;           ///< Whether the time is the part of a cycle (0 to 1) rather than seconds.

    /// @return How long the time runs: the clip's duration, or 1 for a blend's cycle; 0 with nothing to play.
    [[nodiscard]] float length() const {
        if (motions.empty()) {
            return 0.0F;
        }
        return blend ? 1.0F : motions.front().clip->getDuration();
    }

    /// @return How fast the time runs for a second: 1 for a clip; for a blend, one cycle over the weighted durations
    /// of its clips, so each clip plays at its own pace and their cycles stay in step.
    [[nodiscard]] float rate() const {
        if (!blend) {
            return 1.0F;
        }
        float cycle = 0.0F;
        for (const Motion& motion : motions) {
            cycle += motion.weight * motion.clip->getDuration();
        }
        return cycle > 0.0F ? 1.0F / cycle : 0.0F;
    }
};

/// @return The blend state of @p graph @p animator plays as a blend: its state @p state when it plays no clip of its
/// own (@p clip none); null otherwise.
const GraphState* blendOf(const AnimGraph* graph, AssetId state, AssetId clip) {
    if (graph == nullptr || clip != AssetId{}) {
        return nullptr;
    }
    const std::optional<std::size_t> found = graph->findState(state);
    return found && graph->states.at(*found).isBlend() ? &graph->states.at(*found) : nullptr;
}

/// @return How fast the base layer of @p animator plays a clip of speed @p speed: times what a script set for that
/// layer.
float baseSpeed(const Animator& animator, const AnimGraph* graph, float speed) {
    return graph != nullptr ? speed * layerSpeed(animator, *graph, 0) : speed;
}

/// @brief Moves the time of @p animator by @p delta at @p speed, stopping what does not loop at its ends.
/// @return Whether it stopped at an end in this call.
bool advance(Animator& animator, const Playing& playing, float speed, float delta) {
    if (!animator.playing) {
        return false;
    }
    animator.time += delta * speed * playing.rate();
    if (playing.motions.empty()) {
        return false;
    }
    const float length = playing.length();
    if (animator.loop) {
        animator.time = wrapped(animator.time, length);  // keeps the time small, so precise, however long it plays
        return false;
    }
    if (speed > 0.0F && animator.time >= length) {
        animator.time = length;
    } else if (speed < 0.0F && animator.time <= 0.0F) {
        animator.time = 0.0F;
    } else {
        return false;
    }
    animator.playing = false;
    return true;
}

/// @brief Writes into @p out the skeleton at rest, moved by @p playing at @p time (wrapped when @p loop); @p scratch
/// holds each clip of a blend.
void sample(const model::Skeleton& skeleton, const Playing& playing, float time, bool loop, Pose& out, Pose& scratch) {
    out = restPoseOf(skeleton);
    const float length = playing.length();
    const float at = loop ? wrapped(time, length) : std::clamp(time, 0.0F, length);
    float total = 0.0F;
    for (const Motion& motion : playing.motions) {
        const float clipTime = playing.blend ? at * motion.clip->getDuration() : at;
        if (total == 0.0F) {
            sampleClip(*motion.clip, clipTime, out);
            total = motion.weight;
            continue;
        }
        scratch = restPoseOf(skeleton);
        sampleClip(*motion.clip, clipTime, scratch);
        total += motion.weight;
        blendPoses(out, scratch, motion.weight / total, out);  // a running weighted mean
    }
}

/// @brief Asks @p assets for the file at @p path, so it is read: a graph names its clips' files by path.
void askForPath(AnimationAssets& assets, const std::string& path, AnimateResult& result) {
    if (path.empty()) {
        return;
    }
    try {
        static_cast<void>(assets.load(path));
    } catch (const std::exception& error) {
        result.warnings.emplace_back(error.what());
    }
}

/// @brief Gives the motions of @p playing their share of a whole: a clip not loaded yet gives its share to the others.
void normalize(Playing& playing) {
    float sum = 0.0F;
    for (const Motion& motion : playing.motions) {
        sum += motion.weight;
    }
    for (Motion& motion : playing.motions) {
        motion.weight /= sum;
    }
}

/// @brief Adds to @p used the clips of @p pose that @p playing plays.
void markUsed(const AnimatorPose& pose, const Playing& playing, std::vector<const BoundAnimatorClip*>& used) {
    for (const std::shared_ptr<const BoundAnimatorClip>& owned : pose.clips) {
        const BoundAnimatorClip& kept = *owned;
        if (std::ranges::any_of(playing.motions,
                                [&kept](const Motion& motion) { return &kept.bound == motion.clip; })) {
            used.push_back(&kept);
        }
    }
}

/// @return The file a clip comes from: @p file, or the skeleton's when it is none.
AssetId fileOf(AssetId file, AssetId skeleton) { return file != AssetId{} ? file : skeleton; }

/// @return Whether the clip @p clip of the file @p file is the one of the state @p state of @p graph, rather than one a
/// script plays.
bool isOfState(const AnimGraph* graph, AssetId state, AssetId file, AssetId clip) {
    const std::optional<std::size_t> found = graph != nullptr ? graph->findState(state) : std::nullopt;
    return found && graph->states.at(*found).clipId == clip && graph->states.at(*found).animations == file;
}

/// @brief What an animator plays by itself, or fades out.
struct Played {
    AssetId file;             ///< The file of its clip; none: the skeleton's.
    AssetId clip;             ///< The clip; none: a blend, or the rest pose.
    bool replaceable{false};  ///< Whether the graph names it, so another file may take the place of its own.
};

/// @brief Binds what an animator plays: the clip of @p played, or the motions of @p blend weighted at @p animator's
/// parameters. A clip of the graph is the one of that name in the file that replaces its own, if it has one. Each clip
/// it uses goes into @p used.
Playing bindPlaying(AnimatorPose& pose, AnimationAssets& assets, const Animator& animator, const Played& played,
                    const AnimGraph* graph, const GraphState* blend, std::vector<const BoundAnimatorClip*>& used,
                    AnimateResult& result) {
    Playing playing{.motions = {}, .blend = blend != nullptr};
    const auto bind = [&](const Played& motion, float weight) {
        const AssetId named = fileOf(motion.file, animator.skeleton);
        AssetId file = motion.replaceable ? playedFile(animator, motion.file) : named;
        const BoundClip* bound = boundClip(pose, assets, file, motion.clip, result);
        if (bound == nullptr && file != named) {  // not read yet, or it has no such clip: the graph's own goes on
            file = named;
            bound = boundClip(pose, assets, file, motion.clip, result);
        }
        if (bound != nullptr) {
            playing.motions.push_back(
                Motion{.clip = bound, .weight = weight, .file = file, .named = named, .name = motion.clip});
        }
    };
    if (blend == nullptr) {
        bind(played, 1.0F);
    } else {
        const std::vector<float> weights = motionWeights(animator, *graph, *blend);
        for (std::size_t index = 0; index < blend->motions.size(); ++index) {
            const GraphMotion& motion = blend->motions.at(index);
            if (weights.at(index) > 0.0F) {
                askForPath(assets, motion.animationsPath, result);
                bind(Played{.file = motion.animations, .clip = motion.clipId, .replaceable = true}, weights.at(index));
            }
        }
        normalize(playing);
    }
    markUsed(pose, playing, used);
    return playing;
}

/// @brief Adds to @p result the markers of @p graph that @p playing passes, from @p before by @p moved (both in its
/// time's units), @p loop or not: those of its clip, or of a blend's heaviest clip, so a walk and a run blended do
/// not both step.
void passMarkers(const AnimGraph* graph, const Playing& playing, float before, float moved, bool loop,
                 AnimateResult& result) {
    const float length = playing.length();
    if (graph == nullptr || graph->clips.empty() || length <= 0.0F) {
        return;
    }
    const Motion& heaviest = *std::ranges::max_element(playing.motions, {}, &Motion::weight);
    const GraphClip* clip = graph->findClip(heaviest.file, heaviest.name);
    if (heaviest.file != heaviest.named && (clip == nullptr || clip->animations == AssetId{})) {
        // None of its own: the markers of the clip it replaces.
        clip = graph->findClip(heaviest.named, heaviest.name);
    }
    if (clip == nullptr) {
        return;
    }
    std::vector<MarkerCrossing> crossings;
    crossMarkers(*clip, before / length, moved / length, loop, before == 0.0F, crossings);
    for (const MarkerCrossing& crossing : crossings) {
        result.markers.push_back(MarkerHit{.clip = heaviest.name,
                                           .name = crossing.marker->name,
                                           .phase = crossing.phase,
                                           .side = crossing.marker->side});
    }
}

/// @brief Moves @p time, a layer's, by @p delta in the state @p state playing @p playing, its speed multiplied by
/// @p speed; what does not loop stops at its ends.
void advanceLayer(float& time, const Playing& playing, const GraphState& state, float speed, float delta) {
    time += delta * speed * state.speed * playing.rate();
    if (playing.motions.empty()) {
        return;
    }
    const float length = playing.length();
    time = state.loop ? wrapped(time, length) : std::clamp(time, 0.0F, length);
}

/// @return The state of @p graph named by @p id in the layer @p layer, or null.
const GraphState* layerState(const AnimGraph& graph, std::size_t layer, AssetId id) {
    const std::optional<std::size_t> found = graph.findState(id);
    return found && graph.states.at(*found).layer == layer ? &graph.states.at(*found) : nullptr;
}

/// @brief Binds what the state @p state of a layer plays (nothing for null).
Playing bindState(AnimatorPose& pose, AnimationAssets& assets, const Animator& animator, const AnimGraph& graph,
                  const GraphState* state, std::vector<const BoundAnimatorClip*>& used, AnimateResult& result) {
    if (state == nullptr) {
        return {};
    }
    return bindPlaying(pose, assets, animator,
                       Played{.file = state->animations, .clip = state->clipId, .replaceable = true}, &graph,
                       state->isBlend() ? state : nullptr, used, result);
}

/// @brief Writes into @p out the pose of a layer of mode @p mode over the pose @p below, playing @p playing of
/// @p state at @p time: below itself when it plays nothing; with @p scratch and @p reference for what it samples.
void layerPose(const model::Skeleton& bones, LayerMode mode, const GraphState& state, const Playing& playing,
               float time, const Pose& below, Pose& out, Pose& scratch, Pose& reference) {
    if (playing.motions.empty()) {
        out = below;
        return;
    }
    sample(bones, playing, time, state.loop, out, scratch);
    if (mode == LayerMode::kAdditive) {
        // What the clips do on top of their first key.
        sample(bones, playing, 0.0F, state.loop, reference, scratch);
        Pose added = below;
        addPose(added, out, reference, 1.0F);
        out = std::move(added);
    }
}

/// @brief Writes into @p mask the weight @p weight on each bone of @p bones that @p layer's mask holds, 0 elsewhere.
void maskOf(const GraphLayer& layer, const model::Skeleton& bones, float weight, std::vector<float>& mask) {
    mask.assign(bones.bones.size(), weight);
    if (layer.subtrees.empty() && layer.bones.empty()) {
        return;
    }
    mask.assign(bones.bones.size(), 0.0F);
    // Parents come first in a skeleton: a bone is in a subtree when it heads one or its parent is in one.
    for (std::size_t bone = 0; bone < bones.bones.size(); ++bone) {
        const model::Bone& read = bones.bones.at(bone);
        const bool heads = std::ranges::find(layer.subtrees, read.name) != layer.subtrees.end();
        const bool under = read.parent >= 0 && mask.at(static_cast<std::size_t>(read.parent)) > 0.0F;
        mask.at(bone) = heads || under ? weight : 0.0F;
    }
    for (std::size_t bone = 0; bone < bones.bones.size(); ++bone) {
        if (std::ranges::find(layer.bones, bones.bones.at(bone).name) != layer.bones.end()) {
            mask.at(bone) = weight;
        }
    }
}

/// @brief Steps the layer @p layer of @p graph and puts its pose over @p pose's local pose.
void applyLayer(Animator& animator, AnimatorPose& pose, AnimationAssets& assets, float delta, const AnimGraph& graph,
                std::size_t layer, std::vector<const BoundAnimatorClip*>& used, AnimateResult& result) {
    const model::Skeleton& bones = pose.skeleton->skeleton;
    const GraphLayer& read = graph.layers.at(layer);
    LayerCursor cursor = layerCursor(animator, layer);
    std::vector<const BoundAnimatorClip*> unused;
    const Playing before =
        bindState(pose, assets, animator, graph, layerState(graph, layer, cursor.state), unused, result);
    const std::optional<float> length = before.motions.empty() ? std::nullopt : std::optional{before.length()};
    if (const std::optional<std::size_t> entered = stepLayer(animator, graph, layer, cursor, length)) {
        askForPath(assets, graph.states.at(*entered).animationsPath, result);
    }
    const GraphState& state = *layerState(graph, layer, cursor.state);
    const Playing current = bindState(pose, assets, animator, graph, &state, used, result);
    const float speed = layerSpeed(animator, graph, layer);
    passMarkers(&graph, current, cursor.time, delta * speed * state.speed * current.rate(), state.loop, result);
    advanceLayer(cursor.time, current, state, speed, delta);
    pose.lengths.at(layer) = current.length();
    layerPose(bones, read.mode, state, current, cursor.time, pose.local, pose.layer, pose.motion, pose.reference);
    if (cursor.fadeDuration > 0.0F) {
        cursor.fade += delta;
        const GraphState* from = layerState(graph, layer, cursor.fromState);
        if (cursor.fade >= cursor.fadeDuration || from == nullptr) {
            cursor.fade = 0.0F;
            cursor.fadeDuration = 0.0F;
            cursor.fromState = AssetId{};
            cursor.fromTime = 0.0F;
        } else {
            const Playing fromPlaying = bindState(pose, assets, animator, graph, from, used, result);
            advanceLayer(cursor.fromTime, fromPlaying, *from, speed, delta);
            layerPose(bones, read.mode, *from, fromPlaying, cursor.fromTime, pose.local, pose.layerFrom, pose.motion,
                      pose.reference);
            blendPoses(pose.layerFrom, pose.layer, cursor.fade / cursor.fadeDuration, pose.layer);
        }
    }
    storeLayerCursor(animator, layer, graph.layers.size(), cursor);
    const float weight = layerWeight(animator, graph, layer);
    if (weight > 0.0F) {
        maskOf(read, bones, weight, pose.mask);
        blendPoses(pose.local, pose.layer, pose.mask, pose.local);
    }
}

/// @return The rotation of the model-space matrix @p model, its scale taken out.
glm::quat rotationOf(const glm::mat4& model) {
    const transform::Transform3D parts = transformOf(model);
    return glm::quat{parts.rotation.w, parts.rotation.x, parts.rotation.y, parts.rotation.z};
}

/// @return @p angle brought into [-pi, pi].
float wrappedAngle(float angle) { return std::remainder(angle, 2.0F * glm::pi<float>()); }

/// @return How far around y @p rotation is turned from @p reference, in [-pi, pi]: the twist about y of the rotation
/// between the two, so a bone's own axes do not matter (a root lying along the ground has its z pointing up).
float headingFrom(const glm::quat& reference, const glm::quat& rotation) {
    const glm::quat between = rotation * glm::inverse(reference);
    return wrappedAngle(2.0F * std::atan2(between.y, between.w));
}

/// @return The index of the root bone of @p graph in @p bones: its `root`, or the first bone the clip of @p playing
/// moves (parents come first: the highest one); none if it names a bone the skeleton lacks (then a warning, once).
std::optional<std::size_t> rootOf(const AnimGraph& graph, const model::Skeleton& bones, const Playing& playing,
                                  AnimatorPose& pose, AnimateResult& result) {
    if (graph.root.empty()) {
        const BoundClip& clip = *std::ranges::max_element(playing.motions, {}, &Motion::weight)->clip;
        const auto moved = std::ranges::min_element(clip.bones, [](std::int32_t left, std::int32_t right) {
            return static_cast<std::uint32_t>(left) < static_cast<std::uint32_t>(right);  // -1, no bone, last
        });
        if (moved == clip.bones.end() || *moved < 0) {
            return std::nullopt;
        }
        return static_cast<std::size_t>(*moved);
    }
    const auto found = std::ranges::find(bones.bones, graph.root, &model::Bone::name);
    if (found != bones.bones.end()) {
        return static_cast<std::size_t>(found - bones.bones.begin());
    }
    if (!std::ranges::contains(pose.rootWarned, graph.root)) {
        pose.rootWarned.push_back(graph.root);
        result.warnings.push_back(
            std::format("The root '{}' of '{}' is not a bone of the skeleton: no root motion", graph.root, graph.path));
    }
    return std::nullopt;
}

/// @return The model-space matrix of the parent of @p bone in @p local; the identity for a bone with none.
glm::mat4 parentMatrix(const model::Skeleton& bones, const Pose& local, std::size_t bone) {
    glm::mat4 matrix{1.0F};
    for (std::int32_t parent = bones.bones.at(bone).parent; parent != model::kNoParent;
         parent = bones.bones.at(static_cast<std::size_t>(parent)).parent) {
        matrix = matrixOf(local.at(static_cast<std::size_t>(parent))) * matrix;
    }
    return matrix;
}

/// @brief A bone's place in the model's space: where it is, and its rotation.
struct Placed {
    glm::vec3 position{0.0F};
    glm::quat rotation{1.0F, 0.0F, 0.0F, 0.0F};
};

/// @return Where @p local, a bone under @p parent (its model-space matrix), is in the model's space.
Placed placed(const glm::mat4& parent, const BoneTransform& local) {
    return Placed{.position = glm::vec3{parent * glm::vec4{local.translation, 1.0F}},
                  .rotation = glm::normalize(rotationOf(parent) * local.rotation)};
}

/// @brief Pins the root bone @p root of @p local, at @p now in the model's space under @p parent: where its clip starts
/// (@p start) along the ground, its heading taken out. Its height stays.
void pinRoot(Pose& local, std::size_t root, const glm::mat4& parent, const Placed& start, const Placed& now) {
    const glm::vec3 position{start.position.x, now.position.y, start.position.z};
    const glm::quat rotation =
        glm::angleAxis(-headingFrom(start.rotation, now.rotation), glm::vec3{0.0F, 1.0F, 0.0F}) * now.rotation;
    BoneTransform& bone = local.at(root);
    bone.translation = glm::vec3{glm::inverse(parent) * glm::vec4{position, 1.0F}};
    bone.rotation = glm::normalize(glm::inverse(rotationOf(parent)) * glm::normalize(rotation));
}

/// @brief Takes the motion of the root bone out of @p pose's local pose, into @p result: the move along the ground
/// and the turn of this frame, in the model's space, while @p animator is in a state of @p graph with root motion.
/// @details The local pose is the one of @p current alone, no crossfade blended in: the motion is the one of the state
/// entered. It is measured on the clip, from @p before, the time before this frame's advance, so neither a state
/// entered nor a time set from outside moves the entity. A loop that wrapped adds the move to the clip's end and from
/// its start.
void extractRootMotion(const Animator& animator, AnimatorPose& pose, const AnimGraph* graph, const Playing& current,
                       float before, AnimateResult& result) {
    const std::optional<std::size_t> state = graph != nullptr ? graph->findState(animator.state) : std::nullopt;
    if (!state || animator.direct || !graph->states.at(*state).rootMotion || current.motions.empty()) {
        return;
    }
    const model::Skeleton& bones = pose.skeleton->skeleton;
    const std::optional<std::size_t> root = rootOf(*graph, bones, current, pose, result);
    if (!root) {
        return;
    }
    result.movesRoot = true;
    const glm::mat4 parent = parentMatrix(bones, pose.local, *root);
    const auto rootAt = [&](float time) {
        sample(bones, current, time, false, pose.reference, pose.motion);
        return placed(parent, pose.reference.at(*root));
    };
    const auto timeOf = [&](float time) { return animator.loop ? wrapped(time, current.length()) : time; };
    const float from = timeOf(before);
    const float to = timeOf(animator.time);
    const Placed start = rootAt(0.0F);
    const Placed last = rootAt(from);
    const Placed now = placed(parent, pose.local.at(*root));
    const bool forward = baseSpeed(animator, graph, animator.speed) >= 0.0F;
    glm::vec3 moved = now.position - last.position;
    // Headings are from where the clip starts, whichever way the bone's axes point there.
    const float heading = headingFrom(start.rotation, last.rotation);
    const float away = headingFrom(start.rotation, now.rotation);
    float turned = away - heading;
    if (animator.loop && (forward ? to < from : to > from)) {
        const Placed end = rootAt(current.length());
        const Placed& entry = forward ? start : end;
        const Placed& exit = forward ? end : start;
        moved = (exit.position - last.position) + (now.position - entry.position);
        turned = (headingFrom(start.rotation, exit.rotation) - heading) +
                 (away - headingFrom(start.rotation, entry.rotation));
    }
    moved.y = 0.0F;
    // The clip's axes, turned by the heading taken out of the pose so far, are the entity's.
    result.rootMotion.translation = glm::angleAxis(-heading, glm::vec3{0.0F, 1.0F, 0.0F}) * moved;
    result.rootMotion.yaw = wrappedAngle(turned);
    pinRoot(pose.local, *root, parent, start, now);
}

/// @brief Pins the root bone of the pose faded out, @p pose's `from`, playing @p from, when @p animator left a state
/// of @p graph with root motion: the entity already made that move, so the pose blended must not make it again.
void pinFadedRoot(const Animator& animator, AnimatorPose& pose, const AnimGraph* graph, const Playing& from,
                  AnimateResult& result) {
    const std::optional<std::size_t> left = graph != nullptr ? graph->findState(animator.fromState) : std::nullopt;
    if (!left || from.motions.empty()) {
        return;
    }
    // A clip a script played has the state too, but it moved the model, not the entity.
    const GraphState& state = graph->states.at(*left);
    if (!state.rootMotion || animator.fromClip != state.clipId || animator.fromAnimations != state.animations) {
        return;
    }
    const model::Skeleton& bones = pose.skeleton->skeleton;
    const std::optional<std::size_t> root = rootOf(*graph, bones, from, pose, result);
    if (!root) {
        return;
    }
    const glm::mat4 parent = parentMatrix(bones, pose.from, *root);
    sample(bones, from, 0.0F, false, pose.reference, pose.motion);
    pinRoot(pose.from, *root, parent, placed(parent, pose.reference.at(*root)), placed(parent, pose.from.at(*root)));
}

/// @brief Turns the bones of @p overrides in @p pose's local pose so that, in the model's space, they point the way
/// each override says, blended by its weight. Parents come first in a skeleton, so a bone's parent is already turned
/// when the bone is: each override is set against the model-space pose recomputed after the ones before.
/// @return Whether a bone turned.
bool applyOverrides(const model::Skeleton& bones, AnimatorPose& pose, std::span<const BoneOverride> overrides) {
    std::vector<std::pair<std::size_t, const BoneOverride*>> found;
    for (const BoneOverride& wanted : overrides) {
        const auto index = std::ranges::find(pose.boneIds, wanted.name);
        if (index != pose.boneIds.end() && wanted.weight > 0.0F) {
            found.emplace_back(static_cast<std::size_t>(index - pose.boneIds.begin()), &wanted);
        }
    }
    std::ranges::sort(found, {}, &std::pair<std::size_t, const BoneOverride*>::first);
    for (const auto& [bone, wanted] : found) {
        const std::int32_t parent = bones.bones.at(bone).parent;
        const glm::quat parentRotation = parent == model::kNoParent
                                             ? glm::quat{1.0F, 0.0F, 0.0F, 0.0F}
                                             : rotationOf(pose.model.at(static_cast<std::size_t>(parent)));
        const glm::quat target = glm::normalize(glm::inverse(parentRotation) * wanted->rotation);
        BoneTransform& local = pose.local.at(bone);
        local.rotation = glm::slerp(local.rotation, target, std::clamp(wanted->weight, 0.0F, 1.0F));
        toModelSpace(bones, pose.local, pose.model);
    }
    return !found.empty();
}

/// @brief Gives @p pose the skeleton of @p animator, once its file is loaded; its bones' entities stay, found again by
/// name.
/// @return Whether it has one.
bool adoptSkeleton(const Animator& animator, AnimatorPose& pose, AnimationAssets& assets) {
    const AnimationAssets::Entry* skeleton = assets.read(animator.skeleton);
    if (skeleton == nullptr || skeleton->state != AnimationState::kLoaded) {
        return false;
    }
    if (pose.skeleton != skeleton->animations) {
        std::vector<ExposedBone> exposed = std::move(pose.exposed);
        pose = AnimatorPose{.skeleton = skeleton->animations};
        pose.exposed = std::move(exposed);
        for (const model::Bone& bone : pose.skeleton->skeleton.bones) {
            pose.boneIds.push_back(boneId(bone.name));
        }
    }
    return true;
}

/// @brief Computes the model space and the joints of @p pose from its local pose, turned by @p overrides.
void finishPose(AnimatorPose& pose, std::span<const BoneOverride> overrides) {
    const model::Skeleton& bones = pose.skeleton->skeleton;
    toModelSpace(bones, pose.local, pose.model);
    if (applyOverrides(bones, pose, overrides)) {
        toModelSpace(bones, pose.local, pose.model);
    }
    jointMatrices(bones, pose.model, pose.joints);
}
}  // namespace

AssetId clipId(std::string_view name) { return AssetId::fromPath(std::filesystem::path{name}); }

AssetId playedFile(const Animator& animator, AssetId file) {
    const AssetId named = fileOf(file, animator.skeleton);
    const auto slot = static_cast<std::size_t>(std::ranges::find(animator.replacedAnimations, named) -
                                               animator.replacedAnimations.begin());
    if (slot >= animator.replacedAnimations.size() || slot >= animator.replacementAnimations.size()) {
        return named;
    }
    return fileOf(animator.replacementAnimations.at(slot), named);
}

AnimateResult animate(Animator& animator, AnimatorPose& pose, AnimationAssets& assets, float delta,
                      const AnimGraph* graph, std::span<const BoneOverride> overrides) {
    AnimateResult result;
    if (!adoptSkeleton(animator, pose, assets)) {
        return result;
    }
    delta *= std::max(0.0F, animator.timeScale);
    const model::Skeleton& bones = pose.skeleton->skeleton;
    std::vector<const BoundAnimatorClip*> used;
    std::vector<const BoundAnimatorClip*> unused;
    const auto playingNow = [&](std::vector<const BoundAnimatorClip*>& into) {
        return bindPlaying(pose, assets, animator,
                           Played{.file = animator.animations,
                                  .clip = animator.clip,
                                  .replaceable = isOfState(graph, animator.state, animator.animations, animator.clip)},
                           graph, blendOf(graph, animator.state, animator.clip), into, result);
    };
    Playing current = playingNow(unused);
    if (graph != nullptr && !animator.direct) {
        const std::optional<float> length = current.motions.empty() ? std::nullopt : std::optional{current.length()};
        if (const std::optional<std::size_t> entered = stepGraph(animator, *graph, length)) {
            askForPath(assets, graph->states.at(*entered).animationsPath, result);
        }
    }
    current = playingNow(used);
    const float speed = baseSpeed(animator, graph, animator.speed);  // after the step: a state entered writes its own
    if (animator.playing) {
        passMarkers(graph, current, animator.time, delta * speed * current.rate(), animator.loop, result);
    }
    const float before = animator.time;
    result.finished = advance(animator, current, speed, delta);
    pose.lengths.assign(graph != nullptr ? graph->layers.size() : 1, 0.0F);
    pose.lengths.front() = current.length();
    sample(bones, current, animator.time, animator.loop, pose.local, pose.motion);
    extractRootMotion(animator, pose, graph, current, before, result);

    if (animator.fadeDuration > 0.0F) {
        const Playing from = bindPlaying(
            pose, assets, animator,
            Played{.file = animator.fromAnimations,
                   .clip = animator.fromClip,
                   .replaceable = isOfState(graph, animator.fromState, animator.fromAnimations, animator.fromClip)},
            graph, blendOf(graph, animator.fromState, animator.fromClip), used, result);
        animator.fade += delta;
        // At its own speed, and held at its end when it does not loop: `speed` and `loop` are the entered clip's.
        const float fromSpeed = baseSpeed(animator, graph, animator.fromSpeed);
        animator.fromTime += animator.playing ? delta * fromSpeed * from.rate() : 0.0F;
        if (animator.fade >= animator.fadeDuration) {
            animator.fade = 0.0F;
            animator.fadeDuration = 0.0F;
            animator.fromClip = AssetId{};
            animator.fromAnimations = AssetId{};
            animator.fromState = AssetId{};
            animator.fromTime = 0.0F;
            animator.fromSpeed = 1.0F;
            animator.fromLoop = true;
        } else {
            sample(bones, from, animator.fromTime, animator.fromLoop, pose.from, pose.motion);
            pinFadedRoot(animator, pose, graph, from, result);
            blendPoses(pose.from, pose.local, animator.fade / animator.fadeDuration, pose.local);
        }
    }
    if (graph != nullptr) {
        for (std::size_t layer = 1; layer < graph->layers.size(); ++layer) {
            applyLayer(animator, pose, assets, delta, *graph, layer, used, result);
        }
    }
    // Only the clips playing and faded out stay bound: a game that plays many clips does not keep them all.
    std::erase_if(pose.clips, [&used](const std::shared_ptr<const BoundAnimatorClip>& owned) {
        const BoundAnimatorClip& bound = *owned;
        return std::ranges::find(used, &bound) == used.end() && bound.bound.clip != nullptr;
    });
    finishPose(pose, overrides);
    return result;
}

void poseAtRest(const Animator& animator, AnimatorPose& pose, AnimationAssets& assets,
                std::span<const BoneOverride> overrides) {
    if (adoptSkeleton(animator, pose, assets)) {
        pose.local = restPoseOf(pose.skeleton->skeleton);
        finishPose(pose, overrides);
    }
}

}  // namespace aylo::plugins::animation
