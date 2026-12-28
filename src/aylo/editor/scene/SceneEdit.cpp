/*
** EPITECH PROJECT, 2026
** aylo
** File description:
** SceneEdit
*/

#include "SceneEdit.hpp"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <format>
#include <fstream>
#include <ios>
#include <iterator>
#include <limits>
#include <optional>
#include <ranges>
#include <span>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>
#include <vector>

#include "NodeCopy.hpp"
#include "aylo/ecs/command/Commands.hpp"
#include "aylo/ecs/component/Components.hpp"
#include "aylo/ecs/entity/Entity.hpp"
#include "aylo/ecs/resource/Resources.hpp"
#include "aylo/ecs/world/World.hpp"
#include "core/asset/AssetFiles.hpp"
#include "editor/scene/SceneCamera.hpp"
#include "plugins/capsule/Capsule.hpp"
#include "plugins/capsule/CapsuleFiles.hpp"
#include "plugins/capsule/CapsuleSpawn.hpp"
#include "plugins/capsule/Capsules.hpp"
#include "plugins/capsule/ComponentValues.hpp"
#include "plugins/capsule/LoadedCapsule.hpp"
#include "plugins/capsule/NodeReference.hpp"
#include "plugins/capsule/ReloadedCapsules.hpp"
#include "plugins/capsule/exceptions/CapsuleException.hpp"
#include "plugins/capsule/format/CapsuleText.hpp"
#include "plugins/transform/Transform.hpp"
#include "plugins/transform/TransformMath.hpp"

namespace aylo::editor::scene {

namespace {
namespace capsule = plugins::capsule;

/// @brief The node an entity field names once its node was removed: none, an index past any capsule's last.
constexpr std::uint32_t kMissingNode = std::numeric_limits<std::uint32_t>::max();

/// @brief What a new capsule file holds: a root and nothing else.
constexpr std::string_view kEmptyCapsule = "[capsule format=1]\n\n[node path=\".\"]\n";

/// @return The transform the root of a new file has, as its text writes it.
std::string_view transformOf(std::optional<SceneMode> world) {
    if (!world) {
        return {};
    }
    return *world == SceneMode::k3D ? "aylo.Transform3D = {}\n" : "aylo.Transform2D = {}\n";
}

/// @return The node at @p index.
const capsule::CapsuleNode& nodeAt(const capsule::Capsule& capsule, std::size_t index) {
    return *std::next(capsule.getNodes().begin(), static_cast<std::ptrdiff_t>(index));
}

/// @return Where @p node is in the world: its transform combined with those of its parents, up to the first without
/// one; the origin when @p node has none itself.
template <typename Local, typename Global>
Global poseOf(const capsule::Capsule& capsule, const ecs::Components& components, std::uint32_t node) {
    std::vector<const Local*> chain;
    while (node != capsule::kNoParent) {
        const capsule::CapsuleNode& read = nodeAt(capsule, node);
        const auto* local = read.values.get<Local>(components);
        if (local == nullptr) {
            break;
        }
        chain.push_back(local);
        node = read.parent;
    }
    Global pose;
    for (const Local* local : chain | std::views::reverse) {
        pose = plugins::transform::combine(pose, *local);
    }
    return pose;
}

/// @brief keepPose() for one family of transform.
template <typename Local, typename Global>
void keepPoseOf(capsule::Capsule& target, std::uint32_t node, const capsule::Capsule& source, std::uint32_t sourceNode,
                ecs::Components& components) {
    const capsule::CapsuleNode& moved = nodeAt(target, node);
    if (moved.values.get<Local>(components) == nullptr) {
        return;
    }
    const auto parentPose = [&components](const capsule::Capsule& capsule, std::uint32_t parent) {
        return parent == capsule::kNoParent ? Global{} : poseOf<Local, Global>(capsule, components, parent);
    };
    const Global before = parentPose(source, nodeAt(source, sourceNode).parent);
    const Global now = parentPose(target, moved.parent);
    if (before.position == now.position && before.rotation == now.rotation && before.scale == now.scale) {
        return;  // the same transform holds: computing it again would only round it
    }
    target.editNode(node).values.set(
        components, plugins::transform::toLocal(now, poseOf<Local, Global>(source, components, sourceNode)));
}

/// @brief Makes the entity fields of @p result, which name its nodes by index, follow their new numbering: @p numbered
/// has the new index of each source node. One naming a removed node names no node any more (an index past the last):
/// the Inspector shows it missing, a spawn gives null, a save writes "".
/// @return How many name a removed node.
std::size_t renumberReferences(capsule::Capsule& result, std::span<const std::optional<std::uint32_t>> numbered,
                               const ecs::Components& components) {
    const capsule::CapsuleId id = result.getId();
    std::size_t lost = 0;
    for (std::uint32_t index = 0; index < result.getNodes().size(); ++index) {
        static_cast<void>(capsule::mapEntities(result.editNode(index).values, components, [&](const ecs::Entity held) {
            const std::optional<std::uint32_t> node = capsule::referencedNode(held, id);
            if (!node) {
                return held;
            }
            const std::optional<std::uint32_t> renumbered =
                *node < numbered.size() ? *std::next(numbered.begin(), *node) : std::nullopt;
            lost += renumbered ? 0U : 1U;
            return capsule::makeNodeReference(id, renumbered.value_or(kMissingNode));
        }));
    }
    return lost;
}

}  // namespace

bool isValidNodeName(std::string_view name) noexcept {
    return !name.empty() && name != "." && name != ".." && !name.contains('/');
}

std::vector<std::uint32_t> childrenOf(const capsule::Capsule& capsule, std::uint32_t node) {
    std::vector<std::uint32_t> children;
    const auto nodes = capsule.getNodes();
    for (std::size_t index = 1; index < nodes.size(); ++index) {
        if (nodeAt(capsule, index).parent == node) {
            children.push_back(static_cast<std::uint32_t>(index));
        }
    }
    return children;
}

bool isInSubtree(const capsule::Capsule& capsule, std::uint32_t node, std::uint32_t ancestor) {
    for (std::uint32_t current = node; current != capsule::kNoParent; current = nodeAt(capsule, current).parent) {
        if (current == ancestor) {
            return true;
        }
    }
    return false;
}

std::string uniqueChildName(const capsule::Capsule& capsule, std::uint32_t parent, std::string_view base) {
    std::string stem = isValidNodeName(base) ? std::string{base} : std::string{"Node"};
    const std::vector<std::uint32_t> siblings = childrenOf(capsule, parent);
    const auto taken = [&](std::string_view name) {
        return std::ranges::any_of(siblings, [&](std::uint32_t child) { return nodeAt(capsule, child).name == name; });
    };
    if (!taken(stem)) {
        return stem;
    }
    for (std::size_t suffix = 2;; ++suffix) {
        std::string name = std::format("{}{}", stem, suffix);
        if (!taken(name)) {
            return name;
        }
    }
}

TreeCopy editTree(const capsule::Capsule& source, const ecs::Components& components, const TreeEdit& edit) {
    if (std::ranges::find(edit.removed, 0U) != edit.removed.end()) {
        throw capsule::exceptions::CapsuleException{"The root of a capsule cannot be removed"};
    }
    const std::vector<std::uint32_t> moved = edit.moved ? edit.moved->nodes : std::vector<std::uint32_t>{};
    if (std::ranges::any_of(moved, [&](const std::uint32_t node) {
            return node == 0 || isInSubtree(source, edit.moved->parent, node);
        })) {
        throw capsule::exceptions::CapsuleException{"A node cannot move under itself, and the root cannot move"};
    }
    const std::size_t count = source.getNodes().size();
    std::vector<std::vector<std::uint32_t>> children(count);
    bool placed = false;  // whether the moved nodes are among their new siblings
    for (std::size_t index = 1; index < count; ++index) {
        const auto node = static_cast<std::uint32_t>(index);
        const std::uint32_t parent = nodeAt(source, index).parent;
        if (edit.moved && edit.moved->before == node && edit.moved->parent == parent) {
            children.at(parent).insert(children.at(parent).end(), moved.begin(), moved.end());
            placed = true;
        }
        if (std::ranges::find(edit.removed, node) == edit.removed.end() &&
            std::ranges::find(moved, node) == moved.end()) {
            children.at(parent).push_back(node);
        }
    }
    if (edit.moved && !placed) {
        std::vector<std::uint32_t>& siblings = children.at(edit.moved->parent);
        siblings.insert(siblings.end(), moved.begin(), moved.end());
    }
    capsule::Capsule result{source.getPath()};
    copyNode(result.editNode(0), nodeAt(source, 0), components);
    std::vector<std::optional<std::uint32_t>> numbered(count);  // each source node's new index; none: removed
    numbered.front() = 0U;
    // Depth first from the root: every parent is added before its children, as a capsule wants.
    std::vector<std::pair<std::uint32_t, std::uint32_t>> pending;  // a source node and its new parent's index
    for (const std::uint32_t child : std::views::reverse(children.front())) {
        pending.emplace_back(child, 0U);
    }
    while (!pending.empty()) {
        const auto [node, parent] = pending.back();
        pending.pop_back();
        const capsule::CapsuleNode& original = nodeAt(source, node);
        const std::uint32_t added = result.addNode(uniqueChildName(result, parent, original.name), parent);
        copyNode(result.editNode(added), original, components);
        numbered.at(node) = added;
        for (const std::uint32_t child : std::views::reverse(children.at(node))) {
            pending.emplace_back(child, added);
        }
    }
    const std::size_t lost = renumberReferences(result, numbered, components);
    return {.capsule = std::move(result), .numbered = std::move(numbered), .lostReferences = lost};
}

capsule::Capsule copyCapsule(const capsule::Capsule& source, const ecs::Components& components, const TreeEdit& edit) {
    return editTree(source, components, edit).capsule;
}

std::vector<std::uint32_t> topmostNodes(const capsule::Capsule& capsule, std::span<const std::uint32_t> nodes) {
    std::vector<std::uint32_t> topmost;
    const std::size_t count = capsule.getNodes().size();
    for (const std::uint32_t node : nodes) {
        if (node == 0 || node >= count || std::ranges::find(topmost, node) != topmost.end()) {
            continue;
        }
        const bool inside = std::ranges::any_of(nodes, [&](const std::uint32_t other) {
            return other != node && other != 0 && other < count && isInSubtree(capsule, node, other);
        });
        if (!inside) {
            topmost.push_back(node);
        }
    }
    return topmost;
}

std::uint32_t addChild(capsule::Capsule& capsule, std::uint32_t parent, std::string_view name,
                       std::optional<capsule::CapsuleRef> instance) {
    const std::uint32_t added = capsule.addNode(uniqueChildName(capsule, parent, name), parent);
    capsule.editNode(added).instance = std::move(instance);
    return added;
}

void moveNode(capsule::CapsuleNode& node, ecs::Components& components, const Placement& offset) {
    namespace transform = plugins::transform;
    if (const auto* flat = node.values.get<transform::Transform2D>(components); flat != nullptr && offset.at2D) {
        transform::Transform2D moved = *flat;
        moved.position += *offset.at2D;
        node.values.set(components, moved);
    }
    if (const auto* spatial = node.values.get<transform::Transform3D>(components); spatial != nullptr && offset.at3D) {
        transform::Transform3D moved = *spatial;
        moved.position += *offset.at3D;
        node.values.set(components, moved);
    }
}

void keepPose(capsule::Capsule& target, std::uint32_t node, const capsule::Capsule& source, std::uint32_t sourceNode,
              ecs::Components& components) {
    keepPoseOf<plugins::transform::Transform2D, plugins::transform::GlobalTransform2D>(target, node, source, sourceNode,
                                                                                       components);
    keepPoseOf<plugins::transform::Transform3D, plugins::transform::GlobalTransform3D>(target, node, source, sourceNode,
                                                                                       components);
}

std::uint32_t placeInstance(capsule::Capsule& capsule, const capsule::Capsules& capsules, ecs::Components& components,
                            std::uint32_t parent, std::string_view path, const Placement& where) {
    namespace transform = plugins::transform;
    const std::string file{path};
    const std::uint32_t added = addChild(capsule, parent, std::filesystem::path{file}.stem().string(),
                                         capsule::CapsuleRef{.id = capsule::CapsuleId::fromPath(file), .path = file});
    const capsule::Capsule* placed = capsules.find(path);
    const auto* root2D =
        placed != nullptr ? placed->getNodes().front().values.get<transform::Transform2D>(components) : nullptr;
    const auto* root3D =
        placed != nullptr ? placed->getNodes().front().values.get<transform::Transform3D>(components) : nullptr;
    capsule::ComponentValues& values = capsule.editNode(added).values;
    if (where.at2D && (root2D != nullptr || root3D == nullptr)) {
        transform::Transform2D moved = root2D != nullptr ? *root2D : transform::Transform2D{};
        moved.position = *where.at2D;
        values.set(components, moved);
    }
    if (where.at3D && (root3D != nullptr || root2D == nullptr)) {
        transform::Transform3D moved = root3D != nullptr ? *root3D : transform::Transform3D{};
        moved.position = *where.at3D;
        values.set(components, moved);
    }
    return added;
}

bool renameNode(capsule::Capsule& capsule, std::uint32_t node, std::string_view name) {
    if (node == 0 || node >= capsule.getNodes().size() || !isValidNodeName(name)) {
        return false;
    }
    capsule::CapsuleNode& renamed = capsule.editNode(node);
    if (renamed.name == name) {
        return true;
    }
    const std::vector<std::uint32_t> siblings = childrenOf(capsule, renamed.parent);
    if (std::ranges::any_of(siblings, [&](std::uint32_t child) { return nodeAt(capsule, child).name == name; })) {
        return false;
    }
    renamed.name = std::string{name};
    return true;
}

void commit(ecs::World& world, capsule::Capsule capsule) {
    const capsule::CapsuleId id = capsule.getId();
    world.getResources().requireMut<capsule::Capsules>()->define(std::move(capsule));
    respawn(world, id);
}

void respawn(ecs::World& world, capsule::CapsuleId id) {
    auto reloaded = world.getResources().requireMut<capsule::ReloadedCapsules>();
    if (std::ranges::find(reloaded->capsules, id) == reloaded->capsules.end()) {
        reloaded->capsules.push_back(id);
    }
}

std::optional<std::string> open(ecs::World& world, capsule::CapsuleId id) {
    ecs::Resources& resources = world.getResources();
    try {
        ecs::Commands commands{world};
        static_cast<void>(capsule::loadCapsule(commands, resources.require<capsule::Capsules>(),
                                               *resources.requireMut<capsule::LoadedCapsule>(), id));
        commands.flush();
    } catch (const capsule::exceptions::CapsuleException& error) {
        return std::string{error.what()};
    }
    return std::nullopt;
}

std::optional<std::string> save(const ecs::World& world, capsule::CapsuleId id, const std::filesystem::path& assets) {
    const auto& capsules = world.getResources().require<capsule::Capsules>();
    const capsule::Capsule* saved = capsules.find(id);
    if (saved == nullptr) {
        return std::string{"No capsule to save"};
    }
    const std::string text = capsule::format::writeCapsule(*saved, world.getComponents(), capsules);
    const std::filesystem::path file = assets / std::filesystem::path{std::string{saved->getPath()}};
    std::ofstream stream{file, std::ios::binary | std::ios::trunc};
    stream << text;
    if (!stream) {
        return std::format("Cannot write '{}'", file.string());
    }
    return std::nullopt;
}

std::optional<std::string> createCapsuleFile(ecs::World& world, const std::filesystem::path& assets,
                                             std::string_view path, std::optional<SceneMode> placed) {
    const std::string normalized = core::asset::normalizePath(std::filesystem::path{std::string{path}});
    if (normalized.empty() || !capsule::format::isCapsuleFile(normalized)) {
        return std::format("'{}' is not a capsule file: name it .scene, .actor or .capsule", path);
    }
    const std::filesystem::path file = assets / normalized;
    std::error_code error;
    if (std::filesystem::exists(file, error)) {
        return std::format("'{}' already exists", normalized);
    }
    std::filesystem::create_directories(file.parent_path(), error);
    std::ofstream stream{file, std::ios::binary};
    stream << kEmptyCapsule << transformOf(placed);
    stream.close();
    if (!stream) {
        return std::format("Cannot write '{}'", file.string());
    }
    const std::vector<std::string> errors = readFiles(world, std::span{&normalized, 1});
    return errors.empty() ? std::nullopt : std::optional{errors.front()};
}

std::vector<std::string> readFiles(ecs::World& world, std::span<const std::string> paths) {
    ecs::Resources& resources = world.getResources();
    auto files = resources.getMut<capsule::CapsuleFiles>();
    if (!files) {
        return {"The game has no asset directory"};
    }
    const capsule::CapsuleFiles::Reread reread = files->reload(*resources.requireMut<capsule::Capsules>(), paths);
    for (const capsule::CapsuleId id : reread.capsules) {
        respawn(world, id);
    }
    return reread.errors;
}

}  // namespace aylo::editor::scene
