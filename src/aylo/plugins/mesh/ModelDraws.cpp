/*
** EPITECH PROJECT, 2026
** aylo
** File description:
** ModelDraws
*/

#include "plugins/mesh/ModelDraws.hpp"

#include <cstddef>
#include <format>
#include <glm/ext/matrix_float4x4.hpp>
#include <iostream>
#include <optional>
#include <span>
#include <utility>
#include <vector>

#include "aylo/contract/renderer/drawing/StaticMesh.hpp"
#include "aylo/contract/renderer/shaders/CompiledShader.hpp"
#include "aylo/contract/renderer/view/Picture.hpp"
#include "aylo/ecs/resource/Resources.hpp"
#include "core/asset/AssetId.hpp"
#include "plugins/mesh/MeshAssets.hpp"
#include "plugins/mesh/MeshRenderer.hpp"
#include "plugins/shader/Material.hpp"
#include "plugins/shader/MaterialAssets.hpp"
#include "plugins/shader/MaterialFile.hpp"
#include "plugins/shader/MaterialInstance.hpp"
#include "plugins/shader/ShaderAssets.hpp"
#include "plugins/shader/ShaderHandles.hpp"

namespace aylo::plugins::mesh {
namespace {

/// @return The material @p material was created as, a material of a `#pragma mesh` shader; nullptr (the default
/// material) for none, one not created yet, or one whose shader draws no mesh (warned about once).
const shader::ShaderHandles::Material* materialOf(core::asset::AssetId material, MeshAssets& meshes,
                                                  const shader::ShaderHandles& handles,
                                                  const shader::ShaderAssets& shaders) {
    if (material == core::asset::AssetId{}) {
        return nullptr;
    }
    const shader::ShaderHandles::Material* created = handles.getMaterial(material);
    if (created == nullptr) {
        return nullptr;
    }
    const contract::renderer::CompiledShader* compiled = shaders.get(created->shader);
    if (compiled != nullptr && compiled->findVariant(contract::renderer::ShaderTarget::kMesh) == nullptr) {
        if (meshes.firstWarningFor(material)) {
            std::cerr << std::format(
                "[Mesh] The material of a MeshRenderer has a 2D shader ('{}'): a model needs a "
                "'#pragma mesh' shader. It is drawn with the built-in one.\n",
                compiled->name);
        }
        return nullptr;
    }
    return created;
}

/// @brief Draws the passes of @p model after its first: each part's material's next pass, then theirs,
/// kMaxMaterialPasses materials at most per part (a longer chain loops, which is warned about once).
void drawNextPasses(const DrawModelPart& drawPart, contract::renderer::StaticMeshDraw draw, ModelScratch& scratch,
                    MeshAssets& meshes, const shader::MaterialAssets& materials, const shader::ShaderHandles& handles,
                    const shader::ShaderAssets& shaders) {
    draw.material = {};
    draw.listedPartsOnly = true;
    for (std::size_t pass = 1;; ++pass) {
        bool any = false;
        for (core::asset::AssetId& asset : scratch.assets) {
            const shader::Material* material = asset != core::asset::AssetId{} ? materials.get(asset) : nullptr;
            asset = material != nullptr ? material->nextPass : core::asset::AssetId{};
            any = any || asset != core::asset::AssetId{};
        }
        if (!any) {
            return;
        }
        if (pass == shader::kMaxMaterialPasses) {
            if (meshes.firstWarningFor(scratch.assets.front())) {
                std::cerr << std::format(
                    "[Mesh] A material's next passes chain more than {} materials: the rest are "
                    "not drawn (do they loop?)\n",
                    shader::kMaxMaterialPasses);
            }
            return;
        }
        scratch.created.clear();
        for (const core::asset::AssetId asset : scratch.assets) {
            const shader::ShaderHandles::Material* created = materialOf(asset, meshes, handles, shaders);
            scratch.created.push_back(created != nullptr ? created->material : contract::renderer::MaterialId{});
        }
        draw.partMaterials = scratch.created;
        drawPart(draw);
    }
}

}  // namespace

void drawModel(const DrawModelPart& drawPart, contract::renderer::StaticMeshId mesh, const glm::mat4& world,
               const MeshRenderer& model, const shader::MaterialInstance* instance, std::span<const glm::mat4> joints,
               ModelScratch& scratch, const ModelContext& context) {
    contract::renderer::StaticMeshDraw draw{.mesh = mesh,
                                            .world = world,
                                            .color = model.color,
                                            .castShadows = model.castShadows,
                                            .receiveShadows = model.receiveShadows};
    draw.joints = joints;
    const shader::ShaderHandles::Material* first =
        materialOf(model.material, *context.meshes, *context.handles, *context.shaders);
    if (first != nullptr) {
        draw.material = first->material;
    }
    const std::size_t parts = context.meshes->get(model.mesh)->partNames.size();
    scratch.assets.assign(parts, model.material);
    scratch.created.clear();
    for (std::size_t part = 0; part < parts; ++part) {
        const core::asset::AssetId own =
            part < model.materials.size() ? model.materials.at(part) : core::asset::AssetId{};
        const shader::ShaderHandles::Material* created =
            materialOf(own, *context.meshes, *context.handles, *context.shaders);
        if (own != core::asset::AssetId{}) {
            scratch.assets.at(part) = own;
        }
        first = first != nullptr ? first : created;
        scratch.created.push_back(created != nullptr ? created->material : contract::renderer::MaterialId{});
    }
    if (first != nullptr) {
        draw.instanceValues = instance != nullptr ? instance->values : first->instanceDefaults;
    }
    draw.partMaterials = scratch.created;
    drawPart(draw);
    drawNextPasses(drawPart, draw, scratch, *context.meshes, *context.materials, *context.handles, *context.shaders);
}

std::vector<contract::renderer::PictureModel> pictureModelsOf(ecs::Resources& resources, const MeshRenderer& model,
                                                              const glm::mat4& world,
                                                              const shader::MaterialInstance* instance) {
    std::vector<contract::renderer::PictureModel> drawn;
    auto meshes = resources.getMut<MeshAssets>();
    const auto* materials = resources.get<shader::MaterialAssets>();
    const auto* handles = resources.get<shader::ShaderHandles>();
    const auto* shaders = resources.get<shader::ShaderAssets>();
    if (!meshes || materials == nullptr || handles == nullptr || shaders == nullptr) {
        return drawn;
    }
    const std::optional<contract::renderer::StaticMeshId> mesh = meshes->getMesh(model.mesh);
    if (!mesh) {
        return drawn;
    }
    ModelScratch scratch;
    drawModel(
        [&drawn](const contract::renderer::StaticMeshDraw& draw) {
            contract::renderer::PictureModel made{
                .draw = draw, .partMaterials = {draw.partMaterials.begin(), draw.partMaterials.end()}};
            made.draw.partMaterials = {};
            drawn.push_back(std::move(made));
        },
        *mesh, world, model, instance, {}, scratch,
        ModelContext{.meshes = &*meshes, .materials = materials, .handles = handles, .shaders = shaders});
    return drawn;
}

}  // namespace aylo::plugins::mesh
