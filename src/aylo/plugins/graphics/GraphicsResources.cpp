/*
** EPITECH PROJECT, 2026
** aylo
** File description:
** GraphicsResources
*/

#include "plugins/graphics/GraphicsResources.hpp"

#include <algorithm>
#include <vector>

#include "core/config/Settings.hpp"
#include "core/config/exceptions/ConfigExceptions.hpp"

namespace aylo::plugins::graphics {
ClearColor ClearColor::fromSettings(const core::config::Settings& settings) {
    settings.checkKeys({"clearColor"}, "graphics");
    ClearColor color;
    if (!settings.has("clearColor")) {
        return color;
    }
    const std::vector<double> rgba = settings.getNumberList("clearColor", {});
    const bool inRange =
        std::ranges::all_of(rgba, [](const double channel) { return channel >= 0.0 && channel <= 1.0; });
    if ((rgba.size() != 3 && rgba.size() != 4) || !inRange) {
        throw core::config::exceptions::SettingsException{
            "Setting 'graphics.clearColor' must be { r, g, b } or { r, g, b, a }, each in [0, 1]"};
    }
    color.value = {static_cast<float>(rgba.at(0)), static_cast<float>(rgba.at(1)), static_cast<float>(rgba.at(2)),
                   rgba.size() == 4 ? static_cast<float>(rgba.at(3)) : 1.0F};
    return color;
}
}  // namespace aylo::plugins::graphics
