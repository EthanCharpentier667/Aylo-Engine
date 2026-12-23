/*
** EPITECH PROJECT, 2026
** aylo
** File description:
** AnimGraphReloadable
*/

#include "plugins/animation/AnimGraphReloadable.hpp"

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
#include "plugins/animation/AnimGraph.hpp"
#include "plugins/animation/AnimGraphAssets.hpp"

namespace aylo::plugins::animation {

AnimGraphReloadable::AnimGraphReloadable(AnimGraphAssets* graphs, std::filesystem::path assetDirectory)
    : _graphs{graphs}, _assets{std::move(assetDirectory)} {}

std::string_view AnimGraphReloadable::name() const noexcept { return "animation graphs"; }

std::vector<core::reload::WatchedPath> AnimGraphReloadable::watched() const {
    return {core::reload::WatchedPath{.path = _assets, .extensions = {std::string{kAnimGraphExtension}}}};
}

core::reload::ReloadOutcome AnimGraphReloadable::reload(const core::reload::ChangeSet& changes) {
    std::vector<std::string> done;
    std::vector<std::string> failed;
    const auto reloadAll = [&](const std::vector<std::string>& files) {
        for (const std::string& file : files) {
            const std::filesystem::path path = std::filesystem::path{file}.lexically_relative(_assets);
            if (_graphs->get(core::asset::AssetId::fromPath(path.generic_string())) == nullptr) {
                continue;  // the game did not load it
            }
            try {
                static_cast<void>(_graphs->reload(path));
                done.push_back(std::format("animation graph {}", path.generic_string()));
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

}  // namespace aylo::plugins::animation
