/*
** EPITECH PROJECT, 2026
** aylo
** File description:
** ParticleReloadable
*/

#pragma once

#include <filesystem>
#include <string_view>
#include <vector>

#include "aylo/core/reload/ChangeSet.hpp"
#include "aylo/core/reload/ReloadOutcome.hpp"
#include "aylo/core/reload/Reloadable.hpp"
#include "plugins/particle/Export.hpp"

namespace aylo::plugins::particle {

class ParticleEffectAssets;

/// @brief Follows the particle effect files of a game for the HotReloader: a `.particles` the game loaded, edited
/// anywhere in its assets, is read again (ParticleEffectAssets::reload()), and the emitters playing it restart with it.
/// @details A file that cannot be read keeps the last version of its effect, and the reload is reported as failed.
/// The ParticlePlugin adds one when hot reload is on.
class AYLO_PLUGIN_PARTICLE_API ParticleReloadable : public core::reload::Reloadable {
  public:
    /// @param effects The game's effects; must outlive this.
    /// @param assetDirectory The game's assets, relative to the HotReloader's root.
    ParticleReloadable(ParticleEffectAssets* effects, std::filesystem::path assetDirectory);
    ~ParticleReloadable() override = default;
    ParticleReloadable(const ParticleReloadable& other) = default;
    ParticleReloadable& operator=(const ParticleReloadable& other) = default;
    ParticleReloadable(ParticleReloadable&& other) noexcept = default;
    ParticleReloadable& operator=(ParticleReloadable&& other) noexcept = default;

    /// @return "particles".
    [[nodiscard]] std::string_view name() const noexcept override;
    /// @return The game's assets, `.particles` files only.
    [[nodiscard]] std::vector<core::reload::WatchedPath> watched() const override;
    /// @brief Reads again the effects whose file changed.
    [[nodiscard]] core::reload::ReloadOutcome reload(const core::reload::ChangeSet& changes) override;

  private:
    ParticleEffectAssets* _effects{nullptr};  ///< The game's effects.
    std::filesystem::path _assets;            ///< What the changed paths start with.
};

}  // namespace aylo::plugins::particle
