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
#include <cstdint>
#include <exception>
#include <filesystem>
#include <format>
#include <glm/ext/matrix_float4x4.hpp>
#include <glm/ext/vector_float3.hpp>
#include <glm/ext/vector_float4.hpp>
#include <glm/geometric.hpp>
#include <glm/gtc/matrix_access.hpp>
#include <iostream>
#include <iterator>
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
#include "aylo/contract/renderer/shaders/CompiledShader.hpp"
#include "aylo/contract/renderer/view/View3D.hpp"
#include "aylo/ecs/app/App.hpp"
#include "aylo/ecs/entity/Entity.hpp"
#include "aylo/ecs/query/Query.hpp"
#include "aylo/ecs/query/QueryTerms.hpp"
#include "aylo/ecs/resource/Resources.hpp"
#include "aylo/ecs/schedule/Phase.hpp"
#include "aylo/ecs/system/ResourceParam.hpp"
#include "aylo/ecs/system/Side.hpp"
#include "aylo/model/Model.hpp"
#include "aylo/model/ModelLoader.hpp"
#include "aylo/model/Skeleton.hpp"
#include "core/asset/AssetId.hpp"
#include "core/asset/exceptions/AssetExceptions.hpp"
#include "core/hash/NameHash.hpp"
#include "core/vfs/FileSource.hpp"
#include "plugins/AssetDirectory.hpp"
#include "plugins/AssetLoaders.hpp"
#include "plugins/animation/AnimationPlugin.hpp"
#include "plugins/animation/Animator.hpp"
#include "plugins/graphics/BackendRegistry.hpp"
#include "plugins/graphics/GraphicsPlugin.hpp"
#include "plugins/graphics/GraphicsResources.hpp"  // IWYU pragma: keep
#include "plugins/graphics/TextureAssets.hpp"
#include "plugins/mesh/LevelChoice.hpp"
#include "plugins/mesh/MeshAssets.hpp"
#include "plugins/mesh/MeshCalls.hpp"
#include "plugins/mesh/MeshLevels.hpp"
#include "plugins/mesh/MeshRenderer.hpp"
#include "plugins/shader/Material.hpp"
#include "plugins/shader/MaterialAssets.hpp"
#include "plugins/shader/MaterialFile.hpp"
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

/// @return Per part of level @p level of @p model, the texture assets of its maps (loadMap()).
std::vector<std::array<std::optional<core::asset::AssetId>, kPartMaps>> loadMaps(const model::Model& model,
                                                                                 const model::ModelLevel& level,
                                                                                 const std::string& path,
                                                                                 const core::vfs::FileSource& source,
                                                                                 graphics::TextureAssets& textures) {
    std::vector<std::array<std::optional<core::asset::AssetId>, kPartMaps>> parts;
    for (const auto& maps : level.partMaps) {
        auto& assets = parts.emplace_back();
        for (std::size_t map = 0; map < maps.size(); ++map) {
            if (const std::optional<std::size_t>& image = maps.at(map)) {
                assets.at(map) = loadMap(model, *image, map, path, source, textures);
            }
        }
    }
    return parts;
}

/// @return What tells the bones of @p skeleton from another's: a hash of their names in order, but for the bone of the
/// vertices that never move, which only some levels of a model have. 0 without bones.
std::uint64_t skeletonKey(const model::Skeleton& skeleton) {
    std::string names;
    for (const model::Bone& bone : skeleton.bones) {
        if (bone.name != model::kStaticBone) {
            names += bone.name;
            names += '\n';
        }
    }
    return names.empty() ? 0 : core::hash::hashName(names);
}

/// @brief Render, before the GraphicsPlugin loads the textures: reads the queued model files and asks for the textures
/// of their parts (TextureAssets is appended to, as by the text and tilemap plugins).
void readMeshes(ecs::ResMut<MeshAssets> meshes, ecs::ResAppend<graphics::TextureAssets> textures) {
    for (const core::asset::AssetId id : meshes->getIds()) {
        MeshAssets::Entry& entry = *meshes->getMut(id);
        if (entry.state != MeshState::kQueued) {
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
            const auto readLevel = [&](const model::ModelLevel& level) {
                MeshAssets::Level made;
                for (const std::optional<std::size_t>& image : level.partImages) {
                    made.partTextures.push_back(image ? images.at(*image) : std::nullopt);
                }
                made.partMapTextures = loadMaps(*model, level, entry.path, *meshes->getSource(), *textures);
                made.partNames = level.partNames;
                return made;
            };
            static_cast<MeshAssets::Level&>(entry) = readLevel(*model);
            entry.levels.clear();
            std::ranges::transform(model->levels, std::back_inserter(entry.levels), readLevel);
            entry.levelSizes = model->levelSizes;
            entry.bounds = contract::renderer::computeBounds(model->mesh);
            entry.skeleton = skeletonKey(model->skeleton);
            entry.model = std::move(model);
            entry.state = MeshState::kWaitingTextures;
        } catch (const std::exception& error) {
            fail(entry, error.what());
        }
    }
}

/// @return Whether every texture of @p level is done loading (loaded or failed).
bool texturesSettled(const MeshAssets::Level& level, const graphics::TextureAssets& textures) {
    const auto settled = [&textures](const std::optional<core::asset::AssetId>& texture) {
        const graphics::TextureAssets::Entry* known = texture ? textures.get(*texture) : nullptr;
        return known == nullptr || known->state != graphics::AssetState::kQueued;
    };
    return std::ranges::all_of(level.partTextures, settled) &&
           std::ranges::all_of(level.partMapTextures,
                               [&settled](const auto& maps) { return std::ranges::all_of(maps, settled); });
}

/// @return The mesh of @p read, created by @p renderer with the textures of @p level.
contract::renderer::StaticMeshId createLevel(contract::renderer::IRenderer& renderer, const model::ModelLevel& read,
                                             const MeshAssets::Level& level, const graphics::TextureAssets& textures) {
    contract::renderer::StaticMeshDesc desc = read.mesh;
    const auto created = [&textures](const std::optional<core::asset::AssetId>& texture) {
        return texture ? textures.getTexture(*texture).value_or(contract::renderer::TextureId{})
                       : contract::renderer::TextureId{};
    };
    for (std::size_t part = 0; part < desc.parts.size(); ++part) {
        contract::renderer::StaticMeshPart& made = desc.parts.at(part);
        if (part < level.partTextures.size()) {
            made.texture = created(level.partTextures.at(part));
        }
        if (part < level.partMapTextures.size()) {
            const auto& maps = level.partMapTextures.at(part);
            made.metallicRoughnessTexture =
                created(maps.at(static_cast<std::size_t>(model::PartMap::kMetallicRoughness)));
            made.normalTexture = created(maps.at(static_cast<std::size_t>(model::PartMap::kNormal)));
            made.occlusionTexture = created(maps.at(static_cast<std::size_t>(model::PartMap::kOcclusion)));
            made.emissiveTexture = created(maps.at(static_cast<std::size_t>(model::PartMap::kEmissive)));
        }
    }
    return renderer.createStaticMesh(desc);
}

/// @brief Creates the meshes whose textures are settled.
void uploadMeshes(contract::renderer::IRenderer& renderer, MeshAssets& meshes,
                  const graphics::TextureAssets& textures) {
    for (const core::asset::AssetId id : meshes.getIds()) {
        MeshAssets::Entry& entry = *meshes.getMut(id);
        if (entry.state != MeshState::kWaitingTextures || !texturesSettled(entry, textures) ||
            !std::ranges::all_of(entry.levels, [&textures](const MeshAssets::Level& level) {
                return texturesSettled(level, textures);
            })) {
            continue;
        }
        if (!renderer.supports3D()) {
            fail(entry, std::format("Mesh '{}': this renderer does not draw 3D", entry.path));
            continue;
        }
        try {
            entry.mesh = createLevel(renderer, *entry.model, entry, textures);
            for (std::size_t level = 0; level < entry.levels.size(); ++level) {
                entry.levels.at(level).mesh =
                    createLevel(renderer, entry.model->levels.at(level), entry.levels.at(level), textures);
            }
            entry.state = MeshState::kLoaded;
            entry.model.reset();
        } catch (const std::exception& error) {
            fail(entry, std::format("Mesh '{}': {}", entry.path, error.what()));
        }
    }
}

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

/// @brief What drawMeshes() reuses from one model to the next, so a frame allocates nothing once it is big enough.
struct PassScratch {
    std::vector<core::asset::AssetId> assets;             ///< Per part: the material of the pass drawn.
    std::vector<contract::renderer::MaterialId> created;  ///< Per part: what the renderer created it as.
};

/// @brief Draws the passes of @p model after its first: each part's material's next pass, then theirs,
/// kMaxMaterialPasses materials at most per part (a longer chain loops, which is warned about once).
void drawNextPasses(contract::renderer::IRenderer& renderer, contract::renderer::StaticMeshDraw draw,
                    PassScratch& scratch, MeshAssets& meshes, const shader::MaterialAssets& materials,
                    const shader::ShaderHandles& handles, const shader::ShaderAssets& shaders) {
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
        renderer.drawStaticMesh(draw);
    }
}

/// @brief What drawModel() reads besides the model: the assets and the renderer's materials.
struct ModelContext {
    MeshAssets* meshes;
    const shader::MaterialAssets* materials;
    const shader::ShaderHandles* handles;
    const shader::ShaderAssets* shaders;
};

/// @return The material @p model gives part @p part of @p level, a level of the model whose parts are @p first: that of
/// the first part with its name, or of the same number when no part has it. None: MeshRenderer::material.
core::asset::AssetId ownMaterialOf(const MeshRenderer& model, const MeshAssets::Level& first,
                                   const MeshAssets::Level& level, std::size_t part) {
    if (model.materials.empty()) {
        return {};
    }
    std::size_t place = part;
    if (&level != &first && !level.partNames.at(part).empty()) {
        const auto found = std::ranges::find(first.partNames, level.partNames.at(part));
        if (found != first.partNames.end()) {
            place = static_cast<std::size_t>(std::distance(first.partNames.begin(), found));
        }
    }
    return place < model.materials.size() ? model.materials.at(place) : core::asset::AssetId{};
}

/// @brief What to draw a model as, this frame.
struct LevelDrawn {
    const MeshAssets::Level* first;  ///< Its most detailed level, whose parts MeshRenderer::materials counts.
    const MeshAssets::Level* level;  ///< The one to draw.
};

/// @return The @p number-th lower level (1 for the first) of @p entry, or of @p levels if it lists some; null for one
/// that is not loaded, or is not moved by the same bones.
const MeshAssets::Level* lowerLevelOf(const MeshAssets::Entry& entry, const MeshLevels* levels, std::size_t number,
                                      MeshAssets& meshes) {
    if (levels == nullptr || levels->meshes.empty()) {
        return &entry.levels.at(number - 1);
    }
    const core::asset::AssetId id = levels->meshes.at(number - 1);
    const MeshAssets::Entry* listed = meshes.get(id);
    if (listed == nullptr || listed->state != MeshState::kLoaded) {
        return nullptr;
    }
    if (listed->skeleton != entry.skeleton) {
        if (meshes.firstWarningFor(id)) {
            std::cerr << std::format(
                "[Mesh] '{}' is not drawn as a level of '{}': the two do not have the same bones.\n", listed->path,
                entry.path);
        }
        return nullptr;
    }
    return listed;
}

/// @return What to draw the model of @p entry as at @p world, seen from @p view: the level its size in the view asks
/// for (chooseLevel()), kept in @p last and @p now, or the nearest more detailed one that is ready. None: too small to
/// be drawn.
std::optional<LevelDrawn> levelOf(ecs::Entity entity, const MeshAssets::Entry& entry, const MeshLevels* levels,
                                  const glm::mat4& world, const std::optional<contract::renderer::View3D>& view,
                                  const DrawnLevels& last, DrawnLevels& now, MeshAssets& meshes) {
    const std::size_t lower =
        levels != nullptr && !levels->meshes.empty() ? levels->meshes.size() : entry.levels.size();
    const std::span<const float> sizes = levels != nullptr && !(levels->sizes.empty() && levels->meshes.empty())
                                             ? std::span{levels->sizes}
                                             : std::span{entry.levelSizes};
    LevelDrawn drawn{.first = &entry, .level = &entry};
    if (!view || (lower == 0 && sizes.empty())) {
        return drawn;
    }
    const glm::vec3 center{world * glm::vec4{(entry.bounds.min + entry.bounds.max) * 0.5F, 1.0F}};
    const glm::vec3 sides = entry.bounds.max - entry.bounds.min;
    const float scale =
        std::max({glm::length(glm::vec3{glm::column(world, 0)}), glm::length(glm::vec3{glm::column(world, 1)}),
                  glm::length(glm::vec3{glm::column(world, 2)})});
    const auto before = last.levels.find(entity);
    std::size_t level = chooseLevel(sizeInView(*view, center, std::max({sides.x, sides.y, sides.z}) * scale), sizes,
                                    lower, before == last.levels.end() ? 0 : before->second);
    if (level > 0) {
        now.levels.emplace(entity, level);
    }
    if (level > lower) {
        return std::nullopt;
    }
    for (; level > 0; --level) {
        if (const MeshAssets::Level* found = lowerLevelOf(entry, levels, level, meshes)) {
            drawn.level = found;
            break;
        }
    }
    return drawn;
}

/// @brief Draws @p model, as @p drawn, at @p world: each part with its material (MeshRenderer::materials, or else
/// MeshRenderer::material) and @p instance's values (or else its first material's defaults), in the pose of @p joints
/// (none: as uploaded), then the next passes.
void drawModel(contract::renderer::IRenderer& renderer, const LevelDrawn& drawn, const glm::mat4& world,
               const MeshRenderer& model, const shader::MaterialInstance* instance, std::span<const glm::mat4> joints,
               PassScratch& scratch, const ModelContext& context) {
    contract::renderer::StaticMeshDraw draw{.mesh = drawn.level->mesh,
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
    const std::size_t parts = drawn.level->partNames.size();
    scratch.assets.assign(parts, model.material);
    scratch.created.clear();
    for (std::size_t part = 0; part < parts; ++part) {
        const core::asset::AssetId own = ownMaterialOf(model, *drawn.first, *drawn.level, part);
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
    renderer.drawStaticMesh(draw);
    drawNextPasses(renderer, draw, scratch, *context.meshes, *context.materials, *context.handles, *context.shaders);
}

/// @brief Render: creates the meshes whose textures are ready, then draws each MeshRenderer whose mesh is loaded, at
/// its GlobalTransform3D, at the level of detail its size in the view asks for (levelOf()), in the pose of its
/// AnimatorPose if it has one (drawModel()). One system, placed among the GraphicsPlugin's own, so no other plugin's
/// use of the backend needs an order with it.
void drawMeshes(
    ecs::NonSendMut<graphics::Backend> backend, ecs::ResMut<MeshAssets> meshes,
    ecs::Res<graphics::TextureAssets> textures, ecs::Res<shader::ShaderHandles> handles,
    ecs::Res<shader::ShaderAssets> shaders, ecs::Res<shader::MaterialAssets> materials,
    ecs::ResMut<DrawnLevels> drawnLevels,
    ecs::Query<const transform::GlobalTransform3D, const MeshRenderer, ecs::Optional<const shader::MaterialInstance>,
               ecs::Optional<const animation::AnimatorPose>, ecs::Optional<const MeshLevels>, ecs::Enabled>
        renderers) {
    contract::renderer::IRenderer* renderer = rendererOf(*backend);
    if (renderer == nullptr) {
        return;
    }
    uploadMeshes(*renderer, *meshes, *textures);
    if (!renderer->supports3D()) {
        return;
    }
    PassScratch scratch;
    const ModelContext context{
        .meshes = &*meshes, .materials = &*materials, .handles = &*handles, .shaders = &*shaders};
    DrawnLevels now;
    for (auto [entity, global, model, instance, pose, levels] : renderers) {
        const MeshAssets::Entry* entry = meshes->get(model.mesh);
        if (entry == nullptr || entry->state != MeshState::kLoaded) {
            continue;
        }
        const glm::mat4 world = transform::toMatrix(global);
        if (const std::optional<LevelDrawn> drawn =
                levelOf(entity, *entry, levels, world, backend->view3D, *drawnLevels, now, *meshes)) {
            const std::span<const glm::mat4> joints =
                pose != nullptr ? std::span<const glm::mat4>{pose->joints} : std::span<const glm::mat4>{};
            drawModel(*renderer, *drawn, world, model, instance, joints, scratch, context);
        }
    }
    *drawnLevels = std::move(now);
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
    addAssetLoader(resources, {".gltf", ".glb", ".fbx", ".obj"}, [&resources](const std::filesystem::path& path) {
        static_cast<void>(resources.requireMut<MeshAssets>()->load(path));
    });
    static_cast<void>(app.getWorld().getComponents().registerType<MeshRenderer>());
    static_cast<void>(app.getWorld().getComponents().registerType<MeshLevels>());
    resources.insertIfAbsent<DrawnLevels>();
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
