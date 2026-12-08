/*
** EPITECH PROJECT, 2026
** aylo
** File description:
** ParticleEffectAssets
*/

#pragma once

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <map>
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

#include "aylo/ecs/resource/ResourceTraits.hpp"
#include "core/asset/AssetId.hpp"
#include "core/asset/AssetStore.hpp"
#include "core/vfs/FileSource.hpp"
#include "plugins/particle/Export.hpp"
#include "plugins/particle/IParticleEffectLoader.hpp"
#include "plugins/particle/ParticleEffect.hpp"

namespace aylo::plugins::particle {

/// @brief The particle effects, as the ECS resource "aylo.ParticleEffectAssets" the ParticlePlugin inserts: effects
/// built in C++ are added under a name, effect files are read by the loader registered for their extension, and
/// ParticleEmitter components keep the id either gives.
///
/// @details Every effect is checked (contract::renderer::validate()) before it is stored. A file that cannot be read,
/// has no loader or describes an invalid effect is recorded as failed, with the reason, which is also printed: one
/// broken effect does not stop the game. The ParticlePlugin registers the loader of `.particles` files
/// (ParticleFile.hpp); effects are also built in C++, or by scripts with the `engine.assets.particle` setup form
/// (ParticleCalls.hpp).
/// @code
/// aylo::plugins::particle::ParticleEffect sparks;
/// sparks.desc.bursts.push_back({.count = 32});
/// sparks.desc.speed = {.min = 80.0F, .max = 160.0F};
/// sparks.texture = textures->load("assets/particles/spark.png");
/// const aylo::core::asset::AssetId id = effects->add("sparks", std::move(sparks));
/// @endcode
class AYLO_PLUGIN_PARTICLE_API ParticleEffectAssets {
  public:
    /// @brief One effect: its file (or the name it was added under), the effect (nothing if it failed) and why.
    using Entry = core::asset::AssetStore<ParticleEffect>::Entry;

    ParticleEffectAssets() = default;
    ~ParticleEffectAssets() = default;
    ParticleEffectAssets(const ParticleEffectAssets& other) = delete;
    ParticleEffectAssets& operator=(const ParticleEffectAssets& other) = delete;
    ParticleEffectAssets(ParticleEffectAssets&& other) noexcept = default;
    ParticleEffectAssets& operator=(ParticleEffectAssets&& other) noexcept = default;

    /// @brief Sets where the files are read; a path that leaves it fails (core::asset::resolveAssetPath()).
    /// @param directory The assets' directory; empty: the working directory, unchecked.
    void setDirectory(std::filesystem::path directory);

    /// @brief Sets where the files are read: the game's folder or its pack (plugins::assetSourceOf()).
    /// @param source The files; null: the working directory, unchecked.
    void setSource(std::shared_ptr<const core::vfs::FileSource> source);

    /// @return The number of effects known, read or failed.
    [[nodiscard]] std::size_t getCount() const noexcept;

    /// @brief Registers @p loader for the files whose extension is @p extension, replacing any previous one.
    /// @param extension With its dot, as std::filesystem::path::extension() gives it: ".luau".
    /// @throws std::invalid_argument If @p extension does not start with a dot, or @p loader is null.
    void addLoader(std::string extension, std::unique_ptr<IParticleEffectLoader> loader);

    /// @return The extensions a loader is registered for, sorted.
    [[nodiscard]] std::vector<std::string> getLoaderExtensions() const;

    /// @brief Reads the file at @p path with the loader of its extension, then validates the effect.
    /// @return Its id (AssetId::fromPath()), at once, even if it failed. Asking twice gives the first one.
    /// @throws core::asset::exceptions::AssetLoadException If another path already has this id (a hash collision).
    core::asset::AssetId load(const std::filesystem::path& path);

    /// @brief Reads the file at @p path again with the loader of its extension: the effect replaces the one known (the
    /// emitters playing it restart, getVersion()), or is recorded if the file had failed or was not loaded yet. For hot
    /// reload and the editor.
    /// @return Its id.
    /// @throws std::exception (any) Naming the file and saying why it cannot be read: no loader, the loader's error,
    /// an invalid effect. The effect known stays as it was.
    core::asset::AssetId reload(const std::filesystem::path& path);

    /// @brief Adds an effect built in code, known by @p name.
    /// @return Its id (AssetId::fromPath(name)). Adding a name twice keeps the first effect.
    /// @throws contract::renderer::exceptions::ParticleException If @p effect is invalid: a mistake in the code that
    /// built it.
    /// @throws core::asset::exceptions::AssetLoadException If another name already has this id (a hash collision).
    core::asset::AssetId add(const std::string& name, ParticleEffect effect);

    /// @return The ids of every effect known, read or failed, in no order.
    [[nodiscard]] std::vector<core::asset::AssetId> getIds() const;

    /// @brief Replaces the effect @p id names, for a tool that edits it (the editor): the emitters playing it restart
    /// with the new one at their next frame (getVersion()).
    /// @throws contract::renderer::exceptions::ParticleException If @p effect is invalid; nothing changes then.
    /// @throws std::invalid_argument If no effect has this id, or it failed.
    void replace(core::asset::AssetId id, ParticleEffect effect);

    /// @return How many times the effect @p id names was replaced: 0 until then, and for an unknown id.
    [[nodiscard]] std::uint32_t getVersion(core::asset::AssetId id) const noexcept;

    /// @return The effect @p id names, or nullptr if it is unknown or failed.
    [[nodiscard]] const ParticleEffect* get(core::asset::AssetId id) const;

    /// @return The entry of @p id, read or failed, or nullptr if it is unknown.
    [[nodiscard]] const Entry* getEntry(core::asset::AssetId id) const;

    /// @brief Forgets the effect @p id names. Emitters already playing it keep their particles.
    /// @return False, doing nothing, if no effect has this id.
    bool unload(core::asset::AssetId id);

  private:
    core::asset::AssetStore<ParticleEffect> _effects{"ParticleEffect"};  ///< Every effect asked for, by id.
    std::unordered_map<core::asset::AssetId, std::uint32_t> _versions;   ///< replace() calls, by id; none: 0.
    std::map<std::string, std::unique_ptr<IParticleEffectLoader>, std::less<>> _loaders;  ///< By extension.
};
AYLO_ECS_RESOURCE(ParticleEffectAssets, "aylo.ParticleEffectAssets");

}  // namespace aylo::plugins::particle
