/*
** EPITECH PROJECT, 2026
** aylo
** File description:
** Library
*/

#include <memory>
#include <string>

#include "aylo/ecs/app/PluginEntry.hpp"
#include "plugins/animation/AnimationCalls.hpp"
#include "plugins/animation/AnimationPlugin.hpp"

AYLO_PLUGIN_LIBRARY(registrar) {
    aylo::plugins::animation::addAnimationForms(registrar.getPlugins());
    using aylo::plugins::animation::AnimationPlugin;
    registrar.getPlugins().add(std::string{AnimationPlugin::kName}, [] { return std::make_unique<AnimationPlugin>(); });
}
