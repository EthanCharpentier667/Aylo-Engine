/*
** EPITECH PROJECT, 2026
** aylo
** File description:
** NodeCopy
*/

#include "NodeCopy.hpp"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <format>
#include <iterator>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "SceneEdit.hpp"
#include "aylo/ecs/component/Components.hpp"
#include "aylo/ecs/entity/Entity.hpp"
#include "aylo/ecs/system/Side.hpp"
#include "plugins/capsule/Capsule.hpp"
#include "plugins/capsule/ComponentValues.hpp"
#include "plugins/capsule/NodeReference.hpp"
#include "plugins/capsule/exceptions/CapsuleException.hpp"
#include "plugins/transform/Transform.hpp"

namespace aylo::editor::scene {

namespace {
namespace capsule = plugins::capsule;
namespace transform = plugins::transform;

/// @brief The path of the capsule a copy is kept in: no file has it.
constexpr std::string_view kCopyPath = "@editor/copy.capsule";

/// @brief Where each node of a capsule was copied to; none: it was not.
using CopyMap = std::vector<std::optional<std::uint32_t>>;

/// @return The node at @p index.
const capsule::CapsuleNode& nodeAt(const capsule::Capsule& capsule, std::size_t index) {
    return *std::next(capsule.getNodes().begin(), static_cast<std::ptrdiff_t>(index));
}

/// @brief Copies the nodes under @p top of @p source under the copy it already has (@p copyOf), depth first: a parent
/// before its children, as a capsule wants. @p source may be @p target: only the nodes @p copyOf has a place for, those
/// there before, are copied.
void copyBelow(capsule::Capsule& target, const capsule::Capsule& source, const ecs::Components& components,
               std::uint32_t top, CopyMap& copyOf) {
    std::vector<std::uint32_t> pending{top};
    while (!pending.empty()) {
        const std::uint32_t parent = pending.back();
        pending.pop_back();
        for (const std::uint32_t child : childrenOf(source, parent)) {
            if (child >= copyOf.size()) {
                continue;
            }
            const std::uint32_t copied = target.addNode(nodeAt(source, child).name, copyOf.at(parent).value_or(0));
            copyNode(target.editNode(copied), nodeAt(source, child), components);
            copyOf.at(child) = copied;
            pending.push_back(child);
        }
    }
}

/// @brief Copies @p top of @p source and its subtree last under @p parent of @p target, under a free name.
/// @return The copy of @p top.
std::uint32_t copySubtree(capsule::Capsule& target, const capsule::Capsule& source, const ecs::Components& components,
                          std::uint32_t top, std::uint32_t parent, CopyMap& copyOf) {
    const std::uint32_t added = target.addNode(uniqueChildName(target, parent, nodeAt(source, top).name), parent);
    copyNode(target.editNode(added), nodeAt(source, top), components);
    copyOf.at(top) = added;
    copyBelow(target, source, components, top, copyOf);
    return added;
}

/// @brief Makes the entity fields of the nodes of @p target from @p first on, which name nodes of the capsule @p from,
/// name their copies (@p copyOf), and none for a node that was not copied.
/// @return How many named one that was not.
std::size_t followCopies(capsule::Capsule& target, std::size_t first, const ecs::Components& components,
                         capsule::CapsuleId from, const CopyMap& copyOf) {
    std::size_t lost = 0;
    for (std::size_t index = first; index < target.getNodes().size(); ++index) {
        static_cast<void>(capsule::mapEntities(target.editNode(index).values, components, [&](const ecs::Entity held) {
            const std::optional<std::uint32_t> node = capsule::referencedNode(held, from);
            if (!node) {
                return held;
            }
            if (*node >= copyOf.size() || !copyOf.at(*node)) {
                ++lost;
                return ecs::Entity{};
            }
            return capsule::makeNodeReference(target.getId(), *copyOf.at(*node));
        }));
    }
    return lost;
}

/// @brief Sets the `Transform` of @p values, if it has one, at the origin and turned by nothing: its scale stays.
template <class Transform>
void centre(capsule::ComponentValues& values, ecs::Components& components) {
    if (const auto* placed = values.get<Transform>(components)) {
        values.set(components, Transform{.scale = placed->scale});
    }
}
}  // namespace

void copyNode(capsule::CapsuleNode& target, const capsule::CapsuleNode& source, const ecs::Components& components) {
    target.side = source.side;
    target.instance = source.instance;
    for (std::size_t value = 0; value < source.values.getCount(); ++value) {
        target.values.set(components, source.values.getId(value), source.values.getValue(value));
    }
}

capsule::Capsule cloneCapsule(const capsule::Capsule& source, const ecs::Components& components) {
    capsule::Capsule clone{source.getPath()};
    copyNode(clone.editNode(0), nodeAt(source, 0), components);
    for (std::size_t index = 1; index < source.getNodes().size(); ++index) {
        const capsule::CapsuleNode& node = nodeAt(source, index);
        copyNode(clone.editNode(clone.addNode(node.name, node.parent)), node, components);
    }
    return clone;
}

std::vector<std::uint32_t> duplicateNodes(capsule::Capsule& capsule, const ecs::Components& components,
                                          std::span<const std::uint32_t> nodes) {
    const std::vector<std::uint32_t> topmost = topmostNodes(capsule, nodes);
    const std::size_t before = capsule.getNodes().size();
    CopyMap copyOf(before);
    std::vector<std::uint32_t> copies;
    copies.reserve(topmost.size());
    for (const std::uint32_t top : topmost) {
        copies.push_back(copySubtree(capsule, capsule, components, top, nodeAt(capsule, top).parent, copyOf));
    }
    const capsule::CapsuleId id = capsule.getId();
    for (std::size_t index = before; index < capsule.getNodes().size(); ++index) {
        static_cast<void>(capsule::mapEntities(capsule.editNode(index).values, components, [&](const ecs::Entity held) {
            const std::optional<std::uint32_t> node = capsule::referencedNode(held, id);
            if (!node || *node >= before || !copyOf.at(*node)) {
                return held;
            }
            return capsule::makeNodeReference(id, *copyOf.at(*node));
        }));
    }
    return copies;
}

capsule::Capsule copyNodes(const capsule::Capsule& source, const ecs::Components& components,
                           std::span<const std::uint32_t> nodes) {
    std::vector<std::uint32_t> topmost = topmostNodes(source, nodes);
    // The order of the tree, whatever the order of the selection: siblings are in the order of their indices.
    std::ranges::sort(topmost);
    capsule::Capsule copied{kCopyPath};
    CopyMap copyOf(source.getNodes().size());
    for (const std::uint32_t top : topmost) {
        static_cast<void>(copySubtree(copied, source, components, top, 0, copyOf));
    }
    static_cast<void>(followCopies(copied, 1, components, source.getId(), copyOf));
    return copied;
}

std::vector<std::uint32_t> pasteNodes(capsule::Capsule& target, const ecs::Components& components,
                                      const capsule::Capsule& copied, std::uint32_t parent) {
    if (std::ranges::any_of(copied.getNodes(), [&target](const capsule::CapsuleNode& node) {
            return node.instance && node.instance->id == target.getId();
        })) {
        throw capsule::exceptions::CapsuleException{
            std::format("'{}' cannot be pasted in itself", std::string{target.getPath()})};
    }
    const std::size_t before = target.getNodes().size();
    CopyMap copyOf(copied.getNodes().size());
    std::vector<std::uint32_t> added;
    for (const std::uint32_t top : childrenOf(copied, 0)) {
        added.push_back(copySubtree(target, copied, components, top, parent, copyOf));
    }
    static_cast<void>(followCopies(target, before, components, copied.getId(), copyOf));
    return added;
}

ExtractedNode extractNode(const capsule::Capsule& source, ecs::Components& components, std::uint32_t node,
                          std::string_view path) {
    if (node == 0 || node >= source.getNodes().size()) {
        throw capsule::exceptions::CapsuleException{"The root of a capsule is already a file"};
    }
    if (const auto& instance = nodeAt(source, node).instance) {
        throw capsule::exceptions::CapsuleException{
            std::format("'{}' is already an instance of '{}'", nodeAt(source, node).name, instance->path)};
    }
    capsule::Capsule file{path};
    CopyMap copyOf(source.getNodes().size());
    copyNode(file.editNode(0), nodeAt(source, node), components);
    file.editNode(0).side = ecs::Side::kServer;  // a root is spawned everywhere: its side says nothing
    copyOf.at(node) = 0;
    copyBelow(file, source, components, node, copyOf);
    if (std::ranges::any_of(file.getNodes(), [&file](const capsule::CapsuleNode& inside) {
            return inside.instance && inside.instance->id == file.getId();
        })) {
        throw capsule::exceptions::CapsuleException{
            std::format("'{}' cannot hold an instance of itself", std::string{file.getPath()})};
    }
    std::size_t lost = followCopies(file, 0, components, source.getId(), copyOf);
    centre<transform::Transform2D>(file.editNode(0).values, components);
    centre<transform::Transform3D>(file.editNode(0).values, components);

    TreeCopy cut = editTree(source, components, {.removed = childrenOf(source, node)});
    const std::uint32_t instance = cut.numbered.at(node).value_or(0);
    capsule::CapsuleNode& kept = cut.capsule.editNode(instance);
    capsule::ComponentValues placed;  // the instance replaces its transform only: the rest is the new root's
    if (const auto* flat = kept.values.get<transform::Transform2D>(components)) {
        placed.set(components, *flat);
    }
    if (const auto* spatial = kept.values.get<transform::Transform3D>(components)) {
        placed.set(components, *spatial);
    }
    kept.values = std::move(placed);
    kept.instance = capsule::CapsuleRef{.id = file.getId(), .path = std::string{file.getPath()}};
    lost += cut.lostReferences;
    return {.file = std::move(file), .scene = std::move(cut.capsule), .node = instance, .lostReferences = lost};
}

}  // namespace aylo::editor::scene
