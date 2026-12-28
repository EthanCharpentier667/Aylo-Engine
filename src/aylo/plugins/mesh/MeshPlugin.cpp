/*
** EPITECH PROJECT, 2026
** aylo
** File description:
** MeshPlugin
*/

#include "plugins/mesh/MeshPlugin.hpp"

#include <algorithm>
#include <array>
#include <cstddef>
#include <exception>
#include <filesystem>
#include <format>
#include <glm/ext/matrix_float4x4.hpp>
#include <iostream>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "aylo/contract/renderer/IRenderer.hpp"
#include "aylo/contract/renderer/drawing/StaticMesh.hpp"
#include "aylo/contract/renderer/drawing/Texture.hpp"
#include "aylo/ecs/app/App.hpp"
#include "aylo/ecs/query/Query.hpp"
#include "aylo/ecs/query/QueryTerms.hpp"
#include "aylo/ecs/resource/Resources.hpp"
#include "aylo/ecs/schedule/Phase.hpp"
#include "aylo/ecs/system/ResourceParam.hpp"
#include "aylo/ecs/system/Side.hpp"
#include "aylo/model/Model.hpp"
#include "aylo/model/ModelLoader.hpp"
#include "core/asset/AssetId.hpp"
#include "core/asset/exceptions/AssetExceptions.hpp"
#include "core/vfs/FileSource.hpp"
#include "plugins/AssetDirectory.hpp"
#include "plugins/AssetLoaders.hpp"
#include "plugins/animation/AnimationPlugin.hpp"
#include "plugins/animation/Animator.hpp"
#include "plugins/graphics/BackendRegistry.hpp"
#include "plugins/graphics/GraphicsPlugin.hpp"
#include "plugins/graphics/GraphicsResources.hpp"  // IWYU pragma: keep
#include "plugins/graphics/TextureAssets.hpp"
#include "plugins/mesh/BuiltinMeshes.hpp"
#include "plugins/mesh/MeshAssets.hpp"
#include "plugins/mesh/MeshCalls.hpp"
#include "plugins/mesh/MeshRenderer.hpp"
#include "plugins/mesh/ModelDraws.hpp"
#include "plugins/shader/MaterialAssets.hpp"
#include "plugins/shader/MaterialInstance.hpp"
#include "plugins/shader/ShaderAssets.hpp"
#include "plugins/shader/ShaderHandles.hpp"
#include "plugins/shader/ShaderPlugin.hpp"
#include "plugins/transform/Transform.hpp"
#include "plugins/transform/TransformMath.hpp"
#include "plugins/transform/TransformPlugin.hpp"

namespace aylo::plugins::mesh {
namespace {

static_assert(kPartMaps == model::kPartMapCount, "MeshAssets keeps a texture per map of a model's part");

/// @return The renderer, or null before the GraphicsPlugin created the backend.
contract::renderer::IRenderer* rendererOf(graphics::Backend& backend) noexcept {
    return backend.platform != nullptr ? backend.renderer.get() : nullptr;
}

/// @brief Fails @p entry with @p error, said on the error output.
void fail(MeshAssets::Entry& entry, std::string error) {
    std::cerr << "[Mesh] " << error << '\n';
    entry.error = std::move(error);
    entry.state = MeshState::kFailed;
    entry.model.reset();
}

/// @return The texture asset of image @p image of @p model as map @p map of a part. The emissive map is a colour, read
/// as the base colour is; the others are data, read linear under a name of their own (`<image>#linear`), so an image a
/// file also uses as a colour gets two textures. None, said on the error output, when the file of a data map cannot be
/// read: the part goes without that map.
std::optional<core::asset::AssetId> loadMap(const model::Model& model, std::size_t image, std::size_t map,
                                            const std::string& path, const core::vfs::FileSource& source,
                                            graphics::TextureAssets& textures) {
    const model::ModelImage& file = model.images.at(image);
    const bool colour = map == static_cast<std::size_t>(model::PartMap::kEmissive);
    contract::renderer::TextureDesc desc{.filter = contract::renderer::TextureFilter::kLinear, .repeat = true};
    if (colour) {
        return file.path.empty() ? textures.load(std::format("{}#image{}", path, image), file.encoded, desc)
                                 : textures.load(std::filesystem::path{file.path}, desc);
    }
    desc.encoding = contract::renderer::TextureEncoding::kLinear;
    if (!file.path.empty()) {
        try {
            const std::string bytes = source.read(file.path);
            return textures.load(file.path + "#linear", std::as_bytes(std::span{bytes}), desc);
        } catch (const core::asset::exceptions::AssetLoadException& error) {
            std::cerr << std::format("[Mesh] Mesh '{}': a map is left out: {}\n", path, error.what());
            return std::nullopt;
        }
    }
    return textures.load(std::format("{}#image{}#linear", path, image), file.encoded, desc);
}

/// @return Per part of @p model, the texture assets of its maps (loadMap()).
std::vector<std::array<std::optional<core::asset::AssetId>, kPartMaps>> loadMaps(const model::Model& model,
                                                                                 const std::string& path,
                                                                                 const core::vfs::FileSource& source,
                                                                                 graphics::TextureAssets& textures) {
    std::vector<std::array<std::optional<core::asset::AssetId>, kPartMaps>> parts;
    for (const auto& maps : model.partMaps) {
        auto& assets = parts.emplace_back();
        for (std::size_t map = 0; map < maps.size(); ++map) {
            if (const std::optional<std::size_t>& image = maps.at(map)) {
                assets.at(map) = loadMap(model, *image, map, path, source, textures);
            }
        }
    }
    return parts;
}

/// @brief Makes the engine's mesh @p entry names (BuiltinMeshes.hpp), or fails it, naming the ones there are.
void makeBuiltin(MeshAssets::Entry& entry) {
    std::optional<contract::renderer::StaticMeshDesc> mesh = makeBuiltinMesh(entry.path);
    if (!mesh) {
        std::string names;
        for (const std::string_view name : getBuiltinMeshNames()) {
            names += std::format("{}{}", names.empty() ? "" : ", ", name);
        }
        fail(entry, std::format("Mesh '{}': the engine has no such mesh; it has {}", entry.path, names));
        return;
    }
    auto model = std::make_shared<model::Model>();
    model->mesh = std::move(*mesh);
    entry.partTextures.assign(1, std::nullopt);
    entry.partMapTextures.assign(1, {});
    entry.partNames.assign(1, std::string{});
    entry.model = std::move(model);
    entry.state = MeshState::kWaitingTextures;
}

/// @brief Render, before the GraphicsPlugin loads the textures: reads the queued model files and asks for the textures
/// of their parts (TextureAssets is appended to, as by the text and tilemap plugins).
void readMeshes(ecs::ResMut<MeshAssets> meshes, ecs::ResAppend<graphics::TextureAssets> textures) {
    for (const core::asset::AssetId id : meshes->getIds()) {
        MeshAssets::Entry& entry = *meshes->getMut(id);
        if (entry.state != MeshState::kQueued) {
            continue;
        }
        if (isBuiltinMesh(entry.path)) {
            makeBuiltin(entry);
            continue;
        }
        if (meshes->getSource() == nullptr) {
            fail(entry, std::format("Mesh '{}': there is no assets folder to read it from", entry.path));
            continue;
        }
        try {
            auto model = std::make_shared<model::Model>(model::loadModel(entry.path, *meshes->getSource()));
            const contract::renderer::TextureDesc desc{.filter = contract::renderer::TextureFilter::kLinear,
                                                       .repeat = true};
            std::vector<std::optional<core::asset::AssetId>> images(model->images.size());
            for (std::size_t index = 0; index < model->images.size(); ++index) {
                const model::ModelImage& image = model->images.at(index);
                images.at(index) = image.path.empty() ? textures->load(std::format("{}#image{}", entry.path, index),
                                                                       image.encoded, desc)
                                                      : textures->load(std::filesystem::path{image.path}, desc);
            }
            entry.partTextures.clear();
            for (const std::optional<std::size_t>& image : model->partImages) {
                entry.partTextures.push_back(image ? images.at(*image) : std::nullopt);
            }
            entry.partMapTextures = loadMaps(*model, entry.path, *meshes->getSource(), *textures);
            entry.partNames = model->partNames;
            entry.model = std::move(model);
            entry.state = MeshState::kWaitingTextures;
        } catch (const std::exception& error) {
            fail(entry, error.what());
        }
    }
}

/// @return Whether every texture of @p entry is done loading (loaded or failed).
bool texturesSettled(const MeshAssets::Entry& entry, const graphics::TextureAssets& textures) {
    const auto settled = [&textures](const std::optional<core::asset::AssetId>& texture) {
        const graphics::TextureAssets::Entry* known = texture ? textures.get(*texture) : nullptr;
        return known == nullptr || known->state != graphics::AssetState::kQueued;
    };
    return std::ranges::all_of(entry.partTextures, settled) &&
           std::ranges::all_of(entry.partMapTextures,
                               [&settled](const auto& maps) { return std::ranges::all_of(maps, settled); });
}

/// @brief Creates the meshes whose textures are settled.
void uploadMeshes(contract::renderer::IRenderer& renderer, MeshAssets& meshes,
                  const graphics::TextureAssets& textures) {
    for (const core::asset::AssetId id : meshes.getIds()) {
        MeshAssets::Entry& entry = *meshes.getMut(id);
        if (entry.state != MeshState::kWaitingTextures || !texturesSettled(entry, textures)) {
            continue;
        }
        if (!renderer.supports3D()) {
            fail(entry, std::format("Mesh '{}': this renderer does not draw 3D", entry.path));
            continue;
        }
        contract::renderer::StaticMeshDesc desc = entry.model->mesh;
        const auto created = [&textures](const std::optional<core::asset::AssetId>& texture) {
            return texture ? textures.getTexture(*texture).value_or(contract::renderer::TextureId{})
                           : contract::renderer::TextureId{};
        };
        for (std::size_t part = 0; part < desc.parts.size(); ++part) {
            contract::renderer::StaticMeshPart& made = desc.parts.at(part);
            if (part < entry.partTextures.size()) {
                made.texture = created(entry.partTextures.at(part));
            }
            if (part < entry.partMapTextures.size()) {
                const auto& maps = entry.partMapTextures.at(part);
                made.metallicRoughnessTexture =
                    created(maps.at(static_cast<std::size_t>(model::PartMap::kMetallicRoughness)));
                made.normalTexture = created(maps.at(static_cast<std::size_t>(model::PartMap::kNormal)));
                made.occlusionTexture = created(maps.at(static_cast<std::size_t>(model::PartMap::kOcclusion)));
                made.emissiveTexture = created(maps.at(static_cast<std::size_t>(model::PartMap::kEmissive)));
            }
        }
        try {
            entry.mesh = renderer.createStaticMesh(desc);
            entry.bounds = contract::renderer::computeBounds(desc);
            entry.state = MeshState::kLoaded;
            entry.model.reset();
        } catch (const std::exception& error) {
            fail(entry, std::format("Mesh '{}': {}", entry.path, error.what()));
        }
    }
}

/// @brief Render: creates the meshes whose textures are ready, then draws each MeshRenderer whose mesh is loaded, at
/// its GlobalTransform3D, in the pose of its AnimatorPose if it has one (drawModel()). One system, placed among the
/// GraphicsPlugin's own, so no other plugin's use of the backend needs an order with it.
void drawMeshes(
    ecs::NonSendMut<graphics::Backend> backend, ecs::ResMut<MeshAssets> meshes,
    ecs::Res<graphics::TextureAssets> textures, ecs::Res<shader::ShaderHandles> handles,
    ecs::Res<shader::ShaderAssets> shaders, ecs::Res<shader::MaterialAssets> materials,
    ecs::Query<const transform::GlobalTransform3D, const MeshRenderer, ecs::Optional<const shader::MaterialInstance>,
               ecs::Optional<const animation::AnimatorPose>, ecs::Enabled>
        renderers) {
    contract::renderer::IRenderer* renderer = rendererOf(*backend);
    if (renderer == nullptr) {
        return;
    }
    uploadMeshes(*renderer, *meshes, *textures);
    if (!renderer->supports3D()) {
        return;
    }
    ModelScratch scratch;
    const auto draw = [renderer](const contract::renderer::StaticMeshDraw& made) { renderer->drawStaticMesh(made); };
    const ModelContext context{
        .meshes = &*meshes, .materials = &*materials, .handles = &*handles, .shaders = &*shaders};
    for (auto [entity, global, model, instance, pose] : renderers) {
        if (const std::optional<contract::renderer::StaticMeshId> mesh = meshes->getMesh(model.mesh)) {
            const std::span<const glm::mat4> joints =
                pose != nullptr ? std::span<const glm::mat4>{pose->joints} : std::span<const glm::mat4>{};
            drawModel(draw, *mesh, transform::toMatrix(global), model, instance, joints, scratch, context);
        }
    }
}

}  // namespace

std::string_view MeshPlugin::getName() const noexcept { return kName; }

std::span<const std::string_view> MeshPlugin::getDependencies() const noexcept {
    static constexpr std::array<std::string_view, 4> kDependencies{
        graphics::GraphicsPlugin::kName, shader::ShaderPlugin::kName, transform::TransformPlugin::kName,
        animation::AnimationPlugin::kName};
    return kDependencies;
}

void MeshPlugin::build(ecs::App& app) {
    ecs::Resources& resources = app.getWorld().getResources();
    resources.insertIfAbsent<MeshAssets>();
    resources.getMut<MeshAssets>()->setSource(assetSourceOf(resources));
    // A model a capsule names is loaded as engine.assets.mesh would (AssetLoaders.hpp).
    addAssetLoader(resources, {".gltf", ".glb", ".fbx", ".obj", kBuiltinMeshExtension},
                   [&resources](const std::filesystem::path& path) {
                       static_cast<void>(resources.requireMut<MeshAssets>()->load(path));
                   });
    static_cast<void>(app.getWorld().getComponents().registerType<MeshRenderer>());
    addMeshCalls(app);

    app.addSystem(ecs::Phase::kRender, std::string{kReadSystem}, &readMeshes)
        .before(std::string{graphics::GraphicsPlugin::kTexturesSystem})
        .setSide(ecs::Side::kClient);
    app.addSystem(ecs::Phase::kRender, std::string{kDrawSystem}, &drawMeshes)
        .after(std::string{graphics::GraphicsPlugin::kLines3DSystem})
        .before(std::string{graphics::GraphicsPlugin::kCameraSystem})
        .setSide(ecs::Side::kClient);
}

}  // namespace aylo::plugins::mesh
