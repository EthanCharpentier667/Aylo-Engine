/*
** EPITECH PROJECT, 2026
** aylo
** File description:
** AnimationAssets
*/

#include "plugins/animation/AnimationAssets.hpp"

#include <exception>
#include <filesystem>
#include <format>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include "aylo/model/Clip.hpp"
#include "aylo/model/ModelLoader.hpp"
#include "core/asset/AssetId.hpp"
#include "core/asset/exceptions/AssetExceptions.hpp"
#include "core/vfs/DirectorySource.hpp"
#include "core/vfs/FileSource.hpp"

namespace aylo::plugins::animation {
namespace {
/// @brief Reads @p entry's file from @p source, or records why it cannot be read.
void readEntry(AnimationAssets::Entry& entry, const core::vfs::FileSource& source) {
    try {
        entry.animations = std::make_shared<const model::Animations>(model::loadAnimations(entry.path, source));
        entry.state = AnimationState::kLoaded;
    } catch (const std::exception& error) {
        entry.error = error.what();
        entry.state = AnimationState::kFailed;
    }
}
}  // namespace

void AnimationAssets::setSource(std::shared_ptr<const core::vfs::FileSource> source) { _source = std::move(source); }

core::asset::AssetId AnimationAssets::load(const std::filesystem::path& path) {
    std::string name = path.lexically_normal().generic_string();
    const core::asset::AssetId id = core::asset::AssetId::fromPath(name);
    if (const Entry* known = get(id)) {
        if (known->path != name) {
            throw core::asset::exceptions::AssetLoadException{
                std::format("Animations '{}' have the same id as '{}': rename one of them", name, known->path)};
        }
        return id;
    }
    _entries.emplace(id, Entry{.path = std::move(name)});
    return id;
}

const AnimationAssets::Entry* AnimationAssets::get(core::asset::AssetId id) const {
    const auto found = _entries.find(id);
    return found != _entries.end() ? &found->second : nullptr;
}

const AnimationAssets::Entry* AnimationAssets::read(core::asset::AssetId id) {
    const auto found = _entries.find(id);
    if (found == _entries.end()) {
        return nullptr;
    }
    if (found->second.state == AnimationState::kQueued) {
        if (!_source) {
            _source = std::make_shared<core::vfs::DirectorySource>(std::filesystem::path{});
        }
        readEntry(found->second, *_source);
    }
    return &found->second;
}

std::vector<const AnimationAssets::Entry*> AnimationAssets::readQueued() {
    std::vector<const Entry*> failed;
    for (auto& [id, entry] : _entries) {
        if (entry.state == AnimationState::kQueued && read(id)->state == AnimationState::kFailed) {
            failed.push_back(&entry);
        }
    }
    return failed;
}

}  // namespace aylo::plugins::animation
