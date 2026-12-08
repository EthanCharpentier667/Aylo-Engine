/*
** EPITECH PROJECT, 2026
** aylo
** File description:
** ParticleEffectAssets
*/

#include "plugins/particle/ParticleEffectAssets.hpp"

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <format>
#include <memory>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "aylo/contract/renderer/exceptions/ParticleExceptions.hpp"
#include "aylo/contract/renderer/particle/ParticleSystemDesc.hpp"
#include "core/asset/AssetFiles.hpp"
#include "core/asset/AssetId.hpp"
#include "core/vfs/FileSource.hpp"
#include "plugins/particle/IParticleEffectLoader.hpp"
#include "plugins/particle/ParticleEffect.hpp"

namespace aylo::plugins::particle {

void ParticleEffectAssets::setDirectory(std::filesystem::path directory) {
    _effects.setDirectory(std::move(directory));
}

void ParticleEffectAssets::setSource(std::shared_ptr<const core::vfs::FileSource> source) {
    _effects.setSource(std::move(source));
}

std::size_t ParticleEffectAssets::getCount() const noexcept { return _effects.getCount(); }

void ParticleEffectAssets::addLoader(std::string extension, std::unique_ptr<IParticleEffectLoader> loader) {
    if (extension.size() < 2 || extension.front() != '.') {
        throw std::invalid_argument{
            std::format(R"(Particle effect loader extension '{}' must start with a dot, as ".luau")", extension)};
    }
    if (!loader) {
        throw std::invalid_argument{std::format("Particle effect loader for '{}' is null", extension)};
    }
    _loaders.insert_or_assign(std::move(extension), std::move(loader));
}

std::vector<std::string> ParticleEffectAssets::getLoaderExtensions() const {
    std::vector<std::string> extensions;
    extensions.reserve(_loaders.size());
    for (const auto& [extension, loader] : _loaders) {
        extensions.push_back(extension);
    }
    return extensions;
}

core::asset::AssetId ParticleEffectAssets::load(const std::filesystem::path& path) {
    const std::string extension = path.extension().string();
    const auto found = _loaders.find(extension);
    if (found == _loaders.end()) {
        std::string name = core::asset::normalizePath(path);
        const std::optional<core::asset::AssetId> id = _effects.reserve(name);
        if (!id) {
            return core::asset::AssetId::fromPath(name);
        }
        std::string error = std::format("ParticleEffect '{}': no loader for the extension '{}'", name, extension);
        _effects.fail(*id, std::move(name), std::move(error));
        return *id;
    }
    const IParticleEffectLoader& loader = *found->second;
    return _effects
        .load(path,
              [&loader](std::string_view text, const std::filesystem::path& file) {
                  ParticleEffect effect = loader.load(text, file);
                  try {
                      contract::renderer::validate(effect.desc);
                  } catch (const contract::renderer::exceptions::ParticleException& error) {
                      throw contract::renderer::exceptions::ParticleException{
                          std::format("ParticleEffect '{}': {}", core::asset::normalizePath(file), error.what())};
                  }
                  return effect;
              })
        .id;
}

core::asset::AssetId ParticleEffectAssets::reload(const std::filesystem::path& path) {
    std::string name = core::asset::normalizePath(path);
    const auto found = _loaders.find(path.extension().string());
    if (found == _loaders.end()) {
        throw contract::renderer::exceptions::ParticleException{
            std::format("ParticleEffect '{}': no loader for the extension '{}'", name, path.extension().string())};
    }
    ParticleEffect effect = found->second->load(_effects.getSource().read(name), path);
    try {
        contract::renderer::validate(effect.desc);
    } catch (const contract::renderer::exceptions::ParticleException& error) {
        throw contract::renderer::exceptions::ParticleException{
            std::format("ParticleEffect '{}': {}", name, error.what())};
    }
    const core::asset::AssetId id = core::asset::AssetId::fromPath(name);
    if (_effects.get(id) != nullptr) {
        replace(id, std::move(effect));
        return id;
    }
    static_cast<void>(_effects.unload(id));  // a failed one is read again
    const std::optional<core::asset::AssetId> reserved = _effects.reserve(name);
    static_cast<void>(_effects.store(reserved.value_or(id), std::move(name), std::move(effect)));
    ++_versions[id];
    return id;
}

core::asset::AssetId ParticleEffectAssets::add(const std::string& name, ParticleEffect effect) {
    contract::renderer::validate(effect.desc);
    return _effects.add(name, std::move(effect)).id;
}

std::vector<core::asset::AssetId> ParticleEffectAssets::getIds() const { return _effects.getIds(); }

void ParticleEffectAssets::replace(core::asset::AssetId id, ParticleEffect effect) {
    ParticleEffect* current = _effects.get(id);
    if (current == nullptr) {
        throw std::invalid_argument{"ParticleEffectAssets::replace(): no effect has this id"};
    }
    contract::renderer::validate(effect.desc);
    *current = std::move(effect);
    ++_versions[id];
}

std::uint32_t ParticleEffectAssets::getVersion(core::asset::AssetId id) const noexcept {
    const auto found = _versions.find(id);
    return found != _versions.end() ? found->second : 0;
}

const ParticleEffect* ParticleEffectAssets::get(core::asset::AssetId id) const { return _effects.get(id); }

const ParticleEffectAssets::Entry* ParticleEffectAssets::getEntry(core::asset::AssetId id) const {
    return _effects.getEntry(id);
}

bool ParticleEffectAssets::unload(core::asset::AssetId id) { return _effects.unload(id); }

}  // namespace aylo::plugins::particle
