/*
** EPITECH PROJECT, 2026
** aylo
** File description:
** Instance
*/

#include "Instance.hpp"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <format>
#include <iterator>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "NodeCopy.hpp"
#include "aylo/ecs/component/ComponentInfo.hpp"
#include "aylo/ecs/component/Components.hpp"
#include "aylo/ecs/entity/Entity.hpp"
#include "aylo/ecs/type/TypeTraits.hpp"
#include "plugins/capsule/Capsule.hpp"
#include "plugins/capsule/Capsules.hpp"
#include "plugins/capsule/ComponentValues.hpp"
#include "plugins/capsule/NodeReference.hpp"
#include "plugins/capsule/exceptions/CapsuleException.hpp"
#include "plugins/transform/Transform.hpp"

namespace aylo::editor::scene {

namespace {
namespace capsule = plugins::capsule;
namespace transform = plugins::transform;

/// @brief How deep a capsule in a capsule in a capsule is followed: a file that instances itself has no end.
constexpr int kMaxDepth = 16;

/// @brief Calls @p visit with the values each capsule under @p node gives it, the nearest first: the ones that win.
template <typename Visit>
void forEachSource(const capsule::Capsules& capsules, const capsule::CapsuleNode& node, const Visit& visit) {
    const capsule::Capsule* source = instancedBy(capsules, node);
    for (int depth = 0; source != nullptr && depth < kMaxDepth; ++depth) {
        const capsule::CapsuleNode& root = source->getNodes().front();
        visit(root.values);
        source = instancedBy(capsules, root);
    }
}
}  // namespace

const capsule::Capsule* instancedBy(const capsule::Capsules& capsules, const capsule::CapsuleNode& node) {
    return node.instance ? capsules.find(node.instance->id) : nullptr;
}

std::vector<ecs::ComponentId> inheritedComponents(const capsule::Capsules& capsules, const capsule::CapsuleNode& node) {
    std::vector<ecs::ComponentId> all;
    forEachSource(capsules, node, [&all](const capsule::ComponentValues& values) {
        for (std::size_t index = 0; index < values.getCount(); ++index) {
            if (std::ranges::find(all, values.getId(index)) == all.end()) {
                all.push_back(values.getId(index));
            }
        }
    });
    return all;
}

std::optional<std::span<const std::byte>> inheritedValue(const capsule::Capsules& capsules,
                                                         const capsule::CapsuleNode& node,
                                                         const ecs::ComponentId component) {
    std::optional<std::span<const std::byte>> found;
    forEachSource(capsules, node, [&](const capsule::ComponentValues& values) {
        if (!found && values.has(component)) {
            found = values.get(component);
        }
    });
    return found;
}

bool isPlacement(const std::string_view name) noexcept {
    return name == ecs::TypeTraits<transform::Transform2D>::kName ||
           name == ecs::TypeTraits<transform::Transform3D>::kName;
}

std::vector<ecs::ComponentId> changesOf(const capsule::Capsules& capsules, const capsule::CapsuleNode& node) {
    std::vector<ecs::ComponentId> changes;
    if (instancedBy(capsules, node) == nullptr) {
        return changes;
    }
    for (std::size_t index = 0; index < node.values.getCount(); ++index) {
        if (!isPlacement(node.values.getType(index).name)) {
            changes.push_back(node.values.getId(index));
        }
    }
    return changes;
}

std::optional<std::string> whyNotApplied(const capsule::Capsule& capsule, const capsule::CapsuleNode& node,
                                         const ecs::ComponentId component) {
    for (std::size_t index = 0; index < node.values.getCount(); ++index) {
        if (node.values.getId(index) != component) {
            continue;
        }
        bool names = false;
        capsule::withMappedEntities(
            node.values.getType(index), node.values.getValue(index),
            [&](const ecs::Entity held) {
                names = names || capsule::referencedNode(held, capsule.getId()).has_value();
                return held;
            },
            [](std::span<const std::byte>) {});
        if (names) {
            return std::format("{} names a node of {}, which the capsule does not have",
                               node.values.getType(index).name, capsule.getPath());
        }
    }
    return std::nullopt;
}

capsule::Capsule applyChanges(const capsule::Capsules& capsules, const capsule::CapsuleNode& node,
                              const ecs::Components& components, const std::span<const ecs::ComponentId> applied) {
    const capsule::Capsule* source = instancedBy(capsules, node);
    if (source == nullptr) {
        throw capsule::exceptions::CapsuleException{std::format("Node '{}' instances no loaded capsule", node.name)};
    }
    capsule::Capsule copy = cloneCapsule(*source, components);
    capsule::ComponentValues& values = copy.editNode(0).values;
    for (const ecs::ComponentId component : applied) {
        if (node.values.has(component)) {
            values.set(components, component, node.values.get(component));
        }
    }
    return copy;
}

std::optional<InnerNode> findInner(const capsule::Capsules& capsules, const capsule::CapsuleNode& instance,
                                   const std::span<const std::uint32_t> path) {
    std::optional<InnerNode> found;
    const capsule::CapsuleNode* node = &instance;
    for (const std::uint32_t index : path) {
        const capsule::Capsule* inner = instancedBy(capsules, *node);
        if (inner == nullptr || index >= inner->getNodes().size()) {
            return std::nullopt;
        }
        found = InnerNode{.capsule = inner, .node = index};
        node = &*std::next(inner->getNodes().begin(), static_cast<std::ptrdiff_t>(index));
    }
    return found;
}

bool isAbove(const capsule::Capsules& capsules, const capsule::CapsuleNode& instance,
             const std::span<const std::uint32_t> path, const std::span<const std::uint32_t> target) {
    if (path.empty() || path.size() > target.size() ||
        !std::ranges::equal(path.first(path.size() - 1), target.first(path.size() - 1))) {
        return false;
    }
    const std::uint32_t node = path.back();
    std::uint32_t below = target.subspan(path.size() - 1).front();
    if (node == below) {
        return path.size() < target.size();  // the same node: what is inside it is under it
    }
    const std::optional<InnerNode> found = findInner(capsules, instance, target.first(path.size()));
    while (found && below != 0) {
        below = std::next(found->capsule->getNodes().begin(), below)->parent;
        if (below == node) {
            return true;
        }
    }
    return false;
}

std::optional<InnerNode> findDisabled(const capsule::Capsules& capsules, InnerNode node,
                                      const ecs::ComponentId disabled) {
    while (node.capsule != nullptr && node.node < node.capsule->getNodes().size()) {
        const capsule::CapsuleNode& shown = *std::next(node.capsule->getNodes().begin(), node.node);
        if (shown.values.has(disabled)) {
            return node;
        }
        node = InnerNode{.capsule = instancedBy(capsules, shown), .node = 0};
    }
    return std::nullopt;
}

}  // namespace aylo::editor::scene
