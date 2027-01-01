/*
** EPITECH PROJECT, 2026
** aylo
** File description:
** AssetRenaming
*/

#pragma once

#include <cstddef>
#include <string>
#include <string_view>
#include <vector>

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

/// @return Whether @p relative can go in the folder @p folder ("": the root) of the same root: it is not there already,
/// and a folder is not put in itself.
[[nodiscard]] AYLO_EDITOR_API bool canMoveAsset(std::string_view relative, std::string_view folder);

/// @brief Moves the files and folders @p paths of @p root to its folder @p folder ("": the root), and changes their
/// paths everywhere the game has them, as renameAsset() does. What is in a folder moved too goes with it.
/// @return How many were moved; it stops at the first that cannot be, and the status line says why.
AYLO_EDITOR_API std::size_t moveAssets(EditorState& state, AssetRoot root, const std::vector<std::string>& paths,
                                       const std::string& folder);

}  // namespace aylo::editor::panels
