/*
** EPITECH PROJECT, 2026
** aylo
** File description:
** Library
*/

#include <memory>
#include <string>

#include "aylo/ecs/app/PluginEntry.hpp"
#include "plugins/ragdoll/RagdollPlugin.hpp"

AYLO_PLUGIN_LIBRARY(registrar) {
    using aylo::plugins::ragdoll::RagdollPlugin;
    registrar.getPlugins().add(std::string{RagdollPlugin::kName}, [] { return std::make_unique<RagdollPlugin>(); });
}
