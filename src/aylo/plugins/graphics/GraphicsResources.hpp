/*
** EPITECH PROJECT, 2026
** aylo
** File description:
** GraphicsResources
*/

#pragma once

#include <memory>

#include "aylo/contract/renderer/drawing/Color.hpp"
#include "aylo/ecs/resource/ResourceTraits.hpp"
#include "core/config/Settings.hpp"
#include "plugins/GlmReflection.hpp"  // IWYU pragma: keep
#include "plugins/graphics/BackendRegistry.hpp"
#include "plugins/graphics/Export.hpp"

namespace aylo::plugins::graphics {
// The started platform and renderer, as a main-thread resource: GLFW and Vulkan must be used from the main thread.
AYLO_ECS_RESOURCE(Backend, "aylo.Backend");

/// @brief The colour each frame is cleared with. Scripts read and write it (`aylo.ClearColor`, field `value`).
struct ClearColor {
    contract::renderer::Color value{0.05F, 0.05F, 0.15F, 1.0F};  ///< RGBA, each in [0, 1].

    /// @brief Reads `clearColor` of the `graphics` section: `{ r, g, b }` (opaque) or `{ r, g, b, a }`, each in [0, 1].
    /// @param settings The `graphics` section.
    /// @return The colour, or the default one if the key is not set.
    /// @throws core::config::exceptions::SettingsException If a key is unknown or the colour is not 3 or 4 numbers in
    /// [0, 1].
    [[nodiscard]] AYLO_PLUGIN_GRAPHICS_API static ClearColor fromSettings(const core::config::Settings& settings);
};
AYLO_ECS_RESOURCE(ClearColor, "aylo.ClearColor", value);

/// @brief What the Startup system needs to create the Backend: the registered platforms and renderers, and the
/// configuration naming the pair to start. Inserted by GraphicsPlugin::build(), which may not open a window itself.
struct BackendSetup {
    std::unique_ptr<plugins::graphics::BackendRegistry> registry;  ///< The platforms and renderers by name.
    core::config::Settings settings;                               ///< `platform`, `renderer`, `window`...
};
AYLO_ECS_RESOURCE(BackendSetup, "aylo.BackendSetup");
}  // namespace aylo::plugins::graphics
