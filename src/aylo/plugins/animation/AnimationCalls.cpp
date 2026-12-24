/*
** EPITECH PROJECT, 2026
** aylo
** File description:
** AnimationCalls
*/

#include "plugins/animation/AnimationCalls.hpp"

#include <array>
#include <filesystem>
#include <string>
#include <string_view>

#include "aylo/ecs/app/App.hpp"
#include "aylo/ecs/app/PluginRegistry.hpp"
#include "aylo/ecs/query/Query.hpp"
#include "aylo/ecs/system/ResourceParam.hpp"
#include "aylo/model/Clip.hpp"
#include "core/asset/AssetId.hpp"
#include "plugins/animation/AnimGraphAssets.hpp"
#include "plugins/animation/AnimationAssets.hpp"
#include "plugins/animation/Animator.hpp"
#include "plugins/animation/Bone.hpp"

namespace aylo::plugins::animation {
namespace {
AnimationsResult loadAnimations(ecs::ResMut<AnimationAssets> assets, const LoadAnimationsArguments& arguments) {
    return AnimationsResult{.animations = assets->load(std::filesystem::path{arguments.path.view()})};
}

GraphResult loadGraph(ecs::ResMut<AnimGraphAssets> graphs, const LoadGraphArguments& arguments) {
    return GraphResult{.graph = graphs->load(std::filesystem::path{arguments.path.view()})};
}

BoneResult findBone(ecs::Query<const AnimatorPose> poses, ecs::Query<const Bone> bones,
                    const BoneArguments& arguments) {
    const auto pose = poses.get(arguments.entity);
    if (!pose) {
        return {};
    }
    const core::asset::AssetId name = boneId(arguments.name.view());
    const auto& [entity, animatorPose] = *pose;
    for (const ExposedBone& exposed : animatorPose.exposed) {
        if (exposed.name == name && bones.contains(exposed.entity)) {
            return BoneResult{.bone = exposed.entity, .found = true};
        }
    }
    return {};
}

ClipsResult listClips(ecs::ResMut<AnimationAssets> assets, const ClipsArguments& arguments) {
    const AnimationAssets::Entry* entry = assets->read(arguments.animations);
    if (entry == nullptr) {
        return ClipsResult{.error = ecs::String{"no such animations: ask for them with engine.assets.animations"}};
    }
    if (entry->state == AnimationState::kFailed) {
        return ClipsResult{.error = ecs::String{entry->error}};
    }
    ClipsResult result;
    result.names.reserve(entry->animations->clips.size());
    for (const model::Clip& clip : entry->animations->clips) {
        result.names.emplace_back(clip.name);
    }
    return result;
}
}  // namespace

void addAnimationForms(ecs::PluginRegistry& registry) {
    static constexpr auto kForms = std::to_array<char>({
#include "AnimationForms.luau.h"
    });
    // bin2c ends the bytes with a null terminator, which is not part of the source.
    registry.addScriptForms("addAnimationForms", std::string_view{kForms.data(), kForms.size() - 1});
}

void addAnimationCalls(ecs::App& app) {
    app.addCall(std::string{kLoadAnimationsCall}, &loadAnimations);
    app.addCall(std::string{kClipsCall}, &listClips);
    app.addCall(std::string{kLoadGraphCall}, &loadGraph);
    app.addCall(std::string{kBoneCall}, &findBone);
    addAnimationForms(app.getPluginRegistry());
}

}  // namespace aylo::plugins::animation
