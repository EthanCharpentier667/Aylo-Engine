/*
** EPITECH PROJECT, 2026
** aylo
** File description:
** CapsuleSpawner
*/

#pragma once

#include <cstdint>

#include "aylo/ecs/command/Commands.hpp"
#include "aylo/ecs/entity/Entity.hpp"
#include "plugins/capsule/Capsule.hpp"
#include "plugins/capsule/Export.hpp"

namespace aylo::plugins::capsule {
class Capsules;
}  // namespace aylo::plugins::capsule

namespace aylo::plugins::capsule::detail {
/// @brief How spawnTree() spawns a capsule.
struct TreeSpawn {
    ecs::Entity entity;     ///< An existing entity to spawn `node` into (a reload), or the null entity for a new one.
    std::uint32_t node{0};  ///< The node to spawn, with its subtree: 0, the whole capsule, but for a client part.
    bool nested{false};     ///< Another capsule spawns this one as a node.
    bool shared{false};     ///< Every side spawns its own copy (CapsuleInstance::shared).
    /// `entity` is a node the server spawned, on a client: it gets only its values of components that are not
    /// replicated, and only its `side=client` children are spawned (with their subtrees, as usual); the others are the
    /// server's, and come through replication.
    bool clientPart{false};
};

/// @brief Checks that a spawn of `capsule` from `node` on the registry's side can go through: it has the node, every
/// instance it spawns exists and none contains itself. A spawn checks first, so it records everything or nothing.
/// @throws exceptions::CapsuleException Naming the capsule, the node and the missing or repeated capsule.
AYLO_PLUGIN_CAPSULE_API void checkCapsule(const Capsules& capsules, const Capsule& capsule, std::uint32_t node = 0);

/// @brief Records the spawn of `capsule`'s nodes in order: a node of the other side is skipped with its subtree; a node
/// is a new entity, or the root its instance spawns; its kept values are added (over an instanced root's); it is
/// parented to its parent's entity. The root gets a CapsuleInstance last. On a server, a node under the root that the
/// clients need (isSent()) and have no copy of gets a SpawnedCapsule; the root's is the caller's.
/// @return The entity of `spawn.node`.
/// @pre checkCapsule() passed for `spawn.node`.
AYLO_PLUGIN_CAPSULE_API ecs::Entity spawnTree(const Capsules& capsules, const Capsule& capsule, ecs::Commands& commands,
                                              const TreeSpawn& spawn);

/// @return Whether the clients need the root of `capsule`, spawned by a server: it has a replicated component (its own,
/// or the root's of the capsule it instances), a `side=client` child, or a child they need for the same reasons.
[[nodiscard]] AYLO_PLUGIN_CAPSULE_API bool isSent(const Capsules& capsules, const Capsule& capsule);
}  // namespace aylo::plugins::capsule::detail
