/*
** EPITECH PROJECT, 2026
** aylo
** File description:
** SpawnedCapsule
*/

#pragma once

#include <cstdint>

#include "aylo/ecs/component/ComponentRegistry.hpp"
#include "aylo/ecs/component/ComponentTraits.hpp"
#include "aylo/ecs/type/TypeInfo.hpp"
#include "core/asset/AssetId.hpp"
#include "plugins/AssetIdReflection.hpp"  // IWYU pragma: keep

namespace aylo::plugins::capsule {
/// @brief The capsule and the node an entity the server spawned comes from, sent to the clients with it, so that each
/// one spawns the part of the node the server cannot send: its values of components that are not replicated (its
/// transform, its sprite, its sound) and its `side=client` children.
/// @details The server gives it to what the clients need of a capsule (detail::isSent()): the root of a spawned one
/// (spawnCapsule(), standalone too), and the nodes under any root it spawns, except those the clients have a copy of
/// (CapsuleInstance::shared). A capsule with nothing for the clients stays off the network. On a client, the system
/// `aylo.Capsule.SpawnReplicated` spawns that part once into each entity that arrives with one; what the client spawned
/// itself has none.
struct SpawnedCapsule {
    core::asset::AssetId capsule;  ///< The capsule (Capsule::getId()).
    std::uint32_t node{0};         ///< The index of the node in it (Capsule::getNodes()); 0 for the root.
};
AYLO_ECS_COMPONENT(SpawnedCapsule, "aylo.SpawnedCapsule", capsule, node);
}  // namespace aylo::plugins::capsule

/// @brief SpawnedCapsule is sent once, with its entity, whoever registers it first.
template <>
inline constexpr aylo::ecs::ComponentOptions
    aylo::ecs::kDefaultComponentOptions<aylo::plugins::capsule::SpawnedCapsule> = aylo::ecs::ComponentOptions{
        .presence = aylo::ecs::Presence::kBoth, .replication = aylo::ecs::ReplicationMode::kSpawnOnly};
