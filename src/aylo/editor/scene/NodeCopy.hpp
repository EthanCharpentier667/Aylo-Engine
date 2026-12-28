/*
** EPITECH PROJECT, 2026
** aylo
** File description:
** NodeCopy
*/

#pragma once

#include <cstddef>
#include <cstdint>
#include <span>
#include <string_view>
#include <vector>

#include "editor/Export.hpp"
#include "plugins/capsule/Capsule.hpp"

namespace aylo::ecs {
class Components;
}  // namespace aylo::ecs

/// @brief Nodes of a capsule copied with their subtrees: beside themselves (duplicate), to a clipboard and from it
/// (cut, copy, paste), and to a capsule file of their own.
namespace aylo::editor::scene {

/// @brief Gives @p target @p source's side, instance and values, copied with their types' hooks.
AYLO_EDITOR_API void copyNode(plugins::capsule::CapsuleNode& target, const plugins::capsule::CapsuleNode& source,
                              const ecs::Components& components);

/// @return A copy of @p source, at the same path, whose nodes keep their numbers: to change it without touching the
/// one the world shows. copyCapsule() numbers them again.
[[nodiscard]] AYLO_EDITOR_API plugins::capsule::Capsule cloneCapsule(const plugins::capsule::Capsule& source,
                                                                     const ecs::Components& components);

/// @brief Adds, next to each of the topmost @p nodes (topmostNodes()), a copy of it and its subtree: the same values,
/// side and instance, under the same parent, last there, named like it but free among its siblings (`platform2`,
/// uniqueChildName()). An entity field of a copy that names a node copied too names its copy; one naming any other node
/// keeps it.
/// @return The copies of the topmost nodes, in their order.
AYLO_EDITOR_API std::vector<std::uint32_t> duplicateNodes(plugins::capsule::Capsule& capsule,
                                                          const ecs::Components& components,
                                                          std::span<const std::uint32_t> nodes);

/// @return A capsule no file holds, whose root has the topmost @p nodes (topmostNodes()) as children, with their
/// subtrees, in the order of the tree: what a copy keeps until it is pasted, whatever becomes of @p source. An entity
/// field naming a node copied too follows it; one naming another node of @p source names none.
[[nodiscard]] AYLO_EDITOR_API plugins::capsule::Capsule copyNodes(const plugins::capsule::Capsule& source,
                                                                  const ecs::Components& components,
                                                                  std::span<const std::uint32_t> nodes);

/// @brief Adds the children of @p copied's root (copyNodes()), with their subtrees, last under @p parent of @p target,
/// each renamed if a sibling has its name (uniqueChildName()).
/// @return The nodes added under @p parent, in their order.
/// @throws plugins::capsule::exceptions::CapsuleException When a node of @p copied instances @p target: a capsule
/// cannot hold itself.
AYLO_EDITOR_API std::vector<std::uint32_t> pasteNodes(plugins::capsule::Capsule& target,
                                                      const ecs::Components& components,
                                                      const plugins::capsule::Capsule& copied, std::uint32_t parent);

/// @brief A node made a capsule of its own (extractNode()).
struct ExtractedNode {
    plugins::capsule::Capsule file;   ///< The new capsule: the node as its root, with its subtree.
    plugins::capsule::Capsule scene;  ///< The capsule the node was in, where it now instances `file`.
    std::uint32_t node{0};            ///< The node in `scene`.
    std::size_t lostReferences{0};    ///< Entity fields that named a node on the other side of the cut: they name none.
};

/// @brief Splits @p source at @p node: its subtree becomes the capsule @p path, and the node an instance of it.
/// @details The world stays the same: the instance keeps the node's name, side and transform, and the new capsule's
/// root gets its other components, and its transform at the origin, turned by nothing, with its scale. Neither capsule
/// is defined or written: the caller does it.
/// @throws plugins::capsule::exceptions::CapsuleException When @p node is the root or already an instance, or when its
/// subtree instances @p path.
[[nodiscard]] AYLO_EDITOR_API ExtractedNode extractNode(const plugins::capsule::Capsule& source,
                                                        ecs::Components& components, std::uint32_t node,
                                                        std::string_view path);

}  // namespace aylo::editor::scene
