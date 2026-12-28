/*
** EPITECH PROJECT, 2026
** aylo
** File description:
** AssetChoices
*/

#pragma once

#include <filesystem>
#include <string>
#include <string_view>
#include <vector>

#include "editor/Export.hpp"

namespace aylo::editor::panels {

/// @return Whether an asset field named @p field holds a file the user picks in a list: "mesh", "texture", "font"... A
/// field that holds the id of a name (a clip, a state of an animation graph) does not.
[[nodiscard]] AYLO_EDITOR_API bool isFileField(std::string_view field) noexcept;

/// @return What an asset field named @p field can name: the files of its kind in the folder @p assets (paths relative
/// to it, sorted), after the engine's own meshes for a "mesh" (plugins/mesh/BuiltinMeshes.hpp). Empty for a field that
/// is not an isFileField().
[[nodiscard]] AYLO_EDITOR_API std::vector<std::string> findAssetChoices(const std::filesystem::path& assets,
                                                                        std::string_view field);

/// @return The shaders a material can use, to pick one from: the engine's for a model, then the `.glsl` files of
/// @p assets that are shaders, sorted. A file of functions other shaders include is not one.
[[nodiscard]] AYLO_EDITOR_API std::vector<std::string> findShaderChoices(const std::filesystem::path& assets);

/// @return The `.scene` files of the folder @p assets, by path in it, sorted.
[[nodiscard]] AYLO_EDITOR_API std::vector<std::string> findScenes(const std::filesystem::path& assets);

}  // namespace aylo::editor::panels
