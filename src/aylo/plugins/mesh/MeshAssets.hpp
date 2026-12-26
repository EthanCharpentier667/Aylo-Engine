/*
** EPITECH PROJECT, 2026
** aylo
** File description:
** MeshAssets
*/

#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <memory>
#include <optional>
#include <string>
#include <unordered_map>
#include <vector>

#include "aylo/contract/renderer/drawing/StaticMesh.hpp"
#include "aylo/ecs/resource/ResourceTraits.hpp"
#include "core/asset/AssetId.hpp"
#include "core/vfs/FileSource.hpp"
#include "plugins/mesh/Export.hpp"

namespace aylo::model {
struct Model;
}  // namespace aylo::model

namespace aylo::plugins::mesh {

/// @brief The maps of a model's part besides its base colour: metallic-roughness, normal, occlusion, emissive.
inline constexpr std::size_t kPartMaps = 4;

/// @brief Where a mesh is in its loading.
enum class MeshState : std::uint8_t {
    kQueued,           ///< Asked for, its file not read yet.
    kWaitingTextures,  ///< Read; waiting for its textures, then for the renderer to create it.
    kLoaded,           ///< Created by the renderer: drawn by the MeshRenderers that name it.
    kFailed,           ///< Could not be loaded; the entry says why.
};

/// @brief The 3D models, as the ECS resource "aylo.MeshAssets" the MeshPlugin inserts: a script or a system asks for a
/// model file by path and gets its AssetId at once; the plugin reads it, loads its textures (through TextureAssets) and
/// has the renderer create it, over the next frames.
/// @details load() only records the request, so a server without a renderer gets the same ids. A mesh is loaded once
/// per path.
class AYLO_PLUGIN_MESH_API MeshAssets {
  public:
    /// @brief One level of detail of a model, as the renderer draws it.
    struct Level {
        std::vector<std::optional<core::asset::AssetId>> partTextures;  ///< Per part: its texture asset, or none.
        /// Per part: the texture assets of its other maps (model::PartMap order), or none.
        std::vector<std::array<std::optional<core::asset::AssetId>, kPartMaps>> partMapTextures;
        std::vector<std::string> partNames;     ///< Per part: its material's name in the file, empty without one.
        contract::renderer::StaticMeshId mesh;  ///< The renderer's id, once loaded.
    };

    /// @brief One model: its most detailed level, and the others its file holds.
    struct Entry : Level {
        std::string path;                             ///< Its file, from the assets folder.
        MeshState state{MeshState::kQueued};          ///< Where it is in its loading.
        std::shared_ptr<aylo::model::Model> model;    ///< The file read, until the renderer created the mesh.
        std::vector<Level> levels;                    ///< The less detailed ones of its file, the nearest first.
        std::vector<float> levelSizes;                ///< The sizes its file gives (MeshLevels::sizes).
        contract::renderer::StaticMeshBounds bounds;  ///< The box of its vertices, once loaded.
        std::uint64_t skeleton{0};  ///< What its bones are, to know the models one pose fits; 0 without any.
        std::string error;          ///< Why it failed to load.
    };

    MeshAssets() = default;
    ~MeshAssets() = default;
    MeshAssets(const MeshAssets& other) = delete;
    MeshAssets& operator=(const MeshAssets& other) = delete;
    MeshAssets(MeshAssets&& other) noexcept = default;
    MeshAssets& operator=(MeshAssets&& other) noexcept = default;

    /// @brief Sets where the files are read: the game's folder or its pack (plugins::assetSourceOf()).
    void setSource(std::shared_ptr<const core::vfs::FileSource> source);
    /// @return Where the files are read; null before setSource().
    [[nodiscard]] const core::vfs::FileSource* getSource() const noexcept;

    /// @brief Asks for the model file at @p path (glTF 2.0 `.gltf` or `.glb`, FBX `.fbx`, Wavefront `.obj`), read by
    /// the plugin from the next frame.
    /// @return Its id: the same for the same path, in every process.
    core::asset::AssetId load(const std::filesystem::path& path);

    /// @return The entry of @p id, or null if it was never asked for.
    [[nodiscard]] const Entry* get(core::asset::AssetId id) const;
    /// @return The entry of @p id to change, for the plugin; null if it was never asked for.
    [[nodiscard]] Entry* getMut(core::asset::AssetId id);
    /// @return The renderer's mesh of @p id once it is loaded; nothing before, or if it failed.
    [[nodiscard]] std::optional<contract::renderer::StaticMeshId> getMesh(core::asset::AssetId id) const;
    /// @return The ids of every entry, for the plugin's systems.
    [[nodiscard]] std::vector<core::asset::AssetId> getIds() const;

    /// @return True the first time it is asked for @p material: the draw system warns once about a material it cannot
    /// draw a model with.
    [[nodiscard]] bool firstWarningFor(core::asset::AssetId material);

  private:
    std::vector<core::asset::AssetId> _warned;                 ///< The materials warned about.
    std::shared_ptr<const core::vfs::FileSource> _source;      ///< Where files are read.
    std::unordered_map<core::asset::AssetId, Entry> _entries;  ///< By id.
};

AYLO_ECS_RESOURCE(MeshAssets, "aylo.MeshAssets");
}  // namespace aylo::plugins::mesh
