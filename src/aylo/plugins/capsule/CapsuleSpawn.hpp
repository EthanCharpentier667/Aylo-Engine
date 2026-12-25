/*
** EPITECH PROJECT, 2026
** aylo
** File description:
** CapsuleSpawn
*/

#pragma once

#include <cstdint>
#include <span>

#include "aylo/ecs/command/Commands.hpp"
#include "aylo/ecs/entity/Entity.hpp"
#include "plugins/capsule/Capsule.hpp"
#include "plugins/capsule/CapsuleInstance.hpp"
#include "plugins/capsule/Export.hpp"

namespace aylo::plugins::capsule {
class Capsules;
struct LoadedCapsule;

/// @brief Records spawning a capsule: one entity per node of this side, each a copy of its values (the server-only or
/// client-only ones left out on the other side), parented to its parent node's entity; a CapsuleInstance on the root.
/// On the server, the root and the nodes the clients need (detail::isSent()) also get a SpawnedCapsule, so the clients
/// spawn their client part (spawnClientPart()); standalone, only the root does.
/// @details The entities are reserved at once; their components are added when the commands are applied. A system
/// spawns with its Commands and a read of the Capsules resource:
/// @code
/// void spawnWave(aylo::ecs::Commands& commands, aylo::ecs::Res<aylo::plugins::capsule::Capsules> capsules) {
///     aylo::plugins::capsule::spawnCapsule(commands, *capsules, bydoId)
///         .patch<Transform2D>([](Transform2D& transform) { transform.position = {820.F, 140.F}; });
/// }
/// @endcode
/// @return The root's commands, to add more components to it or patch the capsule's.
/// @throws exceptions::CapsuleException When no capsule has this id, or one it instances is missing or contains itself;
/// nothing is recorded then.
AYLO_PLUGIN_CAPSULE_API ecs::Commands::EntityCommands spawnCapsule(ecs::Commands& commands, const Capsules& capsules,
                                                                   CapsuleId id);

/// @brief Records spawning, into the entity of a node the server spawned and replicated to this client, the part of the
/// node the server cannot send: its values of the components that are not replicated (its transform, its sprite), its
/// `side=client` children with their subtrees, its Name, and a CapsuleInstance on a capsule's root. Its replicated
/// components, and its `server` and `both` children, are the server's: they come through replication, each child with a
/// SpawnedCapsule of its own.
/// @details The system `aylo.Capsule.SpawnReplicated` calls it for each entity that arrives with a SpawnedCapsule.
/// @param entity The node's entity on this client.
/// @param node The index of the node in the capsule; 0 for its root.
/// @throws exceptions::CapsuleException As spawnCapsule(), or when the capsule has no such node; nothing is recorded
/// then.
AYLO_PLUGIN_CAPSULE_API void spawnClientPart(ecs::Commands& commands, const Capsules& capsules, ecs::Entity entity,
                                             CapsuleId id, std::uint32_t node = 0);

/// @brief Records switching to a capsule: despawns the root `loaded` names (the level being played, if any and alive),
/// spawns the capsule (as spawnCapsule(), but every side loads its own copy: CapsuleInstance::shared) and makes
/// `loaded` name it. Entities outside the old capsule's tree stay.
/// @return The new root's commands.
/// @throws exceptions::CapsuleException As spawnCapsule(); nothing is recorded and `loaded` is unchanged then.
AYLO_PLUGIN_CAPSULE_API ecs::Commands::EntityCommands loadCapsule(ecs::Commands& commands, const Capsules& capsules,
                                                                  LoadedCapsule& loaded, CapsuleId id);

/// @brief Records respawning a capsule from its current version into the same root entity (after Capsules::define()):
/// despawns the root's children, adds the capsule's root values again (replacing those it has), spawns the children
/// again, and updates its CapsuleInstance. The root's other components stay; children the game parented to the root
/// go too.
/// @details A nested root is reloaded from its own capsule: the outer node's values on it are replaced, so the hot
/// reload reloads a nested root through the outermost capsule it belongs to.
/// @param children The root's children now, despawned first.
/// @throws exceptions::CapsuleException When the capsule cannot be spawned; nothing is recorded then.
AYLO_PLUGIN_CAPSULE_API void reloadCapsule(ecs::Commands& commands, const Capsules& capsules, ecs::Entity root,
                                           const CapsuleInstance& instance, std::span<const ecs::Entity> children);
}  // namespace aylo::plugins::capsule
