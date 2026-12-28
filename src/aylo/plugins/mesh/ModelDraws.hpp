/*
** EPITECH PROJECT, 2026
** aylo
** File description:
** ModelDraws
*/

#pragma once

#include <functional>
#include <glm/ext/matrix_float4x4.hpp>
#include <span>
#include <vector>

#include "aylo/contract/renderer/drawing/StaticMesh.hpp"
#include "aylo/contract/renderer/shaders/CompiledShader.hpp"
#include "aylo/contract/renderer/view/Picture.hpp"
#include "aylo/ecs/resource/Resources.hpp"
#include "core/asset/AssetId.hpp"
#include "plugins/mesh/Export.hpp"
#include "plugins/mesh/MeshAssets.hpp"
#include "plugins/mesh/MeshRenderer.hpp"
#include "plugins/shader/MaterialAssets.hpp"
#include "plugins/shader/MaterialInstance.hpp"
#include "plugins/shader/ShaderAssets.hpp"
#include "plugins/shader/ShaderHandles.hpp"

/// @file What the renderer is asked for to draw a MeshRenderer: the drawings of its model, one per pass of its
/// materials. The MeshPlugin draws the world's with it, the editor the ones of a picture (IRenderer::drawPicture()).
namespace aylo::plugins::mesh {

/// @brief What drawModel() reuses from one model to the next, so a frame allocates nothing once it is big enough.
struct ModelScratch {
    std::vector<core::asset::AssetId> assets;             ///< Per part: the material of the pass drawn.
    std::vector<contract::renderer::MaterialId> created;  ///< Per part: what the renderer created it as.
};

/// @brief What drawModel() reads besides the model: the assets and the renderer's materials.
struct ModelContext {
    MeshAssets* meshes;                       ///< The models, and the materials warned about.
    const shader::MaterialAssets* materials;  ///< The materials: their next passes.
    const shader::ShaderHandles* handles;     ///< The materials created in the renderer.
    const shader::ShaderAssets* shaders;      ///< The shaders: whether they draw a model.
};

/// @brief Takes one drawing of a model; its spans are only valid during the call.
using DrawModelPart = std::function<void(const contract::renderer::StaticMeshDraw&)>;

/// @brief Hands @p drawPart what draws @p model at @p world: each part with its material (MeshRenderer::materials, or
/// else MeshRenderer::material) and @p instance's values (or else its first material's defaults), in the pose of
/// @p joints (none: as uploaded), then the next passes.
/// @param mesh The renderer's mesh of model.mesh (MeshAssets::getMesh()).
AYLO_PLUGIN_MESH_API void drawModel(const DrawModelPart& drawPart, contract::renderer::StaticMeshId mesh,
                                    const glm::mat4& world, const MeshRenderer& model,
                                    const shader::MaterialInstance* instance, std::span<const glm::mat4> joints,
                                    ModelScratch& scratch, const ModelContext& context);

/// @return What a picture draws for @p model at @p world, in its bind pose (drawModel()), with the assets of
/// @p resources; empty while its mesh is not loaded, or without the MeshPlugin.
[[nodiscard]] AYLO_PLUGIN_MESH_API std::vector<contract::renderer::PictureModel> pictureModelsOf(
    ecs::Resources& resources, const MeshRenderer& model, const glm::mat4& world,
    const shader::MaterialInstance* instance = nullptr);

}  // namespace aylo::plugins::mesh
