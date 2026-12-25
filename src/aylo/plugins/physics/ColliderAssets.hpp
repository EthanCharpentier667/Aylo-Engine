/*
** EPITECH PROJECT, 2026
** aylo
** File description:
** ColliderAssets
*/

#pragma once

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <glm/ext/vector_float3.hpp>
#include <memory>
#include <span>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

#include "aylo/ecs/resource/ResourceTraits.hpp"
#include "core/asset/AssetId.hpp"
#include "core/vfs/FileSource.hpp"
#include "plugins/physics/Export.hpp"

namespace aylo::plugins::physics {

/// @brief The most samples a side of a height field holds.
inline constexpr std::uint32_t kMaxHeightFieldSide = 4096;

/// @brief The triangles of a model, for a Collider3D of shape Shape3DType::kMesh.
struct ColliderMesh {
    std::vector<glm::vec3> vertices;     ///< In the model's space, in metres, Y up.
    std::vector<std::uint32_t> indices;  ///< Three per triangle, counter-clockwise seen from its solid side.
};

/// @brief A grid of heights, for a Collider3D of shape Shape3DType::kHeightfield.
/// @details The grid spans Collider3D::size whatever its resolution: a height of 0 is the bottom of that box, 1 its
/// top. Heights outside [0, 1] are fine, and go beyond the box.
struct ColliderHeights {
    std::uint32_t columns{0};    ///< Samples along X, at least 2.
    std::uint32_t rows{0};       ///< Samples along Z, at least 2.
    std::vector<float> heights;  ///< `columns * rows` heights, row by row: the first row is at -Z, its first at -X.
};

/// @brief Where the geometry of a collider is in its loading.
enum class ColliderAssetState : std::uint8_t {
    kQueued,  ///< Asked for, its file not read yet.
    kLoaded,  ///< Read: its triangles or its heights are there.
    kFailed,  ///< Could not be read; the entry says why.
};

/// @brief The geometry of the mesh and height field colliders, as the ECS resource "aylo.ColliderAssets" the
/// PhysicsPlugin inserts, on the server and the client: a script or a system asks for a file by path
/// (engine.assets.collider, engine.assets.heightfield) and gives the AssetId to Collider3D::asset.
/// @details No renderer is needed: a server reads the same files. A file is read once per path, when the first body
/// needs it: a model that is only drawn costs the physics nothing.
class AYLO_PLUGIN_PHYSICS_API ColliderAssets {
  public:
    /// @brief One piece of geometry: a model's triangles, or heights.
    struct Entry {
        std::string path;                                       ///< Its file, from the assets folder, or its name.
        ColliderAssetState state{ColliderAssetState::kQueued};  ///< Where it is in its loading.
        std::shared_ptr<const ColliderMesh> mesh;               ///< A model's triangles, once read; else null.
        std::shared_ptr<const ColliderHeights> heights;         ///< The heights, once read; null for a model.
        std::string error;                                      ///< Why it failed to load.
    };

    ColliderAssets() = default;
    ~ColliderAssets() = default;
    ColliderAssets(const ColliderAssets& other) = delete;
    ColliderAssets& operator=(const ColliderAssets& other) = delete;
    ColliderAssets(ColliderAssets&& other) noexcept = default;
    ColliderAssets& operator=(ColliderAssets&& other) noexcept = default;

    /// @brief Sets where the files are read: the game's folder or its pack (plugins::assetSourceOf()).
    void setSource(std::shared_ptr<const core::vfs::FileSource> source);

    /// @return Whether @p path names a file load() takes, by its extension (any case): a model (model::isModelFile())
    /// or an image (isHeightImage()).
    [[nodiscard]] static bool isColliderFile(std::string_view path);
    /// @return Whether @p path names an image a height field is read from, by its extension (any case): `.png`,
    /// `.jpg`, `.jpeg`, `.bmp`, `.tga`.
    [[nodiscard]] static bool isHeightImage(std::string_view path);

    /// @brief Asks for the file at @p path: the triangles of a model, or the heights of an image (black is 0, white
    /// is 1, 16 bits per channel kept).
    /// @return Its id: the same for the same path, in every process, and the one the drawn model or image has.
    /// @throws core::asset::exceptions::AssetLoadException If it is neither, or another path has the same id.
    core::asset::AssetId load(const std::filesystem::path& path);
    /// @brief Gives a name to heights made by the game. The name's heights are replaced if it had some; the bodies
    /// already made keep theirs.
    /// @return Its id, that of the name.
    /// @throws core::asset::exceptions::AssetLoadException If there are fewer than 2 columns or rows, more than
    /// kMaxHeightFieldSide, or not columns * rows finite heights, or if another name has the same id.
    core::asset::AssetId add(std::string_view name, ColliderHeights heights);

    /// @return The entry of @p id, as it is; null if it was never asked for.
    [[nodiscard]] const Entry* get(core::asset::AssetId id) const;
    /// @brief Reads the file of @p id if it is still queued: once loaded or failed, an entry stays as it is.
    /// @return Its entry; null if it was never asked for.
    const Entry* read(core::asset::AssetId id);

  private:
    /// @return The id of @p name, once checked that no other name has it.
    [[nodiscard]] core::asset::AssetId idOf(const std::string& name) const;

    std::shared_ptr<const core::vfs::FileSource> _source;      ///< Where files are read.
    std::unordered_map<core::asset::AssetId, Entry> _entries;  ///< By id.
};

AYLO_ECS_RESOURCE(ColliderAssets, "aylo.ColliderAssets");

/// @brief Reads the heights of an encoded image (PNG, JPEG, BMP, TGA): one sample per pixel, black is 0 and white 1.
/// @param name Names the image in errors.
/// @throws core::asset::exceptions::AssetLoadException If the bytes are not such an image, or it is smaller than 2x2
/// or larger than kMaxHeightFieldSide on a side.
[[nodiscard]] AYLO_PLUGIN_PHYSICS_API ColliderHeights decodeHeights(std::string_view name,
                                                                    std::span<const std::byte> encoded);

}  // namespace aylo::plugins::physics
