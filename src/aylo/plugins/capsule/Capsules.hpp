/*
** EPITECH PROJECT, 2026
** aylo
** File description:
** Capsules
*/

#pragma once

#include <cstddef>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

#include "aylo/ecs/resource/ResourceTraits.hpp"
#include "aylo/ecs/resource/Resources.hpp"
#include "aylo/ecs/schedule/RunMode.hpp"
#include "aylo/ecs/system/Side.hpp"
#include "aylo/ecs/type/TypeInfo.hpp"
#include "core/asset/AssetId.hpp"
#include "plugins/capsule/Capsule.hpp"
#include "plugins/capsule/Export.hpp"

namespace aylo::plugins::capsule {
/// @brief The capsules of one world, by id, and the side they are spawned on: the "aylo.Capsules" resource the
/// CapsulePlugin inserts.
/// @details A capsule is built (Capsule::addNode(), Capsule::editNode()), in code or from its file, then defined
/// (define()). Defining it again replaces its nodes and bumps its version, keeping its id and address, so the capsules
/// that instance it stay valid: hot reload. Pointers returned by the lookups stay valid for the registry's lifetime.
/// The run mode (the App's, set by the CapsulePlugin) decides which nodes a spawn creates (loads()) and which
/// components it keeps (keeps()).
class AYLO_PLUGIN_CAPSULE_API Capsules {
  public:
    Capsules() = default;
    ~Capsules() = default;
    Capsules(const Capsules& other) = delete;
    Capsules& operator=(const Capsules& other) = delete;
    Capsules(Capsules&& other) noexcept = default;
    Capsules& operator=(Capsules&& other) noexcept = default;

    /// @brief Sets the side spawns happen on (the CapsulePlugin does, from the App's run mode).
    void setRunMode(ecs::RunMode mode) noexcept;

    /// @return The number of capsules.
    [[nodiscard]] std::size_t getCount() const noexcept;

    /// @return Every capsule, by path: what a tool shows of them (the editor's Behaviours panel).
    [[nodiscard]] std::vector<const Capsule*> list() const;

    /// @brief Adds a capsule, or replaces the nodes of the one with its id and bumps its version, in one step (hot
    /// reload: its address stays; a file that fails to read never reaches it, so the old version stays). Entities
    /// spawned before do not change until they are reloaded.
    /// @return The capsule stored.
    /// @throws exceptions::CapsuleException When its id is another path's (a hash collision); nothing changes then.
    Capsule& define(Capsule capsule);

    /// @return The capsule with this id, or nullptr.
    [[nodiscard]] const Capsule* find(CapsuleId id) const noexcept;

    /// @return The capsule at this path, or nullptr.
    [[nodiscard]] const Capsule* find(std::string_view path) const;

    /// @return The capsule with this id, to change its nodes. Entities spawned before do not change.
    /// @throws exceptions::CapsuleException When no capsule has this id.
    [[nodiscard]] Capsule& edit(CapsuleId id);

    /// @brief Remembers the path an asset id was read from, so a capsule written back names the asset by its path (an
    /// id is a hash: it cannot give the path back).
    void rememberAssetPath(core::asset::AssetId id, std::string path);

    /// @brief Forgets the path of an asset id: its file was renamed or deleted, so it is not to be loaded again.
    void forgetAssetPath(core::asset::AssetId id);

    /// @return The path an asset id was read from, or nullptr if none was remembered.
    [[nodiscard]] const std::string* findAssetPath(core::asset::AssetId id) const noexcept;
    /// @return Every asset path the capsule files named, by its id.
    [[nodiscard]] const std::unordered_map<core::asset::AssetId, std::string>& getAssetPaths() const noexcept;

    /// @return Whether a spawn on this registry's side creates a node of this side (ecs::runsIn()).
    [[nodiscard]] bool loads(ecs::Side side) const noexcept;

    /// @return Whether a spawn on this registry's side keeps a component with this presence: false for a server-only
    /// one on a client, and for a client-only one on a dedicated server.
    [[nodiscard]] bool keeps(ecs::Presence presence) const noexcept;

  private:
    std::unordered_map<CapsuleId, Capsule> _capsules;  ///< Capsules by id; a node-based map keeps their addresses.
    std::unordered_map<core::asset::AssetId, std::string> _assetPaths;  ///< The paths asset ids were read from.
    ecs::RunMode _mode{ecs::RunMode::kStandalone};                      ///< The side spawns happen on.
};

AYLO_ECS_RESOURCE(Capsules, "aylo.Capsules");

/// @brief Has the plugins that load assets (AssetLoaders) load every asset path the capsule files named, so a model,
/// a material or an image a capsule names draws without a script loading it. A path no plugin here loads is skipped
/// (a server has no models); one that fails is reported on the error output and skipped. Loading an asset twice
/// does nothing more.
/// @param capsules What the capsule files were read into.
/// @param resources The world's resources, which hold the AssetLoaders when an asset plugin is there.
AYLO_PLUGIN_CAPSULE_API void loadNamedAssets(const Capsules& capsules, const ecs::Resources& resources);
}  // namespace aylo::plugins::capsule
