/*
** EPITECH PROJECT, 2026
** aylo
** File description:
** ParticleReloadable
*/

#include "plugins/particle/ParticleReloadable.hpp"

#include <exception>
#include <filesystem>
#include <format>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "aylo/core/reload/ChangeSet.hpp"
#include "aylo/core/reload/ReloadOutcome.hpp"
#include "aylo/core/reload/Reloadable.hpp"
#include "core/asset/AssetId.hpp"
#include "plugins/particle/ParticleEffectAssets.hpp"
#include "plugins/particle/ParticleFile.hpp"

namespace aylo::plugins::particle {

ParticleReloadable::ParticleReloadable(ParticleEffectAssets* effects, std::filesystem::path assetDirectory)
    : _effects{effects}, _assets{std::move(assetDirectory)} {}

std::string_view ParticleReloadable::name() const noexcept { return "particles"; }

std::vector<core::reload::WatchedPath> ParticleReloadable::watched() const {
    return {core::reload::WatchedPath{.path = _assets, .extensions = {std::string{kParticleExtension}}}};
}

core::reload::ReloadOutcome ParticleReloadable::reload(const core::reload::ChangeSet& changes) {
    std::vector<std::string> done;
    std::vector<std::string> failed;
    const auto reloadAll = [&](const std::vector<std::string>& files) {
        for (const std::string& file : files) {
            const std::filesystem::path path = std::filesystem::path{file}.lexically_relative(_assets);
            if (_effects->getEntry(core::asset::AssetId::fromPath(path.generic_string())) == nullptr) {
                continue;  // the game did not load it
            }
            try {
                static_cast<void>(_effects->reload(path));
                done.push_back(std::format("particles {}", path.generic_string()));
            } catch (const std::exception& error) {
                failed.emplace_back(error.what());
            }
        }
    };
    reloadAll(changes.added);
    reloadAll(changes.modified);
    if (!failed.empty()) {
        std::string reasons;
        for (const std::string& reason : failed) {
            reasons += std::format("{}{}", reasons.empty() ? "" : "; ", reason);
        }
        return core::reload::ReloadOutcome::failed(std::format("{} (the last version is kept)", reasons));
    }
    return core::reload::ReloadOutcome::applied(std::move(done));
}

}  // namespace aylo::plugins::particle
