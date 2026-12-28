/*
** EPITECH PROJECT, 2026
** aylo
** File description:
** MissingPlugins
*/

#include "MissingPlugins.hpp"

#include <algorithm>
#include <cstddef>
#include <filesystem>
#include <format>
#include <functional>
#include <iterator>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "aylo/ecs/app/App.hpp"
#include "aylo/ecs/app/PluginRegistry.hpp"
#include "aylo/ecs/world/World.hpp"
#include "core/layout/Layout.hpp"
#include "editor/EditorState.hpp"
#include "editor/project/ProjectDraft.hpp"
#include "editor/project/ProjectText.hpp"
#include "plugins/HotReload.hpp"

namespace aylo::editor::panels {
namespace {
/// @return @p names in a sentence: "aylo.Mesh and aylo.Shader".
std::string joined(std::span<const std::string> names) {
    std::string text;
    for (std::size_t index = 0; index < names.size(); ++index) {
        if (index > 0) {
            text += index + 1 == names.size() ? " and " : ", ";
        }
        text += *std::next(names.begin(), static_cast<std::ptrdiff_t>(index));
    }
    return text;
}

/// @return Why @p plugins cannot be added now, for @p reason; "": they can.
std::string whyNotAdded(const EditorState& state, std::span<const std::string> plugins, std::string_view reason) {
    const std::vector<std::string> known = state.app->getPluginRegistry().getNames();
    for (const std::string& plugin : plugins) {
        if (std::ranges::find(known, plugin) == known.end()) {
            return std::format("{} needs the plugin {}, which this engine does not have", reason, plugin);
        }
    }
    if (const std::string_view unsaved = state.getUnsavedDocument(); !unsaved.empty()) {
        return std::format("{} needs {}. Save {} first: the game reloads to get it", reason, joined(plugins), unsaved);
    }
    return state.assets.empty() ? std::format("{} needs {}", reason, joined(plugins)) : std::string{};
}
}  // namespace

bool addPlugins(EditorState& state, std::span<const std::string> plugins, std::string_view reason,
                std::function<void(EditorState&)> then) {
    if (std::string problem = whyNotAdded(state, plugins, reason); !problem.empty()) {
        state.refuse(std::move(problem));
        return false;
    }
    project::ProjectDraft draft;
    draft.follow(state.assets.parent_path() / core::layout::kProjectFile);
    for (const std::string& plugin : plugins) {
        if (!draft.text().addPlugin(plugin)) {
            state.refuse(std::format("{} needs {}, and project.luau computes its list of plugins: add it there", reason,
                                     joined(plugins)));
            return false;
        }
    }
    if (!draft.isChanged()) {  // listed, and yet the game runs without them: adding them again would not help
        state.refuse(
            std::format("{} needs {}. project.luau names it, but the game runs without: look at how the file sets "
                        "engine.settings.plugins",
                        reason, joined(plugins)));
        return false;
    }
    if (const auto written = draft.apply(); !written) {
        state.refuse(written.error());
        return false;
    }
    if (plugins::hotReloaderOf(state.world->getResources()) == nullptr) {
        state.notify(std::format("{} added to project.luau, as {} needs it. Close the editor and open it again",
                                 joined(plugins), reason));
        return true;
    }
    state.notify(std::format("{} added to your game (project.luau), as {} needs it", joined(plugins), reason));
    state.session->afterReload = std::move(then);
    return true;
}

void finishAfterReload(EditorState& state) {
    if (const std::function<void(EditorState&)> then = std::exchange(state.session->afterReload, {})) {
        then(state);
    }
}

}  // namespace aylo::editor::panels
