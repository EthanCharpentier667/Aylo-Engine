/*
** EPITECH PROJECT, 2026
** aylo
** File description:
** AnimationAssets
*/

#pragma once

#include <cstdint>
#include <filesystem>
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

#include "aylo/ecs/resource/ResourceTraits.hpp"
#include "core/asset/AssetId.hpp"
#include "core/vfs/FileSource.hpp"
#include "plugins/animation/Export.hpp"

namespace aylo::model {
struct Animations;
}  // namespace aylo::model

namespace aylo::plugins::animation {

/// @brief Where a file of animations is in its loading.
enum class AnimationState : std::uint8_t {
    kQueued,  ///< Asked for, its file not read yet.
    kLoaded,  ///< Read: its skeleton and clips are there.
    kFailed,  ///< Could not be read; the entry says why.
};

/// @brief The skeletons and clips of the model files, as the ECS resource "aylo.AnimationAssets" the AnimationPlugin
/// inserts, on the server and the client: a script or a system asks for a file by path (engine.assets.animations) and
/// gets its AssetId at once; the file is read on first use, or by the plugin's system at the next frame.
/// @details No renderer is needed: the server reads the same files, to evaluate the poses (decision A3 of
/// docs/animation/design.md). A file is read once per path.
class AYLO_PLUGIN_ANIMATION_API AnimationAssets {
  public:
    /// @brief One file of animations.
    struct Entry {
        std::string path;                                           ///< Its file, from the assets folder.
        AnimationState state{AnimationState::kQueued};              ///< Where it is in its loading.
        std::shared_ptr<const aylo::model::Animations> animations;  ///< Its skeleton and clips, once read.
        std::string error;                                          ///< Why it failed to load.
    };

    AnimationAssets() = default;
    ~AnimationAssets() = default;
    AnimationAssets(const AnimationAssets& other) = delete;
    AnimationAssets& operator=(const AnimationAssets& other) = delete;
    AnimationAssets(AnimationAssets&& other) noexcept = default;
    AnimationAssets& operator=(AnimationAssets&& other) noexcept = default;

    /// @brief Sets where the files are read: the game's folder or its pack (plugins::assetSourceOf()).
    void setSource(std::shared_ptr<const core::vfs::FileSource> source);

    /// @brief Asks for the model file at @p path (glTF `.gltf` or `.glb`, FBX `.fbx`), for its skeleton and clips. A
    /// file with no mesh, holding only an armature and its actions, is fine.
    /// @return Its id: the same for the same path, in every process.
    /// @throws core::asset::exceptions::AssetLoadException If another path has the same id.
    core::asset::AssetId load(const std::filesystem::path& path);

    /// @return The entry of @p id, as it is; null if it was never asked for.
    [[nodiscard]] const Entry* get(core::asset::AssetId id) const;
    /// @brief Reads the file of @p id if it is still queued: once loaded or failed, an entry stays as it is.
    /// @return Its entry; null if it was never asked for.
    const Entry* read(core::asset::AssetId id);
    /// @brief Reads every queued file.
    /// @return The entries that failed to be read by this call, to report.
    std::vector<const Entry*> readQueued();

  private:
    std::shared_ptr<const core::vfs::FileSource> _source;      ///< Where files are read.
    std::unordered_map<core::asset::AssetId, Entry> _entries;  ///< By id.
};

AYLO_ECS_RESOURCE(AnimationAssets, "aylo.AnimationAssets");
}  // namespace aylo::plugins::animation
