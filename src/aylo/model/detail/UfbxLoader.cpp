/*
** EPITECH PROJECT, 2026
** aylo
** File description:
** UfbxLoader
*/

// The only file that sees ufbx: nothing of it leaves the plugin.
#include "UfbxLoader.hpp"

#include <ufbx.h>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <exception>
#include <filesystem>
#include <format>
#include <glm/ext/matrix_float4x4.hpp>
#include <glm/ext/vector_float2.hpp>
#include <glm/ext/vector_float3.hpp>
#include <glm/ext/vector_float4.hpp>
#include <glm/matrix.hpp>
#include <iterator>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <unordered_map>
#include <utility>
#include <vector>

#include "SkeletonLayout.hpp"
#include "Tangents.hpp"
#include "aylo/contract/renderer/drawing/StaticMesh.hpp"
#include "aylo/model/Clip.hpp"
#include "aylo/model/Model.hpp"
#include "aylo/model/Skeleton.hpp"
#include "core/asset/exceptions/AssetExceptions.hpp"
#include "core/vfs/FileSource.hpp"

// ufbx gives its vectors, material values and strings as unions of their views (`x`/`v[0]`...), the documented way to
// read them.
// NOLINTBEGIN(cppcoreguidelines-pro-type-union-access)
namespace aylo::model::detail {
namespace {

/// @return @p text as a string view.
std::string_view viewOf(ufbx_string text) noexcept { return {text.data, text.length}; }

/// @return @p vector in single precision (ufbx works in double).
glm::vec3 toGlm(ufbx_vec3 vector) noexcept {
    return {static_cast<float>(vector.x), static_cast<float>(vector.y), static_cast<float>(vector.z)};
}

/// @brief What the file callback of ufbx reads through: the game's files.
struct ReadContext {
    const core::vfs::FileSource* source = nullptr;  ///< The game's folder or pack.
};

/// @brief ufbx's file open, for the files a model names (an OBJ's `.mtl`): read through the game's files, by their path
/// from the assets folder. Never throws: ufbx is C.
bool openFile(void* user, ufbx_stream* stream, const char* path, std::size_t length, const ufbx_open_file_info* info) {
    const auto* context = static_cast<const ReadContext*>(user);
    try {
        const std::string bytes = context->source->read(
            std::filesystem::path{std::string_view{path, length}}.lexically_normal().generic_string());
        // Copied by ufbx (no_copy unset), so the bytes may go when this returns.
        const ufbx_open_memory_opts options{};
        return ufbx_open_memory_ctx(stream, info->context, bytes.data(), bytes.size(), &options, nullptr);
    } catch (const std::exception&) {
        return false;
    }
}

/// @brief Frees a ufbx scene.
struct SceneDeleter {
    void operator()(ufbx_scene* scene) const noexcept { ufbx_free_scene(scene); }
};

/// @brief Frees a baked animation.
struct BakeDeleter {
    void operator()(ufbx_baked_anim* baked) const noexcept { ufbx_free_baked_anim(baked); }
};

/// @return @p matrix (ufbx's 3x4, in double) as a glm matrix.
glm::mat4 toGlm(const ufbx_matrix& matrix) noexcept {
    return glm::mat4{glm::vec4{toGlm(matrix.cols[0]), 0.0F}, glm::vec4{toGlm(matrix.cols[1]), 0.0F},
                     glm::vec4{toGlm(matrix.cols[2]), 0.0F}, glm::vec4{toGlm(matrix.cols[3]), 1.0F}};
}

/// @brief The animations of a scene, baked into keys: one per animation stack, with its name.
struct BakedStacks {
    std::vector<std::string> names;                                    ///< Each stack's name.
    std::vector<std::unique_ptr<ufbx_baked_anim, BakeDeleter>> anims;  ///< Each stack's keys.
};

/// @return Every animation stack of @p scene, baked; a stack that cannot be is left out.
BakedStacks bakeStacks(const ufbx_scene& scene) {
    BakedStacks baked;
    for (const ufbx_anim_stack* stack : std::span{scene.anim_stacks.data, scene.anim_stacks.count}) {
        ufbx_error error{};
        std::unique_ptr<ufbx_baked_anim, BakeDeleter> anim{ufbx_bake_anim(&scene, stack->anim, nullptr, &error)};
        if (anim != nullptr) {
            baked.names.emplace_back(viewOf(stack->name));
            baked.anims.push_back(std::move(anim));
        }
    }
    return baked;
}

/// @brief The nodes of a scene below its root, a parent before its children, as the skeleton's layout sees them.
struct SceneNodes {
    std::vector<const ufbx_node*> order;                      ///< The nodes, a parent first.
    std::vector<SourceNode> source;                           ///< The same nodes, for layOutSkeleton().
    std::unordered_map<const ufbx_node*, std::size_t> index;  ///< Each node's place in `order`.
};

/// @return The nodes of @p scene below its root, those that move marked: a bone of a skin, or a node one of @p baked
/// changes.
SceneNodes collectNodes(const ufbx_scene& scene, const BakedStacks& baked) {
    std::unordered_map<const ufbx_node*, bool> moving;
    for (const ufbx_skin_deformer* skin : std::span{scene.skin_deformers.data, scene.skin_deformers.count}) {
        for (const ufbx_skin_cluster* cluster : std::span{skin->clusters.data, skin->clusters.count}) {
            if (cluster->bone_node != nullptr) {
                moving[cluster->bone_node] = true;
            }
        }
    }
    for (const auto& anim : baked.anims) {
        for (const ufbx_baked_node& node : std::span{anim->nodes.data, anim->nodes.count}) {
            if (node.typed_id < scene.nodes.count &&
                (!node.constant_translation || !node.constant_rotation || !node.constant_scale)) {
                moving[scene.nodes.data[node.typed_id]] = true;  // NOLINT(*-pointer-arithmetic)
            }
        }
    }
    SceneNodes nodes;
    std::vector<std::pair<const ufbx_node*, std::int32_t>> pending;
    if (scene.root_node != nullptr) {
        for (const ufbx_node* child : std::span{scene.root_node->children.data, scene.root_node->children.count}) {
            pending.emplace_back(child, kNoParent);
        }
    }
    for (std::size_t next = 0; next < pending.size(); ++next) {
        const auto [node, parent] = pending.at(next);
        if (nodes.index.contains(node)) {
            continue;
        }
        const ufbx_transform& local = node->local_transform;
        nodes.source.push_back(SourceNode{
            .name = std::string{viewOf(node->name)},
            .parent = parent,
            .translation = toGlm(local.translation),
            .rotation = glm::quat{static_cast<float>(local.rotation.w), static_cast<float>(local.rotation.x),
                                  static_cast<float>(local.rotation.y), static_cast<float>(local.rotation.z)},
            .scale = toGlm(local.scale),
            .world = toGlm(node->node_to_world),
            .moves = moving.contains(node),
            .mesh = node->mesh != nullptr});
        nodes.index.emplace(node, nodes.order.size());
        nodes.order.push_back(node);
        const auto self = static_cast<std::int32_t>(nodes.order.size() - 1);
        for (const ufbx_node* child : std::span{node->children.data, node->children.count}) {
            pending.emplace_back(child, self);
        }
    }
    return nodes;
}

/// @return The skeleton of @p nodes, the bones of each skin taking their cluster's bind matrix, turned to apply to the
/// vertices as Model keeps them (placed by their node's geometry-to-world transform).
SkeletonLayout layOutFbxSkeleton(const SceneNodes& nodes, std::string_view path) {
    SkeletonLayout layout = layOutSkeleton(nodes.source, path);
    std::vector<bool> bound(layout.skeleton.bones.size(), false);
    for (const ufbx_node* user : nodes.order) {
        if (user->mesh == nullptr || user->mesh->skin_deformers.count == 0) {
            continue;
        }
        const glm::mat4 unplace = glm::inverse(toGlm(user->geometry_to_world));
        const ufbx_skin_deformer& skin = *user->mesh->skin_deformers.data[0];  // NOLINT(*-pointer-arithmetic)
        for (const ufbx_skin_cluster* cluster : std::span{skin.clusters.data, skin.clusters.count}) {
            const auto found = nodes.index.find(cluster->bone_node);
            const std::optional<std::uint32_t> bone =
                found == nodes.index.end() ? std::nullopt : layout.boneOf(found->second);
            if (!bone || bound.at(*bone)) {
                continue;
            }
            layout.skeleton.bones.at(*bone).inverseBind = toGlm(cluster->geometry_to_bone) * unplace;
            bound.at(*bone) = true;
        }
    }
    return layout;
}

/// @return The keys of @p keys as a linear track of @p target moving @p bone, its times from @p begin.
Track vectorTrack(const ufbx_baked_vec3_list& keys, std::uint32_t bone, TrackTarget target, double begin) {
    Track track{.bone = bone, .target = target, .interpolation = Interpolation::kLinear};
    for (const ufbx_baked_vec3& key : std::span{keys.data, keys.count}) {
        track.times.push_back(static_cast<float>(key.time - begin));
        track.values.emplace_back(toGlm(key.value), 0.0F);
    }
    return track;
}

/// @return The rotation keys of @p node as a linear track moving @p bone, its times from @p begin.
Track rotationTrack(const ufbx_baked_node& node, std::uint32_t bone, double begin) {
    Track track{.bone = bone, .target = TrackTarget::kRotation, .interpolation = Interpolation::kLinear};
    for (const ufbx_baked_quat& key : std::span{node.rotation_keys.data, node.rotation_keys.count}) {
        track.times.push_back(static_cast<float>(key.time - begin));
        track.values.emplace_back(static_cast<float>(key.value.x), static_cast<float>(key.value.y),
                                  static_cast<float>(key.value.z), static_cast<float>(key.value.w));
    }
    return track;
}

/// @return The clips of @p baked, their tracks naming the bones of @p layout; times start at the playback start.
std::vector<Clip> readClips(const ufbx_scene& scene, const BakedStacks& baked, const SceneNodes& nodes,
                            const SkeletonLayout& layout) {
    std::vector<Clip> clips;
    for (std::size_t stack = 0; stack < baked.anims.size(); ++stack) {
        const ufbx_baked_anim& anim = *baked.anims.at(stack);
        const std::string& name = baked.names.at(stack);
        Clip clip{.name = name.empty() ? std::format("animation{}", clips.size()) : name,
                  .duration = static_cast<float>(anim.playback_duration)};
        const double begin = anim.playback_time_begin;
        for (const ufbx_baked_node& node : std::span{anim.nodes.data, anim.nodes.count}) {
            if (node.typed_id >= scene.nodes.count) {
                continue;
            }
            const auto found = nodes.index.find(scene.nodes.data[node.typed_id]);  // NOLINT(*-pointer-arithmetic)
            const std::optional<std::uint32_t> bone =
                found == nodes.index.end() ? std::nullopt : layout.boneOf(found->second);
            if (!bone) {
                continue;
            }
            std::array<Track, 3> tracks{vectorTrack(node.translation_keys, *bone, TrackTarget::kTranslation, begin),
                                        vectorTrack(node.scale_keys, *bone, TrackTarget::kScale, begin),
                                        rotationTrack(node, *bone, begin)};
            for (Track& track : tracks) {
                if (!track.times.empty()) {
                    clip.tracks.push_back(std::move(track));
                }
            }
        }
        for (const Track& track : clip.tracks) {
            clip.duration = std::max(clip.duration, track.times.back());
        }
        clips.push_back(std::move(clip));
    }
    return clips;
}

/// @brief Builds a Model from a loaded scene.
class ModelBuilder {
  public:
    ModelBuilder(std::string_view path, const SceneNodes& nodes)
        : _path{path}, _nodes{&nodes}, _layout{layOutFbxSkeleton(nodes, path)} {}

    /// @brief Adds @p node's mesh, if it has one, placed by its geometry-to-world transform.
    /// @throws core::asset::exceptions::AssetLoadException If ufbx cannot index its vertices.
    void addNode(const ufbx_node& node) {
        if (node.mesh == nullptr) {
            return;
        }
        const ufbx_mesh& mesh = *node.mesh;
        const ufbx_matrix normals = ufbx_matrix_for_normals(&node.geometry_to_world);
        std::vector<std::uint32_t> corners(mesh.max_face_triangles * 3);
        for (const ufbx_mesh_part& part : std::span{mesh.material_parts.data, mesh.material_parts.count}) {
            // The node's materials, as an instance may have its own: the same indices as the mesh's.
            const ufbx_material* material =
                part.index < node.materials.count ? node.materials.data[part.index] : nullptr;  // NOLINT
            addPart(node, part, normals, material, corners);
        }
    }

    /// @return The model built.
    /// @throws core::asset::exceptions::AssetLoadException If it has no triangle.
    Model take() {
        if (_model.mesh.indices.empty()) {
            throw core::asset::exceptions::AssetLoadException{
                std::format("Mesh '{}': it has no triangles to draw", _path)};
        }
        // Tangents are only for normal maps: MikkTSpace makes them for a model that has one (FBX files are baked so).
        const bool normalMaps = std::ranges::any_of(_model.partMaps, [](const auto& maps) {
            return maps.at(static_cast<std::size_t>(PartMap::kNormal)).has_value();
        });
        if (normalMaps) {
            generateMissingTangents(_model.mesh, std::vector<bool>(_model.mesh.vertices.size(), false));
        }
        if (!_layout.skeleton.bones.empty()) {
            _model.skeleton = std::move(_layout.skeleton);
        }
        return std::move(_model);
    }

  private:
    /// @return The vertex of @p mesh's corner @p index, placed by @p world (its normal by @p normals). Its UV is turned
    /// to start from the texture's top-left corner, as the contract's: FBX and OBJ start from the bottom-left.
    static contract::renderer::StaticMeshVertex vertexOf(const ufbx_mesh& mesh, std::size_t index,
                                                         const ufbx_matrix& world, const ufbx_matrix& normals) {
        contract::renderer::StaticMeshVertex vertex;
        vertex.position = toGlm(ufbx_transform_position(&world, ufbx_get_vertex_vec3(&mesh.vertex_position, index)));
        if (mesh.vertex_normal.exists) {
            vertex.normal = toGlm(ufbx_vec3_normalize(
                ufbx_transform_direction(&normals, ufbx_get_vertex_vec3(&mesh.vertex_normal, index))));
        }
        if (mesh.vertex_uv.exists) {
            const ufbx_vec2 uv = ufbx_get_vertex_vec2(&mesh.vertex_uv, index);
            vertex.uv = glm::vec2{static_cast<float>(uv.x), static_cast<float>(1.0 - uv.y)};
        }
        return vertex;
    }

    /// @brief Adds the faces of @p part, cut into triangles, their vertices shared where they are equal, as one part of
    /// the model with @p material.
    /// @throws core::asset::exceptions::AssetLoadException If ufbx cannot index the vertices.
    void addPart(const ufbx_node& node, const ufbx_mesh_part& part, const ufbx_matrix& normals,
                 const ufbx_material* material, std::vector<std::uint32_t>& corners) {
        const ufbx_mesh& mesh = *node.mesh;
        const ufbx_matrix& world = node.geometry_to_world;
        const bool skinned = !_layout.skeleton.bones.empty();
        if (part.num_triangles == 0) {
            return;
        }
        std::vector<contract::renderer::StaticMeshVertex> vertices;
        vertices.reserve(part.num_triangles * 3);
        std::vector<Influences> influences;
        for (const std::uint32_t face : std::span{part.face_indices.data, part.face_indices.count}) {
            const std::uint32_t triangles =
                ufbx_triangulate_face(corners.data(), corners.size(), &mesh, mesh.faces.data[face]);  // NOLINT
            for (std::size_t corner = 0; corner < static_cast<std::size_t>(triangles) * 3; ++corner) {
                vertices.push_back(vertexOf(mesh, corners.at(corner), world, normals));
                if (skinned) {
                    influences.push_back(influencesOf(node, corners.at(corner)));
                }
            }
        }
        // ufbx_generate_indices() compares the vertices byte by byte: StaticMeshVertex has no padding (32 bytes).
        static_assert(sizeof(contract::renderer::StaticMeshVertex) == 32);
        std::vector<std::uint32_t> indices(vertices.size());
        // A corner's bones are compared too: two corners equal but for their bones stay two vertices.
        static_assert(sizeof(Influences) == 24);
        const std::array<ufbx_vertex_stream, 2> streams{
            ufbx_vertex_stream{
                .data = vertices.data(), .vertex_count = vertices.size(), .vertex_size = sizeof(vertices.front())},
            ufbx_vertex_stream{
                .data = influences.data(), .vertex_count = influences.size(), .vertex_size = sizeof(Influences)}};
        ufbx_error error{};
        const std::size_t count =
            ufbx_generate_indices(streams.data(), skinned ? 2 : 1, indices.data(), indices.size(), nullptr, &error);
        if (error.type != UFBX_ERROR_NONE) {
            throw core::asset::exceptions::AssetLoadException{
                std::format("Mesh '{}': {}", _path, viewOf(error.description))};
        }
        vertices.resize(count);
        influences.resize(skinned ? count : 0);
        for (const Influences& made : influences) {
            _model.mesh.joints.push_back(made.bones);
            _model.mesh.weights.push_back(made.weights);
        }

        const auto base = static_cast<std::uint32_t>(_model.mesh.vertices.size());
        const auto offset = static_cast<std::uint32_t>(_model.mesh.indices.size());
        _model.mesh.vertices.insert(_model.mesh.vertices.end(), vertices.begin(), vertices.end());
        for (const std::uint32_t index : indices) {
            _model.mesh.indices.push_back(base + index);
        }
        contract::renderer::StaticMeshPart made{.indexOffset = offset,
                                                .indexCount = static_cast<std::uint32_t>(indices.size())};
        const std::optional<std::size_t> image = applyMaterial(material, made);
        _model.mesh.parts.push_back(made);
        _model.partImages.push_back(image);
        _model.partMaps.push_back(mapsOf(material, made));
        _model.partNames.emplace_back(material != nullptr ? viewOf(material->name) : std::string_view{});
    }

    /// @brief Gives @p part the base colour and texture of @p material, if it has them; @return its image.
    std::optional<std::size_t> applyMaterial(const ufbx_material* material, contract::renderer::StaticMeshPart& part) {
        if (material == nullptr) {
            return std::nullopt;
        }
        // ufbx maps every shading model (FBX Phong and Lambert, OBJ's Kd) to these PBR values.
        const ufbx_material_map& color = material->pbr.base_color;
        const ufbx_material_map& factor = material->pbr.base_factor;
        const ufbx_material_map& opacity = material->pbr.opacity;
        if (color.has_value) {
            const auto scale = static_cast<float>(factor.has_value ? factor.value_real : 1.0);
            part.baseColor = {static_cast<float>(color.value_vec4.x) * scale,
                              static_cast<float>(color.value_vec4.y) * scale,
                              static_cast<float>(color.value_vec4.z) * scale,
                              static_cast<float>(opacity.has_value ? opacity.value_real : 1.0)};
        }
        const ufbx_texture* texture = color.texture;
        if (texture == nullptr || !color.texture_enabled) {
            return std::nullopt;
        }
        // A layered or procedural texture: the first image it is made of.
        if (texture->type != UFBX_TEXTURE_FILE) {
            if (texture->file_textures.count == 0) {
                return std::nullopt;
            }
            texture = texture->file_textures.data[0];  // NOLINT(*-pointer-arithmetic)
        }
        return imageOf(*texture);
    }

    /// @return The image of @p map, if it has a texture made of one.
    std::optional<std::size_t> imageOfMap(const ufbx_material_map& map) {
        const ufbx_texture* texture = map.texture;
        if (texture == nullptr || !map.texture_enabled) {
            return std::nullopt;
        }
        if (texture->type != UFBX_TEXTURE_FILE) {
            if (texture->file_textures.count == 0) {
                return std::nullopt;
            }
            texture = texture->file_textures.data[0];  // NOLINT(*-pointer-arithmetic)
        }
        return imageOf(*texture);
    }

    /// @brief Gives @p part @p material's PBR values besides its base colour (ufbx maps every shading model to them):
    /// metalness, roughness, emission, its sides and its opacity.
    /// @return The images of its maps.
    std::array<std::optional<std::size_t>, kPartMapCount> mapsOf(const ufbx_material* material,
                                                                 contract::renderer::StaticMeshPart& part) {
        std::array<std::optional<std::size_t>, kPartMapCount> maps{};
        if (material == nullptr) {
            return maps;
        }
        const ufbx_material_pbr_maps& pbr = material->pbr;
        part.metallic = pbr.metalness.has_value ? static_cast<float>(pbr.metalness.value_real) : 0.0F;
        part.roughness = pbr.roughness.has_value ? static_cast<float>(pbr.roughness.value_real) : 0.5F;
        if (pbr.emission_color.has_value) {
            const auto strength =
                static_cast<float>(pbr.emission_factor.has_value ? pbr.emission_factor.value_real : 1.0);
            part.emissive = glm::vec3{static_cast<float>(pbr.emission_color.value_vec4.x),
                                      static_cast<float>(pbr.emission_color.value_vec4.y),
                                      static_cast<float>(pbr.emission_color.value_vec4.z)} *
                            strength;
        }
        part.doubleSided = !material->features.double_sided.enabled ? part.doubleSided : true;
        if (part.baseColor.w < 1.0F) {
            part.alphaMode = contract::renderer::AlphaMode::kBlend;
        }
        // The roughness and the metalness of an FBX are two images: only a glTF-style packed one is read.
        maps.at(static_cast<std::size_t>(PartMap::kNormal)) = imageOfMap(pbr.normal_map);
        maps.at(static_cast<std::size_t>(PartMap::kOcclusion)) = imageOfMap(pbr.ambient_occlusion);
        maps.at(static_cast<std::size_t>(PartMap::kEmissive)) = imageOfMap(pbr.emission_color);
        return maps;
    }

    /// @return The index of @p texture's image in the model's images, added the first time; none if it names no file.
    std::optional<std::size_t> imageOf(const ufbx_texture& texture) {
        if (const auto known = _images.find(&texture); known != _images.end()) {
            return known->second;
        }
        ModelImage made;
        if (texture.content.size > 0) {
            const std::span<const std::byte> bytes{static_cast<const std::byte*>(texture.content.data),
                                                   texture.content.size};
            made.encoded.assign(bytes.begin(), bytes.end());
        } else {
            // Relative to the model's folder, as the file names it; an absolute path from the machine that exported it
            // is useless here, so then its name alone, next to the model.
            std::string name{viewOf(texture.relative_filename)};
            if (name.empty() || std::filesystem::path{name}.is_absolute()) {
                name = std::filesystem::path{std::string{viewOf(texture.filename)}}.filename().string();
            }
            std::ranges::replace(name, '\\', '/');
            if (name.empty()) {
                return std::nullopt;
            }
            made.path = (std::filesystem::path{_path}.parent_path() / name).lexically_normal().generic_string();
        }
        _model.images.push_back(std::move(made));
        _images.emplace(&texture, _model.images.size() - 1);
        return _model.images.size() - 1;
    }

    /// @return The bones of corner @p corner of @p node's mesh: its skin's clusters, or else @p node's bone, or else
    /// the static bone.
    Influences influencesOf(const ufbx_node& node, std::uint32_t corner) {
        if (auto skinned = skinInfluencesOf(*node.mesh, corner)) {
            return *skinned;
        }
        const auto known = _nodes->index.find(&node);
        const std::optional<std::uint32_t> own =
            known == _nodes->index.end() ? std::nullopt : _layout.boneOf(known->second);
        const std::uint32_t bone = own ? *own : _layout.staticBoneOf();
        return Influences{.bones = glm::u16vec4{static_cast<std::uint16_t>(bone), 0, 0, 0},
                          .weights = glm::vec4{1.0F, 0.0F, 0.0F, 0.0F}};
    }

    /// @return The bones the first skin of @p mesh gives corner @p corner; nothing without a skin, or a weight.
    [[nodiscard]] std::optional<Influences> skinInfluencesOf(const ufbx_mesh& mesh, std::uint32_t corner) const {
        if (mesh.skin_deformers.count == 0 || corner >= mesh.vertex_indices.count) {
            return std::nullopt;
        }
        const ufbx_skin_deformer& skin = *mesh.skin_deformers.data[0];  // NOLINT(*-pointer-arithmetic)
        const std::uint32_t vertex = mesh.vertex_indices.data[corner];  // NOLINT(*-pointer-arithmetic)
        if (vertex >= skin.vertices.count) {
            return std::nullopt;
        }
        const ufbx_skin_vertex& weights = skin.vertices.data[vertex];  // NOLINT(*-pointer-arithmetic)
        const std::size_t end =
            std::min<std::size_t>(std::size_t{weights.weight_begin} + weights.num_weights, skin.weights.count);
        std::vector<std::pair<std::uint32_t, float>> found;
        for (std::size_t slot = weights.weight_begin; slot < end; ++slot) {
            const ufbx_skin_weight& weight = skin.weights.data[slot];  // NOLINT(*-pointer-arithmetic)
            if (weight.cluster_index >= skin.clusters.count) {
                continue;
            }
            // NOLINTNEXTLINE(*-pointer-arithmetic): an index checked against the count
            const auto known = _nodes->index.find(skin.clusters.data[weight.cluster_index]->bone_node);
            const std::optional<std::uint32_t> bone =
                known == _nodes->index.end() ? std::nullopt : _layout.boneOf(known->second);
            if (bone) {
                found.emplace_back(*bone, static_cast<float>(weight.weight));
            }
        }
        return strongestInfluences(std::move(found));
    }

    std::string _path;                                             ///< For the messages, and to find the images.
    Model _model;                                                  ///< What is built.
    std::unordered_map<const ufbx_texture*, std::size_t> _images;  ///< Images already added, by their index.
    const SceneNodes* _nodes;                                      ///< The scene's nodes, a parent first.
    SkeletonLayout _layout;                                        ///< The skeleton, and the bone of each node.
};

}  // namespace

namespace {

/// @return The scene of the file at @p path, with its animations, in metres and Y up.
/// @throws core::asset::exceptions::AssetLoadException If it cannot be read, naming what was asked for (@p kind:
/// "Mesh", "Animations"), the file and why.
std::unique_ptr<ufbx_scene, SceneDeleter> loadScene(std::string_view path, const core::vfs::FileSource& source,
                                                    std::string_view kind) {
    std::string bytes;
    try {
        bytes = source.read(path);
    } catch (const core::asset::exceptions::AssetLoadException& error) {
        throw core::asset::exceptions::AssetLoadException{std::format("{} '{}': {}", kind, path, error.what())};
    }
    ReadContext context{.source = &source};
    ufbx_load_opts options{};
    // The path names the format when the bytes do not (an OBJ), and where the files it names are.
    options.filename = {.data = path.data(), .length = path.size()};
    options.path_separator = '/';
    options.open_file_cb.fn = &openFile;
    options.open_file_cb.user = &context;
    // An OBJ's .mtl, read only through the game's files; a model whose .mtl is missing still loads, without colours.
    options.load_external_files = true;
    options.ignore_missing_external_files = true;
    options.generate_missing_normals = true;
    options.target_axes = ufbx_axes_right_handed_y_up;
    options.target_unit_meters = 1.0;
    options.space_conversion = UFBX_SPACE_CONVERSION_MODIFY_GEOMETRY;
    // A deep node tree is a broken or hostile file, never a model.
    options.node_depth_limit = 256;

    ufbx_error error{};
    std::unique_ptr<ufbx_scene, SceneDeleter> scene{ufbx_load_memory(bytes.data(), bytes.size(), &options, &error)};
    if (scene == nullptr) {
        const std::string_view info{std::data(error.info), error.info_length};
        throw core::asset::exceptions::AssetLoadException{std::format(
            "{} '{}': {}{}", kind, path, viewOf(error.description), info.empty() ? "" : std::format(" ({})", info))};
    }

    return scene;
}

}  // namespace

Model loadUfbx(std::string_view path, const core::vfs::FileSource& source) {
    const std::unique_ptr<ufbx_scene, SceneDeleter> scene = loadScene(path, source, "Mesh");
    const SceneNodes nodes = collectNodes(*scene, bakeStacks(*scene));
    ModelBuilder builder{path, nodes};
    for (const ufbx_node* node : std::span{scene->nodes.data, scene->nodes.count}) {
        builder.addNode(*node);
    }
    return builder.take();
}

Animations loadUfbxAnimations(std::string_view path, const core::vfs::FileSource& source) {
    const std::unique_ptr<ufbx_scene, SceneDeleter> scene = loadScene(path, source, "Animations");
    const BakedStacks baked = bakeStacks(*scene);
    const SceneNodes nodes = collectNodes(*scene, baked);
    SkeletonLayout layout = layOutFbxSkeleton(nodes, path);
    Animations animations;
    animations.clips = readClips(*scene, baked, nodes, layout);
    animations.skeleton = std::move(layout.skeleton);
    return animations;
}

}  // namespace aylo::model::detail
// NOLINTEND(cppcoreguidelines-pro-type-union-access)
