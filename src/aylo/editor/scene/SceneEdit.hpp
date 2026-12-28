/*
** EPITECH PROJECT, 2026
** aylo
** File description:
** SceneEdit
*/

#pragma once

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <glm/ext/vector_float2.hpp>
#include <glm/ext/vector_float3.hpp>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "SceneCamera.hpp"
#include "editor/Export.hpp"
#include "plugins/capsule/Capsule.hpp"

namespace aylo::plugins::capsule {
class Capsules;
}  // namespace aylo::plugins::capsule

namespace aylo::ecs {
class Components;
class World;
}  // namespace aylo::ecs

/// @brief What the editor does to a scene: a capsule (a `.scene`, an `.actor`, a `.capsule`), whose nodes it changes,
/// shows in the world and writes back to its file. No ImGui here: the panels call these.
namespace aylo::editor::scene {

/// @brief Nodes that take a new place in the tree of a capsule, together, each with its subtree.
struct NodeMove {
    std::vector<std::uint32_t> nodes;     ///< The nodes, in the order they get; none in the subtree of another.
    std::uint32_t parent{0};              ///< Their new parent, which may be the one they have.
    std::optional<std::uint32_t> before;  ///< The child of `parent` they go before; none: last.
};

/// @brief A change of the tree of a capsule that editTree() applies.
struct TreeEdit {
    std::vector<std::uint32_t> removed;  ///< Nodes to leave out, each with its subtree; never the root.
    std::optional<NodeMove> moved;       ///< Nodes to move.
};

/// @brief A capsule copied with a change of its tree.
struct TreeCopy {
    plugins::capsule::Capsule capsule;                   ///< The copy.
    std::vector<std::optional<std::uint32_t>> numbered;  ///< The index of each node of the source in it; none: removed.
    std::size_t lostReferences{0};                       ///< How many entity fields named a node that was removed.
};

/// @return Whether @p name can name a node: not empty, without '/', neither "." nor "..".
[[nodiscard]] AYLO_EDITOR_API bool isValidNodeName(std::string_view name) noexcept;

/// @return The children of @p node, in their order.
[[nodiscard]] AYLO_EDITOR_API std::vector<std::uint32_t> childrenOf(const plugins::capsule::Capsule& capsule,
                                                                    std::uint32_t node);

/// @return Whether @p node is @p ancestor or one of its descendants.
[[nodiscard]] AYLO_EDITOR_API bool isInSubtree(const plugins::capsule::Capsule& capsule, std::uint32_t node,
                                               std::uint32_t ancestor);

/// @return @p base if no child of @p parent has it, else the first of `base2`, `base3`... none has. A name that is not
/// valid gives "Node".
[[nodiscard]] AYLO_EDITOR_API std::string uniqueChildName(const plugins::capsule::Capsule& capsule,
                                                          std::uint32_t parent, std::string_view base);

/// @return A copy of @p source, at the same path, with @p edit applied: the nodes are numbered again, each parent
/// before its children, and a moved node whose name a new sibling before it has gets another one (uniqueChildName()).
/// The entity fields follow their nodes (plugins/capsule/NodeReference.hpp); one naming a removed node then names no
/// node.
/// @throws plugins::capsule::exceptions::CapsuleException When @p edit removes the root, or moves a node into its own
/// subtree or the root anywhere.
/// @pre A node @p edit moves is not one it removes.
[[nodiscard]] AYLO_EDITOR_API TreeCopy editTree(const plugins::capsule::Capsule& source,
                                                const ecs::Components& components, const TreeEdit& edit);

/// @return editTree()'s copy alone.
[[nodiscard]] AYLO_EDITOR_API plugins::capsule::Capsule copyCapsule(const plugins::capsule::Capsule& source,
                                                                    const ecs::Components& components,
                                                                    const TreeEdit& edit = {});

/// @return @p nodes in their order without the root, the nodes repeated and those in the subtree of another of them:
/// what is removed, duplicated or moved when they are all selected.
[[nodiscard]] AYLO_EDITOR_API std::vector<std::uint32_t> topmostNodes(const plugins::capsule::Capsule& capsule,
                                                                      std::span<const std::uint32_t> nodes);

/// @brief Adds a child to @p parent, named @p name or, if a sibling has it, a free name like it (uniqueChildName()),
/// that instances @p instance if given.
/// @return Its index.
AYLO_EDITOR_API std::uint32_t addChild(plugins::capsule::Capsule& capsule, std::uint32_t parent, std::string_view name,
                                       std::optional<plugins::capsule::CapsuleRef> instance = std::nullopt);

/// @brief Where placeInstance() puts a capsule: a point of the 2D or of the 3D world, in the parent's axes.
struct Placement {
    std::optional<glm::vec2> at2D;  ///< Sets the position of the instance's Transform2D.
    std::optional<glm::vec3> at3D;  ///< Sets the position of the instance's Transform3D.
};

/// @brief Moves @p node by @p offset: the position of the transform it has, in 2D, in 3D or both.
AYLO_EDITOR_API void moveNode(plugins::capsule::CapsuleNode& node, ecs::Components& components,
                              const Placement& offset);

/// @brief Gives @p node of @p target the transform that leaves it where @p sourceNode of @p source is, under the
/// parent it has now: what moving a node in the tree does, so nothing moves on the screen.
/// @details In 2D, in 3D or both, as the transforms it has. As in the world, a parent without the transform of a
/// family is the origin of that family. A turned node under a parent scaled differently on each axis is approximate
/// (plugins::transform::toLocal()).
AYLO_EDITOR_API void keepPose(plugins::capsule::Capsule& target, std::uint32_t node,
                              const plugins::capsule::Capsule& source, std::uint32_t sourceNode,
                              ecs::Components& components);

/// @brief Adds to @p parent a node instancing the capsule file @p path, named after the file (uniqueChildName()), at
/// @p where: what the Scene panel does with a capsule dropped on it.
/// @details The instance's transform starts from the one the placed capsule's root has, so only its position changes.
/// A point of the other dimension than the capsule's root (a 2D point for a root with a Transform3D only) is ignored:
/// the instance stays where the capsule puts it.
/// @return The new node's index.
AYLO_EDITOR_API std::uint32_t placeInstance(plugins::capsule::Capsule& capsule,
                                            const plugins::capsule::Capsules& capsules, ecs::Components& components,
                                            std::uint32_t parent, std::string_view path, const Placement& where);

/// @brief Renames @p node, not the root.
/// @return False, renaming nothing, if @p name is not valid or a sibling has it.
AYLO_EDITOR_API bool renameNode(plugins::capsule::Capsule& capsule, std::uint32_t node, std::string_view name);

/// @brief Defines @p capsule in the world's Capsules, replacing the one with its id, and asks the capsule plugin to
/// respawn in the next frame what was spawned from it (ReloadedCapsules).
AYLO_EDITOR_API void commit(ecs::World& world, plugins::capsule::Capsule capsule);

/// @brief Asks the capsule plugin to respawn in the next frame what was spawned from the capsule @p id, as it is now.
AYLO_EDITOR_API void respawn(ecs::World& world, plugins::capsule::CapsuleId id);

/// @brief Shows the capsule @p id in the world, as the level being played (loadCapsule()): the one shown before goes.
/// @return Why it could not be spawned; nothing when it was.
AYLO_EDITOR_API std::optional<std::string> open(ecs::World& world, plugins::capsule::CapsuleId id);

/// @brief Writes the capsule @p id to its file, under @p assets (format::writeCapsule()).
/// @return Why it could not be written; nothing when it was.
AYLO_EDITOR_API std::optional<std::string> save(const ecs::World& world, plugins::capsule::CapsuleId id,
                                                const std::filesystem::path& assets);

/// @brief Creates the capsule file @p path (in the assets, with a capsule file's extension), with a root only, and
/// reads it into the world's Capsules.
/// @param placed The world its root is placed in: it then moves with what it is put in; none: the root is empty.
/// @return Why it could not be made: a bad extension, a file that exists, a folder that cannot be made.
AYLO_EDITOR_API std::optional<std::string> createCapsuleFile(ecs::World& world, const std::filesystem::path& assets,
                                                             std::string_view path,
                                                             std::optional<SceneMode> placed = std::nullopt);

/// @brief Reads the capsule files @p paths names (in the assets) again into the world's Capsules (CapsuleFiles).
/// @return The errors of the files that could not be read.
AYLO_EDITOR_API std::vector<std::string> readFiles(ecs::World& world, std::span<const std::string> paths);

}  // namespace aylo::editor::scene
