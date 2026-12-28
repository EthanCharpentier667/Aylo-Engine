/*
** EPITECH PROJECT, 2026
** aylo
** File description:
** MissingPlugins
*/

#pragma once

#include <functional>
#include <span>
#include <string>
#include <string_view>

#include "editor/EditorState.hpp"
#include "editor/Export.hpp"

/// @brief What the editor does when the user asks for something the plugins of the game do not have: it adds them.
namespace aylo::editor::panels {

/// @brief Adds @p plugins to each list of `project.luau` (project::ProjectText) and says so: the game reloads with
/// them, then @p then is done. When it cannot, a notice says why, and what to do.
/// @param reason What needs them, as the start of a sentence: "crate.glb".
/// @param then Done in the state of the next App, once what was edited is open again; it holds nothing of this one.
/// @return Whether they were added.
AYLO_EDITOR_API bool addPlugins(EditorState& state, std::span<const std::string> plugins, std::string_view reason,
                                std::function<void(EditorState&)> then = {});

/// @brief Does what addPlugins() left for after the reload. Called on the first frame of an App, once what was edited
/// is open again.
AYLO_EDITOR_API void finishAfterReload(EditorState& state);

}  // namespace aylo::editor::panels
