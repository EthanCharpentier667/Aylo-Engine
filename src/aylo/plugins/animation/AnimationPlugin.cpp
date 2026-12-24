/*
** EPITECH PROJECT, 2026
** aylo
** File description:
** AnimationPlugin
*/

#include "plugins/animation/AnimationPlugin.hpp"

#include <format>
#include <iostream>
#include <span>
#include <string>
#include <string_view>

#include "aylo/ecs/app/App.hpp"
#include "aylo/ecs/resource/Resources.hpp"
#include "aylo/ecs/schedule/Phase.hpp"
#include "aylo/ecs/system/ResourceParam.hpp"
#include "plugins/AssetDirectory.hpp"
#include "plugins/animation/AnimationAssets.hpp"
#include "plugins/animation/AnimationCalls.hpp"

namespace aylo::plugins::animation {
namespace {
void readAnimations(ecs::ResMut<AnimationAssets> assets) {
    for (const AnimationAssets::Entry* failed : assets->readQueued()) {
        std::cerr << std::format("[Animation] {}\n", failed->error);
    }
}
}  // namespace

std::string_view AnimationPlugin::getName() const noexcept { return kName; }

std::span<const std::string_view> AnimationPlugin::getDependencies() const noexcept { return {}; }

void AnimationPlugin::build(ecs::App& app) {
    ecs::Resources& resources = app.getWorld().getResources();
    resources.insertIfAbsent<AnimationAssets>();
    resources.getMut<AnimationAssets>()->setSource(assetSourceOf(resources));
    addAnimationCalls(app);
    app.addSystem(ecs::Phase::kPreUpdate, std::string{kReadSystem}, &readAnimations);
}

}  // namespace aylo::plugins::animation
