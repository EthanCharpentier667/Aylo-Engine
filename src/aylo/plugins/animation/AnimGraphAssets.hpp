/*
** EPITECH PROJECT, 2026
** aylo
** File description:
** AnimGraphAssets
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
#include "plugins/animation/AnimGraph.hpp"
#include "plugins/animation/AnimationAssets.hpp"
#include "plugins/animation/Export.hpp"

namespace aylo::plugins::animation {

/// @brief The animation graphs of a game, as the ECS resource "aylo.AnimGraphAssets" the AnimationPlugin inserts on
/// both sides: a script asks for a `.animgraph` by path (engine.assets.animgraph) and gets its id at once; the file is
/// read on first use, or by the plugin's system at the next frame, and again when it changes (hot reload).
class AYLO_PLUGIN_ANIMATION_API AnimGraphAssets {
  public:
    /// @brief One graph file.
    struct Entry {
        std::string path;                               ///< Its file, from the assets folder.
        AnimationState state{AnimationState::kQueued};  ///< Where it is in its loading.
        std::shared_ptr<const AnimGraph> graph;  ///< The graph, once read; the last good one after a failed reload.
        std::string error;                       ///< Why it could not be read.
        std::uint32_t version = 0;               ///< How many times replace() or reload() gave it a new graph.
    };

    AnimGraphAssets() = default;
    ~AnimGraphAssets() = default;
    AnimGraphAssets(const AnimGraphAssets& other) = delete;
    AnimGraphAssets& operator=(const AnimGraphAssets& other) = delete;
    AnimGraphAssets(AnimGraphAssets&& other) noexcept = default;
    AnimGraphAssets& operator=(AnimGraphAssets&& other) noexcept = default;

    /// @brief Sets where the files are read: the game's folder or its pack (plugins::assetSourceOf()).
    void setSource(std::shared_ptr<const core::vfs::FileSource> source);

    /// @brief Asks for the graph file at @p path.
    /// @return Its id: the same for the same path, in every process.
    /// @throws core::asset::exceptions::AssetLoadException If another path has the same id.
    core::asset::AssetId load(const std::filesystem::path& path);
    /// @return The entry of @p id, as it is; null if it was never asked for.
    [[nodiscard]] const Entry* get(core::asset::AssetId id) const;
    /// @brief Reads the file of @p id if it is still queued.
    /// @return Its entry; null if it was never asked for.
    const Entry* read(core::asset::AssetId id);
    /// @brief Reads every queued file.
    /// @return The entries that failed to be read by this call, to report.
    std::vector<const Entry*> readQueued();
    /// @brief Reads the file of @p path again, if it was asked for and is not ahead of its file (setUnsaved()). A file
    /// that cannot be read keeps its last graph.
    /// @return Whether it has a new graph: false too when the file says what the graph is already, as after an editor
    /// saved it.
    /// @throws exceptions::AnimGraphException Or core::vfs errors, when the file cannot be read.
    bool reload(const std::filesystem::path& path);

    /// @brief Puts @p graph in place of the graph of @p id, as an editor does while it edits the file: the animators
    /// running it follow at once, and the file is left as it is.
    /// @return Whether @p id was asked for.
    bool replace(core::asset::AssetId id, AnimGraph graph);

    /// @brief Says which graphs an editor changed and did not save: reload() leaves them, whatever their file says.
    void setUnsaved(std::vector<core::asset::AssetId> graphs);

  private:
    std::shared_ptr<const core::vfs::FileSource> _source;      ///< Where files are read.
    std::unordered_map<core::asset::AssetId, Entry> _entries;  ///< By id.
    std::vector<core::asset::AssetId> _unsaved;                ///< The graphs ahead of their file (setUnsaved()).
};
AYLO_ECS_RESOURCE(AnimGraphAssets, "aylo.AnimGraphAssets");

}  // namespace aylo::plugins::animation
