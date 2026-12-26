/*
** EPITECH PROJECT, 2026
** aylo
** File description:
** GltfLoader
*/

// The only file that sees cgltf: its implementation is compiled here, and nothing of it leaves the plugin.
#define CGLTF_IMPLEMENTATION
#include "GltfLoader.hpp"

#include <cgltf.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <exception>
#include <filesystem>
#include <format>
#include <glm/ext/matrix_float3x3.hpp>
#include <glm/ext/matrix_float4x4.hpp>
#include <glm/ext/quaternion_float.hpp>
#include <glm/ext/quaternion_geometric.hpp>
#include <glm/ext/vector_float2.hpp>
#include <glm/ext/vector_float3.hpp>
#include <glm/ext/vector_float4.hpp>
#include <glm/ext/vector_uint4_sized.hpp>
#include <glm/geometric.hpp>
#include <glm/gtc/matrix_access.hpp>
#include <glm/gtc/quaternion.hpp>
#include <glm/gtc/type_ptr.hpp>
#include <glm/matrix.hpp>
#include <istream>
#include <locale>
#include <memory>
#include <optional>
#include <span>
#include <sstream>
#include <string>
#include <string_view>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

#include "SkeletonLayout.hpp"
#include "Tangents.hpp"
#include "aylo/contract/renderer/drawing/StaticMesh.hpp"
#include "aylo/contract/renderer/drawing/Texture.hpp"
#include "aylo/model/Clip.hpp"
#include "aylo/model/Model.hpp"
#include "aylo/model/Skeleton.hpp"
#include "core/asset/exceptions/AssetExceptions.hpp"
#include "core/vfs/FileSource.hpp"

namespace aylo::model::detail {
namespace {

/// @brief What the file callbacks of cgltf read through: the game's files.
struct ReadContext {
    const core::vfs::FileSource* source = nullptr;  ///< The game's folder or pack.
    std::string error;                              ///< Why the last read failed.
};

/// @brief cgltf's file read: a buffer (`.bin`) of the model, by its path from the assets folder.
cgltf_result readFile(const cgltf_memory_options* /*memory*/, const cgltf_file_options* file, const char* path,
                      cgltf_size* size, void** data) {
    auto* context = static_cast<ReadContext*>(file->user_data);
    try {
        const std::string bytes =
            context->source->read(std::filesystem::path{path}.lexically_normal().generic_string());
        void* copy = std::malloc(bytes.empty() ? 1 : bytes.size());  // NOLINT(*-no-malloc, *-owning-memory)
        if (copy == nullptr) {
            return cgltf_result_out_of_memory;
        }
        std::ranges::copy(bytes, static_cast<char*>(copy));
        *size = bytes.size();
        *data = copy;
        return cgltf_result_success;
    } catch (const std::exception& error) {
        context->error = error.what();
        return cgltf_result_file_not_found;
    }
}

/// @brief cgltf's file release: frees what readFile() gave.
void releaseFile(const cgltf_memory_options* /*memory*/, const cgltf_file_options* /*file*/, void* data) {
    std::free(data);  // NOLINT(*-no-malloc, *-owning-memory)
}

/// @brief Frees a cgltf model.
struct GltfDeleter {
    void operator()(cgltf_data* data) const noexcept { cgltf_free(data); }
};

/// @return A readable name of a cgltf failure.
std::string_view describe(cgltf_result result) {
    switch (result) {
        case cgltf_result_data_too_short:
            return "the file is cut short";
        case cgltf_result_unknown_format:
            return "it is not a glTF file";
        case cgltf_result_invalid_json:
            return "its JSON is not valid";
        case cgltf_result_invalid_gltf:
            return "it is not a valid glTF 2.0 file";
        case cgltf_result_file_not_found:
            return "a file it names was not found";
        case cgltf_result_io_error:
            return "a file it names could not be read";
        case cgltf_result_out_of_memory:
            return "out of memory";
        case cgltf_result_legacy_gltf:
            return "it is a glTF 1.0 file: only glTF 2.0 is read";
        default:
            return "it could not be read";
    }
}

/// @brief The nodes of a file's scene, a parent before its children, as the skeleton's layout sees them.
struct SceneNodes {
    std::vector<const cgltf_node*> order;                      ///< The nodes, a parent first.
    std::vector<SourceNode> source;                            ///< The same nodes, for layOutSkeleton().
    std::unordered_map<const cgltf_node*, std::size_t> index;  ///< Each node's place in `order`.
};

/// @return @p matrix as a translation, a rotation and a scale (a mirroring one has a negative X scale).
void decompose(const glm::mat4& matrix, glm::vec3& translation, glm::quat& rotation, glm::vec3& scale) {
    translation = glm::vec3{glm::column(matrix, 3)};
    const glm::mat3 axes{matrix};
    const glm::vec3 x = glm::column(axes, 0);
    const glm::vec3 y = glm::column(axes, 1);
    const glm::vec3 z = glm::column(axes, 2);
    scale = glm::vec3{glm::length(x), glm::length(y), glm::length(z)};
    if (glm::determinant(axes) < 0.0F) {
        scale.x = -scale.x;
    }
    const auto unit = [](const glm::vec3& axis, float length) { return length != 0.0F ? axis / length : axis; };
    rotation = glm::normalize(glm::quat_cast(glm::mat3{unit(x, scale.x), unit(y, scale.y), unit(z, scale.z)}));
}

/// @return Whether @p node is a joint of a skin or the target of an animation of @p data.
bool moves(const cgltf_data& data, const cgltf_node* node) {
    for (const cgltf_skin& skin : std::span{data.skins, data.skins_count}) {
        if (std::ranges::contains(std::span{skin.joints, skin.joints_count}, node)) {
            return true;
        }
    }
    for (const cgltf_animation& animation : std::span{data.animations, data.animations_count}) {
        for (const cgltf_animation_channel& channel : std::span{animation.channels, animation.channels_count}) {
            if (channel.target_node == node && channel.target_path != cgltf_animation_path_type_weights) {
                return true;
            }
        }
    }
    return false;
}

/// @return The nodes of @p scene (every node without a parent when there is none), a parent before its children.
SceneNodes collectNodes(const cgltf_data& data, const cgltf_scene* scene) {
    SceneNodes nodes;
    std::vector<std::pair<const cgltf_node*, std::int32_t>> pending;  // node, parent's index
    if (scene != nullptr) {
        for (const cgltf_node* root : std::span{scene->nodes, scene->nodes_count}) {
            pending.emplace_back(root, kNoParent);
        }
    } else {
        for (const cgltf_node& node : std::span{data.nodes, data.nodes_count}) {
            if (node.parent == nullptr) {
                pending.emplace_back(&node, kNoParent);
            }
        }
    }
    // Breadth first, so a parent always comes before its children; a node met twice (a broken file) is kept once.
    for (std::size_t next = 0; next < pending.size(); ++next) {
        const auto [node, parent] = pending.at(next);
        if (nodes.index.contains(node)) {
            continue;
        }
        std::array<cgltf_float, 16> local{};
        std::array<cgltf_float, 16> world{};
        cgltf_node_transform_local(node, local.data());
        cgltf_node_transform_world(node, world.data());
        SourceNode made{.name = node->name != nullptr ? node->name : std::format("node{}", nodes.order.size()),
                        .parent = parent,
                        .world = glm::make_mat4(world.data()),
                        .moves = moves(data, node),
                        .mesh = node->mesh != nullptr};
        decompose(glm::make_mat4(local.data()), made.translation, made.rotation, made.scale);
        nodes.index.emplace(node, nodes.order.size());
        nodes.order.push_back(node);
        nodes.source.push_back(std::move(made));
        const auto self = static_cast<std::int32_t>(nodes.order.size() - 1);
        for (const cgltf_node* child : std::span{node->children, node->children_count}) {
            pending.emplace_back(child, self);
        }
    }
    return nodes;
}

/// @return The skeleton of @p nodes, the joints of each skin taking the skin's inverse bind matrices, turned to apply
/// to the vertices as Model keeps them (placed by the world matrix of the first node drawn with that skin).
SkeletonLayout layOutGltfSkeleton(const SceneNodes& nodes, std::string_view path) {
    SkeletonLayout layout = layOutSkeleton(nodes.source, path);
    std::vector<bool> bound(layout.skeleton.bones.size(), false);
    for (std::size_t user = 0; user < nodes.order.size(); ++user) {
        const cgltf_skin* skin = nodes.order.at(user)->skin;
        if (skin == nullptr || nodes.order.at(user)->mesh == nullptr) {
            continue;
        }
        const glm::mat4 unplace = glm::inverse(nodes.source.at(user).world);
        for (cgltf_size joint = 0; joint < skin->joints_count; ++joint) {
            const auto found = nodes.index.find(skin->joints[joint]);  // NOLINT(*-pointer-arithmetic)
            const std::optional<std::uint32_t> bone =
                found == nodes.index.end() ? std::nullopt : layout.boneOf(found->second);
            if (!bone || bound.at(*bone)) {
                continue;
            }
            glm::mat4 inverseBind{1.0F};
            if (skin->inverse_bind_matrices != nullptr && joint < skin->inverse_bind_matrices->count) {
                cgltf_accessor_read_float(skin->inverse_bind_matrices, joint, glm::value_ptr(inverseBind), 16);
            }
            layout.skeleton.bones.at(*bone).inverseBind = inverseBind * unplace;
            bound.at(*bone) = true;
        }
    }
    return layout;
}

/// @return How @p sampler goes from a key to the next.
Interpolation interpolationOf(const cgltf_animation_sampler& sampler) {
    if (sampler.interpolation == cgltf_interpolation_type_step) {
        return Interpolation::kStep;
    }
    if (sampler.interpolation == cgltf_interpolation_type_cubic_spline) {
        return Interpolation::kCubicSpline;
    }
    return Interpolation::kLinear;
}

/// @return What @p path animates, and the number of floats of each of its values; nothing for morph weights.
std::optional<std::pair<TrackTarget, std::size_t>> targetOf(cgltf_animation_path_type path) {
    switch (path) {
        case cgltf_animation_path_type_translation:
            return std::pair{TrackTarget::kTranslation, std::size_t{3}};
        case cgltf_animation_path_type_rotation:
            return std::pair{TrackTarget::kRotation, std::size_t{4}};
        case cgltf_animation_path_type_scale:
            return std::pair{TrackTarget::kScale, std::size_t{3}};
        default:
            return std::nullopt;
    }
}

/// @return The track of @p channel, moving @p bone; nothing when the channel cannot be one (morph weights, missing or
/// short data, keys going back in time).
std::optional<Track> readTrack(const cgltf_animation_channel& channel, std::uint32_t bone) {
    const cgltf_animation_sampler* sampler = channel.sampler;
    const auto target = targetOf(channel.target_path);
    if (!target || sampler == nullptr || sampler->input == nullptr || sampler->output == nullptr) {
        return std::nullopt;
    }
    Track track{.bone = bone, .target = target->first, .interpolation = interpolationOf(*sampler)};
    const cgltf_size keys = sampler->input->count;
    const cgltf_size perKey = track.interpolation == Interpolation::kCubicSpline ? 3 : 1;
    if (keys == 0 || sampler->output->count < keys * perKey) {
        return std::nullopt;
    }
    track.times.resize(keys);
    for (cgltf_size key = 0; key < keys; ++key) {
        cgltf_accessor_read_float(sampler->input, key, &track.times.at(key), 1);
    }
    if (!std::ranges::is_sorted(track.times)) {
        return std::nullopt;
    }
    track.values.resize(keys * perKey, glm::vec4{0.0F});
    for (cgltf_size value = 0; value < keys * perKey; ++value) {
        cgltf_accessor_read_float(sampler->output, value, glm::value_ptr(track.values.at(value)), target->second);
    }
    return track;
}

/// @return The clips of @p data, their tracks naming the bones of @p layout.
std::vector<Clip> readClips(const cgltf_data& data, const SceneNodes& nodes, const SkeletonLayout& layout) {
    std::vector<Clip> clips;
    for (const cgltf_animation& animation : std::span{data.animations, data.animations_count}) {
        Clip clip{.name = animation.name != nullptr ? animation.name : std::format("animation{}", clips.size())};
        for (const cgltf_animation_channel& channel : std::span{animation.channels, animation.channels_count}) {
            const auto found = nodes.index.find(channel.target_node);
            const std::optional<std::uint32_t> bone =
                found == nodes.index.end() ? std::nullopt : layout.boneOf(found->second);
            std::optional<Track> track = bone ? readTrack(channel, *bone) : std::nullopt;
            if (track) {
                clip.duration = std::max(clip.duration, track->times.back());
                clip.tracks.push_back(std::move(*track));
            }
        }
        clips.push_back(std::move(clip));
    }
    return clips;
}

/// @return The numbers of the array @p key of the JSON object @p json; none if it has no such array.
std::vector<double> numbersOf(const char* json, std::string_view key) {
    const std::string_view text{json != nullptr ? json : ""};
    const std::size_t name = text.find(std::format("\"{}\"", key));
    const std::size_t open = name == std::string_view::npos ? name : text.find('[', name);
    const std::size_t close = open == std::string_view::npos ? open : text.find(']', open);
    std::vector<double> numbers;
    if (close == std::string_view::npos) {
        return numbers;
    }
    std::istringstream list{std::string{text.substr(open + 1, close - open - 1)}};
    list.imbue(std::locale::classic());
    double number = 0.0;
    while (list >> number) {
        numbers.push_back(number);
        list >> std::ws;
        if (list.peek() == ',') {
            list.get();
        }
    }
    return numbers;
}

/// @brief The levels of detail of a file's nodes (the extension MSFT_lod): for a node, those drawn in its place farther
/// away.
struct NodeLevels {
    std::unordered_map<const cgltf_node*, std::vector<const cgltf_node*>> lower;  ///< Per node: its lower levels.
    std::unordered_set<const cgltf_node*> replacements;  ///< Every node of `lower`: not drawn at its own place.
    std::vector<float> sizes;                            ///< Model::levelSizes, of the first node that gives them.
    std::size_t count{0};                                ///< The most lower levels a node has.
};

/// @return The levels of detail of the nodes of @p data.
NodeLevels collectLevels(const cgltf_data& data) {
    NodeLevels levels;
    const std::span<const cgltf_node> nodes{data.nodes, data.nodes_count};
    for (const cgltf_node& node : nodes) {
        std::vector<const cgltf_node*> lower;
        for (const cgltf_extension& extension : std::span{node.extensions, node.extensions_count}) {
            if (extension.name == nullptr || std::string_view{extension.name} != "MSFT_lod") {
                continue;
            }
            for (const double id : numbersOf(extension.data, "ids")) {
                // A number that names no node, or the node itself, is a broken file's: left out.
                if (id >= 0.0 && id < static_cast<double>(nodes.size()) &&
                    &nodes.subspan(static_cast<std::size_t>(id), 1).front() != &node) {
                    lower.push_back(&nodes.subspan(static_cast<std::size_t>(id), 1).front());
                }
            }
        }
        if (lower.empty()) {
            continue;
        }
        if (levels.sizes.empty()) {
            // The file gives shares of the view's area; the engine compares heights.
            for (const double coverage : numbersOf(node.extras.data, "MSFT_screencoverage")) {
                levels.sizes.push_back(static_cast<float>(std::sqrt(std::max(coverage, 0.0))));
            }
        }
        levels.count = std::max(levels.count, lower.size());
        levels.replacements.insert(lower.begin(), lower.end());
        levels.lower.emplace(&node, std::move(lower));
    }
    return levels;
}

/// @brief Builds a Model from a parsed file.
class ModelBuilder {
  public:
    ModelBuilder(std::string_view path, const cgltf_options& options, const SceneNodes& nodes)
        : _path{path}, _options{&options}, _nodes{&nodes}, _layout{layOutGltfSkeleton(nodes, path)} {}

    /// @brief What the vertices of a mesh follow.
    struct Follows {
        const cgltf_skin* skin = nullptr;  ///< The joints of this skin.
        const cgltf_node* node = nullptr;  ///< Without one, the bone of this node.
    };

    /// @brief Adds every triangle primitive of @p mesh, placed by @p world, its vertices following @p follows.
    void addMesh(const cgltf_mesh& mesh, const glm::mat4& world, const Follows& follows) {
        const glm::mat3 normals = glm::transpose(glm::inverse(glm::mat3{world}));
        for (const cgltf_primitive& primitive : std::span{mesh.primitives, mesh.primitives_count}) {
            if (primitive.type == cgltf_primitive_type_triangles) {
                addPrimitive(primitive, world, normals, follows);
            }
        }
    }

    /// @brief Adds the mesh of every node of the scene, placed by its rest world matrix, at level @p level of
    /// @p levels: 0 for the scene as it is, else each node that has lower levels gives its place to its @p level-th
    /// one, or its last.
    void addNodes(const NodeLevels& levels, std::size_t level) {
        std::unordered_set<const cgltf_node*> skipped;  // the nodes not drawn at their place, with all below them
        for (std::size_t index = 0; index < _nodes->order.size(); ++index) {
            const cgltf_node* node = _nodes->order.at(index);
            if (levels.replacements.contains(node) || skipped.contains(node->parent)) {
                skipped.insert(node);
                continue;
            }
            const auto lower = level > 0 ? levels.lower.find(node) : levels.lower.end();
            if (lower != levels.lower.end()) {
                skipped.insert(node);
                addReplacement(*lower->second.at(std::min(level, lower->second.size()) - 1), index);
            } else if (node->mesh != nullptr) {
                addMesh(*node->mesh, _nodes->source.at(index).world, Follows{.skin = node->skin, .node = node});
            }
        }
    }

    /// @return Whether something was added since the last level taken.
    [[nodiscard]] bool hasTriangles() const noexcept { return !_model.mesh.indices.empty(); }

    /// @return What was added since the last level taken.
    /// @throws core::asset::exceptions::AssetLoadException If it has no triangle.
    ModelLevel takeLevel() {
        if (!hasTriangles()) {
            throw core::asset::exceptions::AssetLoadException{
                std::format("Mesh '{}': it has no triangles to draw", _path)};
        }
        if (!_anyColor) {
            _model.mesh.colors.clear();
        }
        if (!_anyUv2) {
            _model.mesh.uv2.clear();
        }
        if (_layout.skeleton.bones.empty()) {
            _model.mesh.joints.clear();
            _model.mesh.weights.clear();
        }
        // Tangents are only for normal maps: a model with neither keeps none, and does not pay for them.
        const bool normalMaps = std::ranges::any_of(_model.mesh.parts,
                                                    [](const auto& part) {
                                                        return part.normalTexture != contract::renderer::TextureId{};
                                                    }) ||
                                std::ranges::any_of(_model.partMaps, [](const auto& maps) {
                                    return maps.at(static_cast<std::size_t>(PartMap::kNormal)).has_value();
                                });
        if (_anyTangent || normalMaps) {
            generateMissingTangents(_model.mesh, _knownTangents);
        } else {
            _model.mesh.tangents.clear();
        }
        _knownTangents.clear();
        _anyTangent = false;
        _anyColor = false;
        _anyUv2 = false;
        return std::exchange(_model, ModelLevel{});
    }

    /// @return The images of the levels taken, for their model.
    std::vector<ModelImage> takeImages() { return std::exchange(_madeImages, {}); }
    /// @return The skeleton of the levels taken, for their model.
    Skeleton takeSkeleton() { return std::exchange(_layout.skeleton, {}); }

  private:
    /// @brief Adds the meshes of @p root and the nodes below it in place of the scene's node @p replaced: under its
    /// parent, following its bones.
    void addReplacement(const cgltf_node& root, std::size_t replaced) {
        const cgltf_node* node = _nodes->order.at(replaced);
        glm::mat4 parent{1.0F};
        if (node->parent != nullptr) {
            cgltf_node_transform_world(node->parent, glm::value_ptr(parent));
        }
        std::vector<std::pair<const cgltf_node*, glm::mat4>> pending{{&root, parent}};
        std::unordered_set<const cgltf_node*> met;  // a broken file may have a loop
        while (!pending.empty()) {
            const auto [current, above] = pending.back();
            pending.pop_back();
            if (!met.insert(current).second) {
                continue;
            }
            glm::mat4 local{1.0F};
            cgltf_node_transform_local(current, glm::value_ptr(local));
            const glm::mat4 world = above * local;
            if (current->mesh != nullptr) {
                // A skinned mesh is where its joints are, whatever its node: placed as the one it replaces, as the
                // skeleton's inverse binds expect.
                addMesh(*current->mesh, current->skin != nullptr ? _nodes->source.at(replaced).world : world,
                        Follows{.skin = current->skin, .node = node});
            }
            for (const cgltf_node* child : std::span{current->children, current->children_count}) {
                pending.emplace_back(child, world);
            }
        }
    }

    /// @brief The accessors of a primitive's attributes the model uses; null for one it does not have.
    struct Attributes {
        const cgltf_accessor* positions = nullptr;  ///< POSITION.
        const cgltf_accessor* normals = nullptr;    ///< NORMAL.
        const cgltf_accessor* uvs = nullptr;        ///< TEXCOORD_0.
        const cgltf_accessor* tangents = nullptr;   ///< TANGENT.
        const cgltf_accessor* colors = nullptr;     ///< COLOR_0.
        const cgltf_accessor* uv2 = nullptr;        ///< TEXCOORD_1.
        const cgltf_accessor* joints = nullptr;     ///< JOINTS_0.
        const cgltf_accessor* weights = nullptr;    ///< WEIGHTS_0.
    };

    /// @return The attributes of @p primitive the model uses.
    static Attributes attributesOf(const cgltf_primitive& primitive) {
        Attributes found;
        for (const cgltf_attribute& attribute : std::span{primitive.attributes, primitive.attributes_count}) {
            if (attribute.type == cgltf_attribute_type_position) {
                found.positions = attribute.data;
            } else if (attribute.type == cgltf_attribute_type_normal) {
                found.normals = attribute.data;
            } else if (attribute.type == cgltf_attribute_type_texcoord && attribute.index == 0) {
                found.uvs = attribute.data;
            } else if (attribute.type == cgltf_attribute_type_texcoord && attribute.index == 1) {
                found.uv2 = attribute.data;
            } else if (attribute.type == cgltf_attribute_type_tangent) {
                found.tangents = attribute.data;
            } else if (attribute.type == cgltf_attribute_type_color && attribute.index == 0) {
                found.colors = attribute.data;
            } else if (attribute.type == cgltf_attribute_type_joints && attribute.index == 0) {
                found.joints = attribute.data;
            } else if (attribute.type == cgltf_attribute_type_weights && attribute.index == 0) {
                found.weights = attribute.data;
            }
        }
        return found;
    }

    /// @brief Appends the bones of vertex @p index of @p attributes: its skin's joints, or else its node's bone, or
    /// else the static bone. Nothing for a model without a skeleton.
    void addInfluences(const Attributes& attributes, cgltf_size index, const Follows& follows) {
        if (_layout.skeleton.bones.empty()) {
            return;
        }
        std::optional<Influences> influences;
        const cgltf_skin* skin = follows.skin;
        if (skin != nullptr && attributes.joints != nullptr && attributes.weights != nullptr &&
            index < attributes.joints->count && index < attributes.weights->count) {
            std::array<cgltf_uint, 4> joints{};
            std::array<cgltf_float, 4> weights{};
            cgltf_accessor_read_uint(attributes.joints, index, joints.data(), 4);
            cgltf_accessor_read_float(attributes.weights, index, weights.data(), 4);
            std::vector<std::pair<std::uint32_t, float>> found;
            for (std::size_t slot = 0; slot < joints.size(); ++slot) {
                if (joints.at(slot) < skin->joints_count) {
                    // NOLINTNEXTLINE(*-pointer-arithmetic): an index checked against the count
                    if (const auto bone = boneOfNode(skin->joints[joints.at(slot)])) {
                        found.emplace_back(*bone, weights.at(slot));
                    }
                }
            }
            influences = strongestInfluences(std::move(found));
        }
        if (!influences) {
            const std::optional<std::uint32_t> own = follows.node != nullptr ? boneOfNode(follows.node) : std::nullopt;
            const std::uint32_t bone = own ? *own : _layout.staticBoneOf();
            influences = Influences{.bones = glm::u16vec4{static_cast<std::uint16_t>(bone), 0, 0, 0},
                                    .weights = glm::vec4{1.0F, 0.0F, 0.0F, 0.0F}};
        }
        _model.mesh.joints.push_back(influences->bones);
        _model.mesh.weights.push_back(influences->weights);
    }

    /// @return The bone of @p node, if it is in the skeleton.
    [[nodiscard]] std::optional<std::uint32_t> boneOfNode(const cgltf_node* node) const {
        const auto found = _nodes->index.find(node);
        return found == _nodes->index.end() ? std::nullopt : _layout.boneOf(found->second);
    }

    /// @brief Appends the vertices of @p attributes, placed by @p world (their normals by @p normals).
    void addVertices(const Attributes& attributes, const glm::mat4& world, const glm::mat3& normals,
                     const Follows& follows) {
        for (cgltf_size index = 0; index < attributes.positions->count; ++index) {
            contract::renderer::StaticMeshVertex vertex;
            glm::vec3 position{0.0F};
            cgltf_accessor_read_float(attributes.positions, index, glm::value_ptr(position), 3);
            vertex.position = glm::vec3{world * glm::vec4{position, 1.0F}};
            if (attributes.normals != nullptr && index < attributes.normals->count) {
                glm::vec3 normal{0.0F};
                cgltf_accessor_read_float(attributes.normals, index, glm::value_ptr(normal), 3);
                const glm::vec3 turned = normals * normal;
                vertex.normal = glm::length(turned) > 0.0F ? glm::normalize(turned) : turned;
            }
            if (attributes.uvs != nullptr && index < attributes.uvs->count) {
                cgltf_accessor_read_float(attributes.uvs, index, glm::value_ptr(vertex.uv), 2);
            }
            _model.mesh.vertices.push_back(vertex);
            addVertexData(attributes, index, world);
            addInfluences(attributes, index, follows);
        }
    }

    /// @brief Appends the tangent, colour and second UV of vertex @p index of @p attributes, defaults where it has
    /// none: the lists stay one per vertex, and take() keeps only those some vertex has.
    void addVertexData(const Attributes& attributes, cgltf_size index, const glm::mat4& world) {
        glm::vec4 tangent{1.0F, 0.0F, 0.0F, 1.0F};
        const bool hasTangent = attributes.tangents != nullptr && index < attributes.tangents->count;
        if (hasTangent) {
            cgltf_accessor_read_float(attributes.tangents, index, glm::value_ptr(tangent), 4);
            const glm::vec3 turned = glm::mat3{world} * glm::vec3{tangent};
            // A mirroring transform turns the bitangent over.
            const float sign = glm::determinant(glm::mat3{world}) < 0.0F ? -tangent.w : tangent.w;
            tangent = glm::vec4{glm::length(turned) > 0.0F ? glm::normalize(turned) : turned, sign};
        }
        _model.mesh.tangents.push_back(tangent);
        _knownTangents.push_back(hasTangent);
        _anyTangent = _anyTangent || hasTangent;
        glm::vec4 color{1.0F};
        if (attributes.colors != nullptr && index < attributes.colors->count) {
            cgltf_accessor_read_float(attributes.colors, index, glm::value_ptr(color),
                                      cgltf_num_components(attributes.colors->type));
            _anyColor = true;
        }
        _model.mesh.colors.push_back(color);
        glm::vec2 uv2{0.0F};
        if (attributes.uv2 != nullptr && index < attributes.uv2->count) {
            cgltf_accessor_read_float(attributes.uv2, index, glm::value_ptr(uv2), 2);
            _anyUv2 = true;
        }
        _model.mesh.uv2.push_back(uv2);
    }

    /// @brief Appends the indices of @p primitive, shifted by @p base, its vertices numbering @p count; without an
    /// index accessor, the vertices in order.
    /// @throws core::asset::exceptions::AssetLoadException If an index names no vertex.
    void addIndices(const cgltf_primitive& primitive, std::uint32_t base, cgltf_size count) {
        std::vector<std::uint32_t>& indices = _model.mesh.indices;
        if (primitive.indices == nullptr) {
            for (cgltf_size index = 0; index < count; ++index) {
                indices.push_back(base + static_cast<std::uint32_t>(index));
            }
            return;
        }
        for (cgltf_size index = 0; index < primitive.indices->count; ++index) {
            const cgltf_size vertex = cgltf_accessor_read_index(primitive.indices, index);
            if (vertex >= count) {
                throw core::asset::exceptions::AssetLoadException{
                    std::format("Mesh '{}': an index names a vertex it does not have", _path)};
            }
            indices.push_back(base + static_cast<std::uint32_t>(vertex));
        }
    }

    /// @brief Gives @p part @p material: its metallic-roughness factors, alpha mode, sides, emission and texture
    /// transform, and @p maps the images of its other maps. A primitive without a material keeps the part's defaults
    /// (both sides drawn, as before).
    /// @return Its base colour image.
    std::optional<std::size_t> applyMaterial(const cgltf_material* material, contract::renderer::StaticMeshPart& part,
                                             std::array<std::optional<std::size_t>, kPartMapCount>& maps) {
        if (material == nullptr) {
            return std::nullopt;
        }
        part.doubleSided = material->double_sided != 0;
        part.alphaMode = contract::renderer::AlphaMode::kOpaque;
        if (material->alpha_mode == cgltf_alpha_mode_blend) {
            part.alphaMode = contract::renderer::AlphaMode::kBlend;
        } else if (material->alpha_mode == cgltf_alpha_mode_mask) {
            part.alphaMode = contract::renderer::AlphaMode::kMask;
        }
        part.alphaCutoff = material->alpha_cutoff;
        const float strength =
            material->has_emissive_strength != 0 ? material->emissive_strength.emissive_strength : 1.0F;
        part.emissive = glm::make_vec3(static_cast<const cgltf_float*>(material->emissive_factor)) * strength;
        const auto mapOf = [this, &maps](const cgltf_texture_view& view, PartMap map) {
            if (const cgltf_image* image = sourceOf(view)) {
                maps.at(static_cast<std::size_t>(map)) = imageOf(*image);
            }
        };
        mapOf(material->normal_texture, PartMap::kNormal);
        part.normalScale = material->normal_texture.scale;
        mapOf(material->occlusion_texture, PartMap::kOcclusion);
        part.occlusionStrength =
            material->occlusion_texture.texture != nullptr ? material->occlusion_texture.scale : 1.0F;
        mapOf(material->emissive_texture, PartMap::kEmissive);
        if (material->has_pbr_metallic_roughness == 0) {
            return std::nullopt;
        }
        const cgltf_pbr_metallic_roughness& pbr = material->pbr_metallic_roughness;
        part.baseColor = glm::make_vec4(static_cast<const cgltf_float*>(pbr.base_color_factor));
        part.metallic = pbr.metallic_factor;
        part.roughness = pbr.roughness_factor;
        mapOf(pbr.metallic_roughness_texture, PartMap::kMetallicRoughness);
        // KHR_texture_transform: the base colour's, applied to every map.
        if (pbr.base_color_texture.has_transform != 0) {
            const cgltf_texture_transform& transform = pbr.base_color_texture.transform;
            part.uvTransform = glm::vec4{transform.offset[0], transform.offset[1], transform.scale[0],
                                         transform.scale[1]};  // NOLINT(*-constant-array-index)
            part.uvRotation = transform.rotation;
        }
        const cgltf_image* image = sourceOf(pbr.base_color_texture);
        return image != nullptr ? imageOf(*image) : std::nullopt;
    }

    /// @return The image @p view reads: the KTX2 one if the texture has one (KHR_texture_basisu), nullptr if none.
    static const cgltf_image* sourceOf(const cgltf_texture_view& view) {
        if (view.texture == nullptr) {
            return nullptr;
        }
        return view.texture->has_basisu != 0 && view.texture->basisu_image != nullptr ? view.texture->basisu_image
                                                                                      : view.texture->image;
    }

    /// @brief Adds a triangle primitive: its vertices, its indices (a count not a multiple of 3 cut), and its part.
    void addPrimitive(const cgltf_primitive& primitive, const glm::mat4& world, const glm::mat3& normals,
                      const Follows& follows) {
        const Attributes attributes = attributesOf(primitive);
        if (attributes.positions == nullptr || attributes.positions->count == 0) {
            return;
        }
        const auto base = static_cast<std::uint32_t>(_model.mesh.vertices.size());
        addVertices(attributes, world, normals, follows);
        const auto offset = static_cast<std::uint32_t>(_model.mesh.indices.size());
        addIndices(primitive, base, attributes.positions->count);
        const auto count = static_cast<std::uint32_t>(_model.mesh.indices.size()) - offset;
        _model.mesh.indices.resize(offset + (count - (count % 3)));
        contract::renderer::StaticMeshPart part{.indexOffset = offset, .indexCount = count - (count % 3)};
        std::array<std::optional<std::size_t>, kPartMapCount> maps{};
        const std::optional<std::size_t> image = applyMaterial(primitive.material, part, maps);
        _model.mesh.parts.push_back(part);
        _model.partImages.push_back(image);
        _model.partMaps.push_back(maps);
        _model.partNames.emplace_back(
            primitive.material != nullptr && primitive.material->name != nullptr ? primitive.material->name : "");
    }

    /// @return The index of @p image in the model's images, added the first time.
    std::optional<std::size_t> imageOf(const cgltf_image& image) {
        if (const auto known = _images.find(&image); known != _images.end()) {
            return known->second;
        }
        ModelImage made;
        if (image.buffer_view != nullptr && image.buffer_view->buffer != nullptr &&
            image.buffer_view->buffer->data != nullptr) {
            const auto* bytes = static_cast<const std::byte*>(image.buffer_view->buffer->data);
            const std::span<const std::byte> view{bytes + image.buffer_view->offset,  // NOLINT(*-pointer-arithmetic)
                                                  image.buffer_view->size};
            made.encoded.assign(view.begin(), view.end());
        } else if (image.uri != nullptr && std::string_view{image.uri}.starts_with("data:")) {
            made.encoded = decodeDataUri(image.uri);
        } else if (image.uri != nullptr) {
            std::string uri{image.uri};
            uri.resize(cgltf_decode_uri(uri.data()));
            made.path = (std::filesystem::path{_path}.parent_path() / uri).lexically_normal().generic_string();
        } else {
            return std::nullopt;
        }
        _madeImages.push_back(std::move(made));
        _images.emplace(&image, _madeImages.size() - 1);
        return _madeImages.size() - 1;
    }

    /// @return The bytes of a base64 data URI (`data:image/png;base64,...`); none for another kind.
    [[nodiscard]] std::vector<std::byte> decodeDataUri(std::string_view uri) const {
        const std::size_t comma = uri.find(";base64,");
        if (comma == std::string_view::npos) {
            return {};
        }
        const std::string base64{uri.substr(comma + std::string_view{";base64,"}.size())};
        std::size_t padding = 0;
        for (auto it = base64.rbegin(); it != base64.rend() && *it == '='; ++it) {
            ++padding;
        }
        const std::size_t size = ((base64.size() * 3) / 4) - padding;
        void* data = nullptr;
        if (cgltf_load_buffer_base64(_options, size, base64.c_str(), &data) != cgltf_result_success) {
            return {};
        }
        const std::span<const std::byte> bytes{static_cast<const std::byte*>(data), size};
        std::vector<std::byte> copy{bytes.begin(), bytes.end()};
        std::free(data);  // NOLINT(*-no-malloc, *-owning-memory): allocated by cgltf with the default allocator
        return copy;
    }

    std::string _path;                                            ///< For the messages, and to find the images.
    const cgltf_options* _options;                                ///< To decode data URIs.
    ModelLevel _model;                                            ///< The level being built.
    std::vector<ModelImage> _madeImages;                          ///< The images of every level.
    std::vector<bool> _knownTangents;                             ///< Per vertex: whether the file gave its tangent.
    bool _anyTangent{false};                                      ///< Whether some vertex has one from the file.
    bool _anyColor{false};                                        ///< Whether some vertex has a colour.
    bool _anyUv2{false};                                          ///< Whether some vertex has a second UV.
    std::unordered_map<const cgltf_image*, std::size_t> _images;  ///< Images already added, by their index.
    const SceneNodes* _nodes;                                     ///< The scene's nodes, a parent first.
    SkeletonLayout _layout;                                       ///< The skeleton, and the bone of each node.
};

}  // namespace

namespace {

/// @brief A parsed file, its buffers loaded and the file checked, with what cgltf points into.
struct ParsedGltf {
    std::string bytes;                              ///< The file: a .glb's binary chunk points into it.
    ReadContext context;                            ///< What the file callbacks read through.
    cgltf_options options{};                        ///< The options it was read with, to decode data URIs.
    std::unique_ptr<cgltf_data, GltfDeleter> data;  ///< The parsed file.

    /// @return The scene to read: the default one, or the first.
    [[nodiscard]] const cgltf_scene* scene() const {
        if (data->scene != nullptr) {
            return data->scene;
        }
        return data->scenes_count > 0 ? data->scenes : nullptr;
    }
};

/// @return The file at @p path, parsed, its buffers loaded and checked.
/// @throws core::asset::exceptions::AssetLoadException If it cannot be, naming what was asked for (@p kind: "Mesh",
/// "Animations"), the file and why.
std::unique_ptr<ParsedGltf> parseGltf(std::string_view path, const core::vfs::FileSource& source,
                                      std::string_view kind) {
    auto parsed = std::make_unique<ParsedGltf>();
    try {
        parsed->bytes = source.read(path);
    } catch (const core::asset::exceptions::AssetLoadException& error) {
        throw core::asset::exceptions::AssetLoadException{std::format("{} '{}': {}", kind, path, error.what())};
    }
    parsed->context.source = &source;
    parsed->options.file.read = &readFile;
    parsed->options.file.release = &releaseFile;
    parsed->options.file.user_data = &parsed->context;

    cgltf_data* data = nullptr;
    if (const cgltf_result result = cgltf_parse(&parsed->options, parsed->bytes.data(), parsed->bytes.size(), &data);
        result != cgltf_result_success) {
        throw core::asset::exceptions::AssetLoadException{std::format("{} '{}': {}", kind, path, describe(result))};
    }
    parsed->data.reset(data);
    const std::string pathText{path};
    if (const cgltf_result result = cgltf_load_buffers(&parsed->options, parsed->data.get(), pathText.c_str());
        result != cgltf_result_success) {
        const std::string& error = parsed->context.error;
        throw core::asset::exceptions::AssetLoadException{
            std::format("{} '{}': {}{}", kind, path, describe(result), error.empty() ? "" : " (" + error + ")")};
    }
    if (const cgltf_result result = cgltf_validate(parsed->data.get()); result != cgltf_result_success) {
        throw core::asset::exceptions::AssetLoadException{std::format("{} '{}': {}", kind, path, describe(result))};
    }
    return parsed;
}

}  // namespace

Model loadGltf(std::string_view path, const core::vfs::FileSource& source) {
    const std::unique_ptr<ParsedGltf> parsed = parseGltf(path, source, "Mesh");
    const cgltf_scene* scene = parsed->scene();
    const SceneNodes nodes = collectNodes(*parsed->data, scene);
    const NodeLevels levels = collectLevels(*parsed->data);
    ModelBuilder builder{path, parsed->options, nodes};
    if (scene != nullptr) {
        builder.addNodes(levels, 0);
    } else {
        for (const cgltf_mesh& mesh : std::span{parsed->data->meshes, parsed->data->meshes_count}) {
            builder.addMesh(mesh, glm::mat4{1.0F}, {});
        }
    }
    Model model{builder.takeLevel()};
    for (std::size_t level = 1; scene != nullptr && level <= levels.count; ++level) {
        builder.addNodes(levels, level);
        if (!builder.hasTriangles()) {
            break;  // an empty level: nothing to draw from there on
        }
        model.levels.push_back(builder.takeLevel());
    }
    model.levelSizes = levels.sizes;
    model.images = builder.takeImages();
    model.skeleton = builder.takeSkeleton();
    return model;
}

Animations loadGltfAnimations(std::string_view path, const core::vfs::FileSource& source) {
    const std::unique_ptr<ParsedGltf> parsed = parseGltf(path, source, "Animations");
    const SceneNodes nodes = collectNodes(*parsed->data, parsed->scene());
    SkeletonLayout layout = layOutGltfSkeleton(nodes, path);
    Animations animations;
    animations.clips = readClips(*parsed->data, nodes, layout);
    animations.skeleton = std::move(layout.skeleton);
    return animations;
}

}  // namespace aylo::model::detail
