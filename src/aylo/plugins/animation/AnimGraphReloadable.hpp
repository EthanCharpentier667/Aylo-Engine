/*
** EPITECH PROJECT, 2026
** aylo
** File description:
** AnimGraphReloadable
*/

#pragma once

#include <filesystem>
#include <string_view>
#include <vector>

#include "aylo/core/reload/ChangeSet.hpp"
#include "aylo/core/reload/ReloadOutcome.hpp"
#include "aylo/core/reload/Reloadable.hpp"
#include "plugins/animation/Export.hpp"

namespace aylo::plugins::animation {

class AnimGraphAssets;

/// @brief Follows the animation graph files of a game for the HotReloader: a `.animgraph` the game loaded, edited
/// anywhere in its assets, is read again (AnimGraphAssets::reload()); the animators using it keep their state when
/// the new graph still has it, and enter its first state otherwise.
/// @details A file that cannot be read keeps the last version of its graph, and the reload is reported as failed.
/// The AnimationPlugin adds one when hot reload is on.
class AYLO_PLUGIN_ANIMATION_API AnimGraphReloadable : public core::reload::Reloadable {
  public:
    /// @param graphs The game's animation graphs; must outlive this.
    /// @param assetDirectory The game's assets, relative to the HotReloader's root.
    AnimGraphReloadable(AnimGraphAssets* graphs, std::filesystem::path assetDirectory);
    ~AnimGraphReloadable() override = default;
    AnimGraphReloadable(const AnimGraphReloadable& other) = default;
    AnimGraphReloadable& operator=(const AnimGraphReloadable& other) = default;
    AnimGraphReloadable(AnimGraphReloadable&& other) noexcept = default;
    AnimGraphReloadable& operator=(AnimGraphReloadable&& other) noexcept = default;

    /// @return "animation graphs".
    [[nodiscard]] std::string_view name() const noexcept override;
    /// @return The game's assets, `.animgraph` files only.
    [[nodiscard]] std::vector<core::reload::WatchedPath> watched() const override;
    /// @brief Reads again the graphs whose file changed.
    [[nodiscard]] core::reload::ReloadOutcome reload(const core::reload::ChangeSet& changes) override;

  private:
    AnimGraphAssets* _graphs{nullptr};  ///< The game's graphs.
    std::filesystem::path _assets;      ///< What the changed paths start with.
};

}  // namespace aylo::plugins::animation
