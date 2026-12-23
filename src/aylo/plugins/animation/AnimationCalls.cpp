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
#include "aylo/ecs/system/ResourceParam.hpp"
#include "aylo/model/Clip.hpp"
#include "plugins/animation/AnimGraphAssets.hpp"
#include "plugins/animation/AnimationAssets.hpp"

namespace aylo::plugins::animation {
namespace {
AnimationsResult loadAnimations(ecs::ResMut<AnimationAssets> assets, const LoadAnimationsArguments& arguments) {
    return AnimationsResult{.animations = assets->load(std::filesystem::path{arguments.path.view()})};
}

GraphResult loadGraph(ecs::ResMut<AnimGraphAssets> graphs, const LoadGraphArguments& arguments) {
    return GraphResult{.graph = graphs->load(std::filesystem::path{arguments.path.view()})};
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
    addAnimationForms(app.getPluginRegistry());
}

}  // namespace aylo::plugins::animation
