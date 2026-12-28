/*
** EPITECH PROJECT, 2026
** aylo
** File description:
** AssetRenaming
*/

#pragma once

#include <string>
#include <string_view>

#include "editor/EditorState.hpp"
#include "editor/Export.hpp"
#include "editor/panels/AssetKind.hpp"

namespace aylo::editor::panels {

/// @return The name of the file or folder @p name without what a rename leaves as it is: the extension of a file.
[[nodiscard]] AYLO_EDITOR_API std::string shownName(std::string_view name, AssetKind kind);

/// @brief Gives the file or the folder @p relative of @p root the name @p text, a file keeping its extension, and
/// changes its name everywhere the game has it: the scenes and the actors, open and unsaved ones included, the
/// materials, the other assets, the scripts and `project.luau`. The Console lists the files changed.
/// @return Whether it was renamed; if not, the status line says why and nothing changed.
AYLO_EDITOR_API bool renameAsset(EditorState& state, AssetRoot root, const std::string& relative,
                                 std::string_view text);

}  // namespace aylo::editor::panels
