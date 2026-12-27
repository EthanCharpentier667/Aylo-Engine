/*
** EPITECH PROJECT, 2026
** aylo
** File description:
** BackendRegistry
*/

#include "plugins/graphics/BackendRegistry.hpp"

#include <optional>

#include "aylo/contract/platform/WindowConfig.hpp"
#include "aylo/contract/platform/WindowPlacement.hpp"
#include "core/config/Settings.hpp"

namespace aylo::plugins::graphics {

Backend BackendRegistry::createBackend(const core::config::Settings& config,
                                       const std::optional<contract::platform::WindowPlacement>& placement) const {
    contract::platform::WindowConfig window = contract::platform::WindowConfig::fromSettings(config.section("window"));
    window.placement = placement;
    Backend backend;
    backend.platform = platforms.create(config);
    backend.renderer = renderers.create(config);
    backend.renderer->setup(*backend.platform);
    backend.platform->init(window);
    backend.renderer->init(*backend.platform);
    return backend;
}

}  // namespace aylo::plugins::graphics
