/*
** EPITECH PROJECT, 2026
** aylo
** File description:
** ModelLoader
*/

#pragma once

#include <string_view>

#include "aylo/model/Clip.hpp"
#include "aylo/model/Export.hpp"
#include "aylo/model/Model.hpp"
#include "core/vfs/FileSource.hpp"

namespace aylo::model {

/// @return Whether @p path names a model format the plugin reads, by its extension (any case): `.gltf`, `.glb`,
/// `.fbx`, `.obj`.
[[nodiscard]] AYLO_MODEL_API bool isModelFile(std::string_view path);

/// @return The model of the file at @p path, read through @p source by the loader of its extension: loadGltf() for
/// `.gltf` and `.glb`, loadUfbx() for `.fbx` and `.obj`.
/// @throws core::asset::exceptions::AssetLoadException If the format is not one of those, or the file cannot be read,
/// naming the file and why.
[[nodiscard]] AYLO_MODEL_API Model loadModel(std::string_view path, const core::vfs::FileSource& source);

/// @return The skeleton and the clips of the model file at @p path, read through @p source like loadModel(), without
/// its geometry: a file with no triangle is fine. A file with no animation gives no clip.
/// @throws core::asset::exceptions::AssetLoadException If the format is not one of those, or the file cannot be read,
/// naming the file and why. An OBJ file has no animation: its skeleton and clips are empty.
[[nodiscard]] AYLO_MODEL_API Animations loadAnimations(std::string_view path, const core::vfs::FileSource& source);

}  // namespace aylo::model
