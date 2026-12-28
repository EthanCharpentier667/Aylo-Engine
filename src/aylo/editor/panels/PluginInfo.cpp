/*
** EPITECH PROJECT, 2026
** aylo
** File description:
** PluginInfo
*/

#include "PluginInfo.hpp"

#include <algorithm>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "aylo/ecs/app/App.hpp"
#include "aylo/ecs/app/Plugin.hpp"
#include "editor/gui/Text.hpp"

namespace aylo::editor::panels {

PluginList collectPlugins(const ecs::App& app, std::string_view filter) {
    PluginList list;
    const std::vector<const ecs::Plugin*> plugins = app.getPlugins();
    for (const ecs::Plugin* plugin : plugins) {
        if (!gui::containsIgnoringCase(plugin->getName(), filter)) {
            continue;
        }
        PluginRow row;
        row.name = std::string{plugin->getName()};
        row.isEngine = row.name.starts_with("aylo.");
        for (const std::string_view dependency : plugin->getDependencies()) {
            row.requires_.emplace_back(dependency);
        }
        for (const ecs::Plugin* other : plugins) {
            const auto dependencies = other->getDependencies();
            if (std::ranges::find(dependencies, plugin->getName()) != dependencies.end()) {
                row.requiredBy.emplace_back(other->getName());
            }
        }
        list.loaded.push_back(std::move(row));
    }
    for (std::string& name : app.getPluginRegistry().getNames()) {
        if (!app.hasPlugin(name) && gui::containsIgnoringCase(name, filter)) {
            list.notLoaded.push_back(std::move(name));
        }
    }
    return list;
}

}  // namespace aylo::editor::panels
