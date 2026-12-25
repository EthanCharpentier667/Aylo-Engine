/*
** EPITECH PROJECT, 2026
** aylo
** File description:
** CapsuleSpawner
*/

#include "CapsuleSpawner.hpp"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <format>
#include <iterator>
#include <optional>
#include <span>
#include <string>
#include <utility>
#include <vector>

#include "aylo/ecs/command/Commands.hpp"
#include "aylo/ecs/entity/Entity.hpp"
#include "aylo/ecs/entity/Name.hpp"
#include "aylo/ecs/hierarchy/Parent.hpp"
#include "aylo/ecs/system/Side.hpp"
#include "aylo/ecs/type/String.hpp"
#include "plugins/capsule/Capsule.hpp"
#include "plugins/capsule/CapsuleInstance.hpp"
#include "plugins/capsule/Capsules.hpp"
#include "plugins/capsule/ComponentValues.hpp"
#include "plugins/capsule/NodeReference.hpp"
#include "plugins/capsule/SpawnedCapsule.hpp"
#include "plugins/capsule/exceptions/CapsuleException.hpp"

namespace aylo::plugins::capsule::detail {
namespace {
/// @brief Gives `entity` the values of `values` a spawn keeps on the registry's side, in their order, their node
/// references passed through `map`.
/// @param replicated Whether to give the values of replicated components: false for a node the server spawned, whose
/// replicated components come from the server only.
void addKeptValues(const Capsules& capsules, const ComponentValues& values, ecs::Entity entity, ecs::Commands& commands,
                   const EntityMap& map, bool replicated = true) {
    for (std::size_t index = 0; index < values.getCount(); ++index) {
        if (capsules.keeps(values.getPresence(index)) && (replicated || !values.isReplicated(index))) {
            // The id was registered when the value was set.
            withMappedEntities(values.getType(index), values.getValue(index), map,
                               [&](const std::span<const std::byte> bytes) {
                                   static_cast<void>(commands.add(entity, values.getId(index), bytes));
                               });
        }
    }
}

/// @brief What a spawn of a capsule made: an entity per node, the null entity for a node skipped, and what each
/// instance node's capsule made.
struct Spawned {
    std::vector<ecs::Entity> entities;            ///< By node.
    std::vector<std::vector<ecs::Entity>> inner;  ///< By node: the entities of the capsule it instances; empty if none.
    /// By node: whether every side has its own copy. A `both` node under a shared one does; any other is one side's.
    std::vector<bool> shared;
};

// NOLINTNEXTLINE(misc-no-recursion): the stack stops a capsule that contains itself.
void checkNodes(const Capsules& capsules, const Capsule& capsule, std::size_t from,
                std::vector<const Capsule*>& stack) {
    stack.push_back(&capsule);
    const auto nodes = capsule.getNodes();
    std::vector<bool> kept(nodes.size(), false);
    for (std::size_t index = from; index < nodes.size(); ++index) {
        const CapsuleNode& node = *std::next(nodes.begin(), static_cast<std::ptrdiff_t>(index));
        if (index != from && (!kept.at(node.parent) || !capsules.loads(node.side))) {
            continue;  // skipped with its subtree, as the spawn does
        }
        kept.at(index) = true;
        if (!node.instance) {
            continue;
        }
        const Capsule* inner = capsules.find(node.instance->id);
        if (inner == nullptr) {
            throw exceptions::CapsuleException{std::format("Capsule '{}' spawns '{}' at '{}', which no capsule has",
                                                           capsule.getPath(), node.instance->path,
                                                           capsule.getNodePath(index))};
        }
        if (std::ranges::find(stack, inner) != stack.end()) {
            std::string chain;
            for (const Capsule* outer : stack) {
                chain += std::format("'{}' -> ", outer->getPath());
            }
            throw exceptions::CapsuleException{
                std::format("Capsule '{}' contains itself: {}'{}'", inner->getPath(), chain, inner->getPath())};
        }
        checkNodes(capsules, *inner, 0, stack);
    }
    stack.pop_back();
}

/// @return The name a capsule's root gets: its file's name, without its folders and extension ("boss" for
/// "actors/boss.actor").
std::string rootName(const Capsule& capsule) { return std::filesystem::path{capsule.getPath()}.stem().string(); }
}  // namespace

void checkCapsule(const Capsules& capsules, const Capsule& capsule, std::uint32_t node) {
    if (node >= capsule.getNodes().size()) {
        throw exceptions::CapsuleException{std::format("Capsule '{}' has no node {}", capsule.getPath(), node)};
    }
    std::vector<const Capsule*> stack;
    checkNodes(capsules, capsule, node, stack);
}

namespace {
/// @return Whether a spawn on the registry's side gives an entity a replicated component of @p values.
bool replicates(const Capsules& capsules, const ComponentValues& values) {
    for (std::size_t index = 0; index < values.getCount(); ++index) {
        if (values.isReplicated(index) && capsules.keeps(values.getPresence(index))) {
            return true;
        }
    }
    return false;
}

/// @return By node of @p capsule, whether the clients need it (isSent()); true for a `side=client` one.
// NOLINTNEXTLINE(misc-no-recursion): the depth is the depth of the instances, which checkCapsule() keeps acyclic.
std::vector<bool> sentNodes(const Capsules& capsules, const Capsule& capsule) {
    const auto nodes = capsule.getNodes();
    std::vector<bool> sent(nodes.size(), false);
    for (std::size_t index = nodes.size(); index-- > 0;) {  // the children first: they come after their parent
        const CapsuleNode& node = *std::next(nodes.begin(), static_cast<std::ptrdiff_t>(index));
        const bool client = index != 0 && node.side == ecs::Side::kClient;
        if (!sent.at(index) && !client && !replicates(capsules, node.values)) {
            const Capsule* inner = node.instance ? capsules.find(node.instance->id) : nullptr;
            if (inner == nullptr || !isSent(capsules, *inner)) {
                continue;
            }
        }
        sent.at(index) = true;
        if (index != 0) {
            sent.at(node.parent) = true;
        }
    }
    return sent;
}
}  // namespace

// NOLINTNEXTLINE(misc-no-recursion): as sentNodes().
bool isSent(const Capsules& capsules, const Capsule& capsule) { return sentNodes(capsules, capsule).front(); }

namespace {
/// @return What an entity a value of a node of @p capsule holds becomes: itself for an entity, else the entity of the
/// node it names: one of @p entities (this capsule's), or of @p inner (the capsule @p instance the node instances);
/// null for a node not spawned or not known.
ecs::Entity resolve(ecs::Entity held, CapsuleId capsule, const std::vector<ecs::Entity>& entities,
                    const std::optional<CapsuleRef>& instance, const std::vector<ecs::Entity>& inner) {
    const std::optional<NodeReference> reference = readNodeReference(held);
    if (!reference) {
        return held;
    }
    const std::vector<ecs::Entity>* targets = nullptr;
    if (reference->capsuleBits == capsuleBitsOf(capsule)) {
        targets = &entities;
    } else if (instance && reference->capsuleBits == capsuleBitsOf(instance->id)) {
        targets = &inner;
    }
    return targets != nullptr && reference->node < targets->size() ? targets->at(reference->node) : ecs::Entity{};
}

/// @return Whether @p node, at @p index, is spawned: not if its parent was skipped (@p entities holds null for it), if
/// it is the other side's, or, for the client part of a node the server spawned, if it is a child of that node that is
/// not `side=client` (it comes through replication).
bool isSpawned(const Capsules& capsules, const CapsuleNode& node, std::size_t index,
               const std::vector<ecs::Entity>& entities, const TreeSpawn& spawn) {
    if (index == spawn.node) {
        return true;
    }
    if (entities.at(node.parent) == ecs::Entity{} || !capsules.loads(node.side)) {
        return false;
    }
    return !spawn.clientPart || node.parent != spawn.node || node.side == ecs::Side::kClient;
}

Spawned spawnNodes(const Capsules& capsules, const Capsule& capsule, ecs::Commands& commands, const TreeSpawn& spawn);

/// @brief Makes the entity of every node spawned, with no component yet, so that a value can name a node that comes
/// after its own; a node that instances a capsule is that capsule's root, spawned whole.
// NOLINTNEXTLINE(misc-no-recursion): the depth is the depth of the instances, which checkCapsule() keeps acyclic.
Spawned makeEntities(const Capsules& capsules, const Capsule& capsule, ecs::Commands& commands,
                     const TreeSpawn& spawn) {
    const auto nodes = capsule.getNodes();
    Spawned spawned{.entities = std::vector<ecs::Entity>(nodes.size()),
                    .inner = std::vector<std::vector<ecs::Entity>>(nodes.size()),
                    .shared = std::vector<bool>(nodes.size(), false)};
    for (std::size_t index = spawn.node; index < nodes.size(); ++index) {
        const CapsuleNode& node = *std::next(nodes.begin(), static_cast<std::ptrdiff_t>(index));
        if (!isSpawned(capsules, node, index, spawned.entities, spawn)) {
            continue;  // skipped with its subtree
        }
        const bool first = index == spawn.node;
        const bool shared = first ? spawn.shared : spawned.shared.at(node.parent) && node.side == ecs::Side::kBoth;
        spawned.shared.at(index) = shared;
        const ecs::Entity into = first ? spawn.entity : ecs::Entity{};
        if (node.instance) {
            // Only the first node is the server's: what the client part spawns under it is the client's own.
            Spawned inner =
                spawnNodes(capsules, *capsules.find(node.instance->id), commands,
                           {.entity = into, .nested = true, .shared = shared, .clientPart = spawn.clientPart && first});
            spawned.entities.at(index) = inner.entities.front();
            spawned.inner.at(index) = std::move(inner.entities);
        } else {
            spawned.entities.at(index) = into != ecs::Entity{} ? into : commands.spawn().getEntity();
        }
    }
    return spawned;
}

// NOLINTNEXTLINE(misc-no-recursion): as makeEntities().
Spawned spawnNodes(const Capsules& capsules, const Capsule& capsule, ecs::Commands& commands, const TreeSpawn& spawn) {
    const auto nodes = capsule.getNodes();
    Spawned spawned = makeEntities(capsules, capsule, commands, spawn);
    // A server tells the clients which node each entity they need is, but for the copies they have. Standalone, no one.
    const bool tells = capsules.loads(ecs::Side::kServer) && !capsules.loads(ecs::Side::kClient);
    const std::vector<bool> sent = tells ? sentNodes(capsules, capsule) : std::vector<bool>(nodes.size(), false);
    // Then the values, each node reference turned into the entity of its node: one of this capsule's, or, in a value
    // an instance node starts from its capsule's root, one of that capsule's. A node not spawned here gives null.
    for (std::size_t index = spawn.node; index < nodes.size(); ++index) {
        const ecs::Entity entity = spawned.entities.at(index);
        if (entity == ecs::Entity{}) {
            continue;
        }
        const CapsuleNode& node = *std::next(nodes.begin(), static_cast<std::ptrdiff_t>(index));
        const EntityMap map = [&](const ecs::Entity held) {
            return resolve(held, capsule.getId(), spawned.entities, node.instance, spawned.inner.at(index));
        };
        commands.add(entity, ecs::Name{.value = ecs::String{index == 0 ? rootName(capsule) : node.name}});
        addKeptValues(capsules, node.values, entity, commands, map, !spawn.clientPart || index != spawn.node);
        if (index != spawn.node) {
            commands.add(entity, ecs::Parent{.entity = spawned.entities.at(node.parent)});
            if (sent.at(index) && !spawned.shared.at(index)) {
                commands.add(entity,
                             SpawnedCapsule{.capsule = capsule.getId(), .node = static_cast<std::uint32_t>(index)});
            }
        }
    }
    if (spawn.node == 0) {
        commands.add(spawned.entities.front(), CapsuleInstance{.capsule = capsule.getId(),
                                                               .version = capsule.getVersion(),
                                                               .nested = spawn.nested,
                                                               .shared = spawn.shared});
    }
    return spawned;
}
}  // namespace

ecs::Entity spawnTree(const Capsules& capsules, const Capsule& capsule, ecs::Commands& commands,
                      const TreeSpawn& spawn) {
    return spawnNodes(capsules, capsule, commands, spawn).entities.at(spawn.node);
}
}  // namespace aylo::plugins::capsule::detail
