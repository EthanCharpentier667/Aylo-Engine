/*
** EPITECH PROJECT, 2026
** aylo
** File description:
** AnimationPlugin
*/

#include "plugins/animation/AnimationPlugin.hpp"

#include <filesystem>
#include <format>
#include <iostream>
#include <span>
#include <string>
#include <string_view>
#include <utility>

#include "aylo/ecs/app/App.hpp"
#include "aylo/ecs/command/Commands.hpp"
#include "aylo/ecs/query/Query.hpp"
#include "aylo/ecs/query/QueryTerms.hpp"
#include "aylo/ecs/resource/Resources.hpp"
#include "aylo/ecs/schedule/Phase.hpp"
#include "aylo/ecs/system/EventWriter.hpp"
#include "aylo/ecs/system/ResourceParam.hpp"
#include "aylo/ecs/system/Side.hpp"
#include "aylo/ecs/time/Time.hpp"
#include "plugins/AssetDirectory.hpp"
#include "plugins/AssetLoaders.hpp"
#include "plugins/animation/AnimationAssets.hpp"
#include "plugins/animation/AnimationCalls.hpp"
#include "plugins/animation/Animator.hpp"

namespace aylo::plugins::animation {
namespace {
void readAnimations(ecs::ResMut<AnimationAssets> assets) {
    for (const AnimationAssets::Entry* failed : assets->readQueued()) {
        std::cerr << std::format("[Animation] {}\n", failed->error);
    }
}

/// @brief PostUpdate: advances each Animator and computes its pose, added to its entity the first time.
void animateModels(ecs::ResMut<AnimationAssets> assets, ecs::Res<ecs::Time> time, ecs::Commands& commands,
                   ecs::Query<Animator, ecs::Optional<AnimatorPose>> animators,
                   ecs::EventWriter<AnimatorFinished> finished) {
    for (auto [entity, animator, pose] : animators) {
        AnimatorPose added;
        AnimatorPose& target = pose ? *pose : added;
        const AnimateResult result = animate(*animator, target, *assets, time->delta);
        for (const std::string& warning : result.warnings) {
            std::cerr << std::format("[Animation] {}\n", warning);
        }
        if (result.finished) {
            finished.send(AnimatorFinished{.entity = entity, .clip = animator.get().clip});
        }
        if (!pose && added.skeleton != nullptr) {
            commands.add(entity, std::move(added));
        }
    }
}
}  // namespace

std::string_view AnimationPlugin::getName() const noexcept { return kName; }

std::span<const std::string_view> AnimationPlugin::getDependencies() const noexcept { return {}; }

void AnimationPlugin::build(ecs::App& app) {
    ecs::Resources& resources = app.getWorld().getResources();
    resources.insertIfAbsent<AnimationAssets>();
    resources.getMut<AnimationAssets>()->setSource(assetSourceOf(resources));
    // A model a capsule names (an Animator's skeleton) is asked for as engine.assets.animations would
    // (AssetLoaders.hpp).
    addAssetLoader(resources, {".gltf", ".glb", ".fbx"}, [&resources](const std::filesystem::path& path) {
        static_cast<void>(resources.requireMut<AnimationAssets>()->load(path));
    });
    static_cast<void>(app.getWorld().getComponents().registerType<Animator>());
    static_cast<void>(app.getWorld().getComponents().registerType<AnimatorPose>());
    static_cast<void>(app.getWorld().getEvents().registerType<AnimatorFinished>());
    addAnimationCalls(app);
    app.addSystem(ecs::Phase::kPreUpdate, std::string{kReadSystem}, &readAnimations);
    app.addSystem(ecs::Phase::kPostUpdate, std::string{kAnimateSystem}, &animateModels).setSide(ecs::Side::kBoth);
}

}  // namespace aylo::plugins::animation
