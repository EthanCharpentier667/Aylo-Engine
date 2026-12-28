/*
** EPITECH PROJECT, 2026
** aylo
** File description:
** MaterialDrop
*/

#include "MaterialDrop.hpp"

#include <string>
#include <utility>

#include "aylo/ecs/component/Components.hpp"
#include "aylo/ecs/entity/Entity.hpp"
#include "aylo/ecs/resource/Resources.hpp"
#include "aylo/ecs/world/World.hpp"
#include "core/asset/AssetId.hpp"
#include "core/asset/exceptions/AssetExceptions.hpp"
#include "editor/EditorState.hpp"
#include "plugins/graphics/TextureAssets.hpp"
#include "plugins/mesh/MeshRenderer.hpp"
#include "plugins/shader/MaterialAssets.hpp"
#include "plugins/shader/MaterialFile.hpp"
#include "plugins/shader/ShaderAssets.hpp"

namespace aylo::editor::panels {

namespace {
using plugins::mesh::MeshRenderer;

/// @return Whether the game knows the material file @p path, now read if it was not.
bool ensureMaterial(EditorState& state, const std::string& path) {
    ecs::Resources& resources = state.world->getResources();
    auto shaders = resources.getMut<plugins::shader::ShaderAssets>();
    auto materials = resources.getMut<plugins::shader::MaterialAssets>();
    auto textures = resources.getMut<plugins::graphics::TextureAssets>();
    if (!shaders || !materials || !textures) {
        return false;
    }
    if (materials->get(core::asset::AssetId::fromPath(path)) != nullptr) {
        return true;
    }
    try {
        static_cast<void>(plugins::shader::loadMaterialFile(path, *shaders, *materials, *textures));
        return true;
    } catch (const core::asset::exceptions::AssetLoadException& error) {
        state.status = error.what();
        return false;
    }
}
}  // namespace

bool tryMaterial(EditorState& state, const ecs::Entity entity, const std::string& path) {
    const ecs::Components& components = state.world->getComponents();
    const auto* renderer = components.get<MeshRenderer>(entity);
    if (renderer == nullptr || !ensureMaterial(state, path)) {
        return false;
    }
    const core::asset::AssetId material = core::asset::AssetId::fromPath(path);
    if (state.materialTried && state.materialTried->entity != entity) {
        settleMaterial(state, true);
    }
    if (!state.materialTried) {
        state.materialTried = MaterialTried{.entity = entity, .before = renderer->material};
    }
    state.materialTried->held = true;
    if (renderer->material != material) {
        state.world->getComponents().getMut<MeshRenderer>(entity)->material = material;
    }
    return true;
}

void settleMaterial(EditorState& state, const bool now) {
    if (!state.materialTried || (std::exchange(state.materialTried->held, false) && !now)) {
        return;
    }
    // Gone, or without its renderer, when the scene was respawned meanwhile: there is nothing to give back.
    if (auto renderer = state.world->getComponents().getMut<MeshRenderer>(state.materialTried->entity)) {
        renderer->material = state.materialTried->before;
    }
    state.materialTried.reset();
}

}  // namespace aylo::editor::panels
