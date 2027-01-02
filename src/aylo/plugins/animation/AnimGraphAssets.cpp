/*
** EPITECH PROJECT, 2026
** aylo
** File description:
** AnimGraphAssets
*/

#include "plugins/animation/AnimGraphAssets.hpp"

#include <algorithm>
#include <exception>
#include <filesystem>
#include <format>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include "core/asset/AssetId.hpp"
#include "core/asset/exceptions/AssetExceptions.hpp"
#include "core/vfs/DirectorySource.hpp"
#include "core/vfs/FileSource.hpp"
#include "plugins/animation/AnimGraph.hpp"
#include "plugins/animation/AnimationAssets.hpp"

namespace aylo::plugins::animation {
namespace {
/// @return The graph of @p path, read from @p source.
std::shared_ptr<const AnimGraph> readGraph(const std::string& path, const core::vfs::FileSource& source) {
    return std::make_shared<const AnimGraph>(readAnimGraph(source.read(path), path));
}
}  // namespace

void AnimGraphAssets::setSource(std::shared_ptr<const core::vfs::FileSource> source) { _source = std::move(source); }

core::asset::AssetId AnimGraphAssets::load(const std::filesystem::path& path) {
    std::string name = path.lexically_normal().generic_string();
    const core::asset::AssetId id = core::asset::AssetId::fromPath(name);
    if (const Entry* known = get(id)) {
        if (known->path != name) {
            throw core::asset::exceptions::AssetLoadException{
                std::format("Animation graph '{}' has the same id as '{}': rename one of them", name, known->path)};
        }
        return id;
    }
    _entries.emplace(id, Entry{.path = std::move(name)});
    return id;
}

const AnimGraphAssets::Entry* AnimGraphAssets::get(core::asset::AssetId id) const {
    const auto found = _entries.find(id);
    return found != _entries.end() ? &found->second : nullptr;
}

const AnimGraphAssets::Entry* AnimGraphAssets::read(core::asset::AssetId id) {
    const auto found = _entries.find(id);
    if (found == _entries.end()) {
        return nullptr;
    }
    Entry& entry = found->second;
    if (entry.state == AnimationState::kQueued) {
        if (!_source) {
            _source = std::make_shared<core::vfs::DirectorySource>(std::filesystem::path{});
        }
        try {
            entry.graph = readGraph(entry.path, *_source);
            entry.state = AnimationState::kLoaded;
        } catch (const std::exception& error) {
            entry.error = std::format("Animation graph '{}': {}", entry.path, error.what());
            entry.state = AnimationState::kFailed;
        }
    }
    return &entry;
}

std::vector<const AnimGraphAssets::Entry*> AnimGraphAssets::readQueued() {
    std::vector<const Entry*> failed;
    for (auto& [id, entry] : _entries) {
        if (entry.state == AnimationState::kQueued && read(id)->state == AnimationState::kFailed) {
            failed.push_back(&entry);
        }
    }
    return failed;
}

bool AnimGraphAssets::reload(const std::filesystem::path& path) {
    const auto found = _entries.find(core::asset::AssetId::fromPath(path.lexically_normal().generic_string()));
    if (found == _entries.end()) {
        return false;
    }
    if (std::ranges::find(_unsaved, found->first) != _unsaved.end()) {
        return false;
    }
    Entry& entry = found->second;
    if (!_source) {
        _source = std::make_shared<core::vfs::DirectorySource>(std::filesystem::path{});
    }
    std::shared_ptr<const AnimGraph> read = readGraph(entry.path, *_source);  // throws when the file is broken
    if (entry.graph && writeAnimGraph(*read) == writeAnimGraph(*entry.graph)) {
        return false;
    }
    entry.graph = std::move(read);
    entry.state = AnimationState::kLoaded;
    entry.error.clear();
    ++entry.version;
    return true;
}

bool AnimGraphAssets::replace(core::asset::AssetId id, AnimGraph graph) {
    const auto found = _entries.find(id);
    if (found == _entries.end()) {
        return false;
    }
    Entry& entry = found->second;
    graph.path = entry.path;
    entry.graph = std::make_shared<const AnimGraph>(std::move(graph));
    entry.state = AnimationState::kLoaded;
    entry.error.clear();
    ++entry.version;
    return true;
}

void AnimGraphAssets::setUnsaved(std::vector<core::asset::AssetId> graphs) { _unsaved = std::move(graphs); }

}  // namespace aylo::plugins::animation
