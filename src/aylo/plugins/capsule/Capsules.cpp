/*
** EPITECH PROJECT, 2026
** aylo
** File description:
** Capsules
*/

#include "Capsules.hpp"

#include <algorithm>
#include <cstddef>
#include <exception>
#include <format>
#include <iostream>
#include <string>
#include <string_view>
#include <unordered_map>
#include <utility>
#include <vector>

#include "aylo/ecs/resource/Resources.hpp"
#include "aylo/ecs/schedule/RunMode.hpp"
#include "aylo/ecs/system/Side.hpp"
#include "aylo/ecs/type/TypeInfo.hpp"
#include "core/asset/AssetFiles.hpp"
#include "core/asset/AssetId.hpp"
#include "plugins/AssetLoaders.hpp"
#include "plugins/capsule/Capsule.hpp"
#include "plugins/capsule/exceptions/CapsuleException.hpp"

namespace aylo::plugins::capsule {
void Capsules::setRunMode(ecs::RunMode mode) noexcept { _mode = mode; }

std::size_t Capsules::getCount() const noexcept { return _capsules.size(); }

std::vector<const Capsule*> Capsules::list() const {
    std::vector<const Capsule*> all;
    all.reserve(_capsules.size());
    for (const auto& [id, capsule] : _capsules) {
        all.push_back(&capsule);
    }
    std::ranges::sort(all, {}, &Capsule::getPath);
    return all;
}

Capsule& Capsules::define(Capsule capsule) {
    const auto found = _capsules.find(capsule.getId());
    if (found == _capsules.end()) {
        const CapsuleId id = capsule.getId();
        return _capsules.try_emplace(id, std::move(capsule)).first->second;
    }
    Capsule& stored = found->second;
    if (stored.getPath() != capsule.getPath()) {
        throw exceptions::CapsuleException{std::format("Capsule '{}' has the same id as '{}': rename one of them",
                                                       capsule.getPath(), stored.getPath())};
    }
    stored._nodes = std::move(capsule._nodes);
    ++stored._version;
    return stored;
}

const Capsule* Capsules::find(CapsuleId id) const noexcept {
    const auto found = _capsules.find(id);
    return found != _capsules.end() ? &found->second : nullptr;
}

const Capsule* Capsules::find(std::string_view path) const {
    const std::string normalized = core::asset::normalizePath(path);
    const Capsule* capsule = find(CapsuleId::fromPath(normalized));
    return capsule != nullptr && capsule->getPath() == normalized ? capsule : nullptr;
}

Capsule& Capsules::edit(CapsuleId id) {
    const auto found = _capsules.find(id);
    if (found == _capsules.end()) {
        throw exceptions::CapsuleException{std::format("No capsule has the id {:#x}", id.value)};
    }
    return found->second;
}

const std::unordered_map<core::asset::AssetId, std::string>& Capsules::getAssetPaths() const noexcept {
    return _assetPaths;
}

void Capsules::rememberAssetPath(core::asset::AssetId id, std::string path) {
    _assetPaths.insert_or_assign(id, std::move(path));
}

void Capsules::forgetAssetPath(core::asset::AssetId id) { _assetPaths.erase(id); }

const std::string* Capsules::findAssetPath(core::asset::AssetId id) const noexcept {
    const auto found = _assetPaths.find(id);
    return found != _assetPaths.end() ? &found->second : nullptr;
}

bool Capsules::loads(ecs::Side side) const noexcept { return ecs::runsIn(side, _mode); }

bool Capsules::keeps(ecs::Presence presence) const noexcept {
    switch (presence) {
        case ecs::Presence::kServerOnly:
            return _mode != ecs::RunMode::kClient;
        case ecs::Presence::kClientOnly:
            return _mode != ecs::RunMode::kServer;
        case ecs::Presence::kBoth:
            break;
    }
    return true;
}
void loadNamedAssets(const Capsules& capsules, const ecs::Resources& resources) {
    const auto* loaders = resources.get<AssetLoaders>();
    if (loaders == nullptr) {
        return;
    }
    for (const auto& [id, path] : capsules.getAssetPaths()) {
        try {
            static_cast<void>(loaders->load(path));
        } catch (const std::exception& error) {
            std::cerr << std::format("[capsule] '{}', named in a capsule file, cannot be loaded: {}\n", path,
                                     error.what());
        }
    }
}
}  // namespace aylo::plugins::capsule
