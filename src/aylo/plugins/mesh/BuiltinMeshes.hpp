/*
** EPITECH PROJECT, 2026
** aylo
** File description:
** BuiltinMeshes
*/

#pragma once

#include <optional>
#include <span>
#include <string_view>

#include "aylo/contract/renderer/drawing/StaticMesh.hpp"
#include "plugins/mesh/Export.hpp"

/// @brief The simple shapes the engine gives as meshes, named like a model file but read from none: a script, a capsule
/// or the editor names them wherever it names a model.
/// @details Their name starts with "@aylo/", as the engine's shaders do, and ends in `.mesh`, a format no model file
/// has, so none is ever taken for a file of a game. They are 1 unit big, centred on their origin (the plane on y = 0),
/// as the colliders of the same shape are by default: a cube is a `box`, a sphere a `sphere`, a capsule a `capsule`.
namespace aylo::plugins::mesh {

/// @brief What the names of the engine's meshes start with.
inline constexpr std::string_view kBuiltinMeshPrefix = "@aylo/";

/// @brief Their extension, which the MeshPlugin loads (AssetLoaders).
inline constexpr std::string_view kBuiltinMeshExtension = ".mesh";

/// @return The names of the engine's meshes: "@aylo/cube.mesh"...
[[nodiscard]] AYLO_PLUGIN_MESH_API std::span<const std::string_view> getBuiltinMeshNames() noexcept;

/// @return Whether @p path names a mesh of the engine, one that exists or not.
[[nodiscard]] AYLO_PLUGIN_MESH_API bool isBuiltinMesh(std::string_view path) noexcept;

/// @return The mesh named @p name: outward normals, texture coordinates and tangents, counter-clockwise triangles, one
/// white part; nothing if the engine has none of that name.
[[nodiscard]] AYLO_PLUGIN_MESH_API std::optional<contract::renderer::StaticMeshDesc> makeBuiltinMesh(
    std::string_view name);

}  // namespace aylo::plugins::mesh
