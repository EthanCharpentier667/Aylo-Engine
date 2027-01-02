/*
** EPITECH PROJECT, 2026
** aylo
** File description:
** SceneActions
*/

#pragma once

#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "aylo/ecs/component/ComponentInfo.hpp"
#include "aylo/ecs/entity/Entity.hpp"
#include "editor/Export.hpp"
#include "editor/scene/ObjectTemplates.hpp"
#include "editor/scene/SceneEdit.hpp"
#include "plugins/capsule/Capsule.hpp"

namespace aylo::editor {
struct EditorState;
}  // namespace aylo::editor

/// @brief What the menus, the shortcuts and the drops of the panels do to the scene being edited: each one is a step of
/// its history, and selects what it made. None does anything while playing or with nothing open; why one is refused
/// goes to the status line. No ImGui here.
namespace aylo::editor::panels {

/// @return The capsule being edited, while editing; null: none is open, or the game is playing.
[[nodiscard]] AYLO_EDITOR_API const plugins::capsule::Capsule* editedCapsule(const EditorState& state);

/// @brief Selects what was clicked in a picture of the world: @p entity while playing; its node while editing, and for
/// something inside an instance, the instance first, then, when it is the one selected already, the node inside it.
/// @param entity Nothing: nothing is selected.
AYLO_EDITOR_API void selectEntity(EditorState& state, std::optional<ecs::Entity> entity);

/// @return The point @p world of the world the editor shows, in the axes of the root of the capsule edited: where a
/// node placed under that root is put. An actor shown alone is far from the origin (scene::Isolation).
[[nodiscard]] AYLO_EDITOR_API scene::Placement placeInRoot(const EditorState& state, const scene::Placement& world);

/// @brief The place of a node in the tree: under `parent`, before its child `before`, or last.
struct TreePlace {
    std::uint32_t parent{0};              ///< The parent.
    std::optional<std::uint32_t> before;  ///< The child it goes before; none: last.
};

/// @brief Applies @p change to a copy of the capsule being edited, then makes the copy the capsule: a step of its
/// history named @p label.
/// @param change Returns the nodes to select in the copy; nothing: the change is dropped. A CapsuleException it throws
/// drops it too, its message in the status line.
/// @return Whether it was applied.
AYLO_EDITOR_API bool changeScene(
    EditorState& state, const std::string& label,
    const std::function<std::optional<std::vector<std::uint32_t>>(plugins::capsule::Capsule& copy)>& change);

/// @brief Adds an empty node under @p parent, with the transform of the world the Scene panel shows, on the side of its
/// parent (both sides under the root), and starts renaming it.
AYLO_EDITOR_API void createEmpty(EditorState& state, std::uint32_t parent);

/// @brief Adds @p object under @p parent and starts renaming it: under the root, where the Scene camera looks; a UI
/// object in a canvas (scene::findCanvas()).
AYLO_EDITOR_API void createObject(EditorState& state, const scene::ObjectTemplate& object, std::uint32_t parent);

/// @brief Places the asset file @p path: an instance of a capsule, the node that shows any other file
/// (scene::makeAssetObject()), or, for a material, the material of the node @p place is in.
/// @param where The point of the world it goes to; empty: under the root, where the Scene camera looks, elsewhere on
/// its parent.
/// @param world The world it is dropped in, for a file that can be in several.
AYLO_EDITOR_API void placeAsset(EditorState& state, const std::string& path, const TreePlace& place,
                                const scene::Placement& where = {},
                                scene::ObjectWorld world = scene::ObjectWorld::kNone);

/// @brief Adds the bone @p bone to the `exposedBones` of the animator of node @p node, or takes it out (@p exposed
/// false).
AYLO_EDITOR_API void exposeBone(EditorState& state, std::uint32_t node, const std::string& bone, bool exposed);

/// @brief Starts renaming the node selected in the Hierarchy; not the root, whose name is the file's.
AYLO_EDITOR_API void startRename(EditorState& state);

/// @brief Gives @p node the name @p name.
AYLO_EDITOR_API void renameNode(EditorState& state, std::uint32_t node, const std::string& name);

/// @brief Moves @p nodes, with their subtrees, to @p place, keeping their transforms relative to their parent.
AYLO_EDITOR_API void moveNodes(EditorState& state, const std::vector<std::uint32_t>& nodes, const TreePlace& place);

/// @brief Copies the selected nodes with their subtrees (EditorState::copied), to paste in any capsule of this game.
/// @return Whether something was copied.
AYLO_EDITOR_API bool copySelection(EditorState& state);

/// @brief copySelection(), then deletes them.
AYLO_EDITOR_API void cutSelection(EditorState& state);

/// @brief Pastes what was copied under @p parent; none: next to the node selected, or under the root.
AYLO_EDITOR_API void pasteCopied(EditorState& state, std::optional<std::uint32_t> parent = std::nullopt);

/// @brief Saves @p node with its subtree as the capsule file @p path of the assets, replacing the one there, and makes
/// the node an instance of it (scene::extractNode()). The undo gives the nodes back, and leaves the file.
/// @return Whether it was done.
AYLO_EDITOR_API bool saveAsCapsule(EditorState& state, std::uint32_t node, const std::string& path);

/// @brief Gives the capsule that @p node instances the values the node has for @p components, so every other instance
/// of it takes them, and takes them off the node, which gets them from the capsule from now on.
/// @details The capsule's file is written at once, unless it already had changes not saved: it then keeps waiting for a
/// Save. Both the scene and the capsule can undo it, each on its own. A value that cannot be applied
/// (scene::whyNotApplied()) stays on the node, and the status line says why.
AYLO_EDITOR_API void applyToCapsule(EditorState& state, std::uint32_t node,
                                    const std::vector<ecs::ComponentId>& components);

/// @brief Takes the values of @p components off @p node, an instance: it has those of its capsule again, and loses a
/// component its capsule does not have.
AYLO_EDITOR_API void revertToCapsule(EditorState& state, std::uint32_t node,
                                     const std::vector<ecs::ComponentId>& components);

/// @brief Switches node @p node of the capsule @p id on or off, for every instance of it: takes aylo.Disabled off it,
/// or gives it one. Its file is written as applyToCapsule() does; the scene edited does not change.
AYLO_EDITOR_API void setActiveInCapsule(EditorState& state, plugins::capsule::CapsuleId id, std::uint32_t node,
                                        bool active);

/// @return A path of the assets no file has, in @p folder, for @p node saved as a capsule: "props/Crate.capsule".
[[nodiscard]] AYLO_EDITOR_API std::string freeCapsulePath(const EditorState& state, const std::string& folder,
                                                          std::string_view node);

}  // namespace aylo::editor::panels
