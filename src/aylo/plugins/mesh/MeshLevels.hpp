/*
** EPITECH PROJECT, 2026
** aylo
** File description:
** MeshLevels
*/

#pragma once

#include <vector>

#include "aylo/ecs/component/ComponentTraits.hpp"
#include "core/asset/AssetId.hpp"
#include "plugins/AssetIdReflection.hpp"  // IWYU pragma: keep

namespace aylo::plugins::mesh {

/// @brief The component ("aylo.MeshLevels") that chooses the levels of detail of its entity's MeshRenderer: lighter
/// models drawn in place of its mesh as it gets smaller on the screen.
/// @details Without it, a model whose file holds levels (glTF's MSFT_lod) uses them, at the file's sizes. A model's
/// size is the share of the view's height its longest side takes: 1 when it fills it from bottom to top. A level that
/// is not loaded yet is replaced by the nearest more detailed one that is. Client-side, as MeshRenderer.
/// @code
/// commands.spawn()
///     .add(aylo::plugins::transform::Transform3D{})
///     .add(aylo::plugins::mesh::MeshRenderer{.mesh = meshes.load("models/tree.glb")})
///     .add(aylo::plugins::mesh::MeshLevels{.meshes = {meshes.load("models/tree_far.glb")}, .sizes = {0.2F}});
/// @endcode
struct MeshLevels {
    std::vector<core::asset::AssetId> meshes;  ///< The lighter models, from the nearest to the farthest; none: those of
                                               ///< the mesh's file.
    std::vector<float> sizes;  ///< Per level, the mesh itself first: the size under which the next one is drawn, and
                               ///< after the last level, nothing. A missing one is 0.3, then a third of it at each
                               ///< level; with no size and no mesh, those of the mesh's file.
};

AYLO_ECS_COMPONENT(MeshLevels, "aylo.MeshLevels", meshes, sizes);
}  // namespace aylo::plugins::mesh
