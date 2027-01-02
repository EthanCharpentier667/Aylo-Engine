/*
** EPITECH PROJECT, 2026
** aylo
** File description:
** Panels
*/

#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include "aylo/contract/platform/IPlatform.hpp"
#include "aylo/contract/renderer/IRenderer.hpp"
#include "editor/EditorState.hpp"
#include "editor/Export.hpp"
#include "editor/scene/ObjectTemplates.hpp"
#include "editor/scene/SceneCamera.hpp"
#include "editor/server/ServerSupervisor.hpp"
#include "plugins/capsule/Capsule.hpp"

/// @brief The panels of the editor: each one draws its own ImGui window, once a frame, if its flag in the EditorState
/// says it is open.
namespace aylo::editor::panels {

enum class PreviewSlot : std::uint8_t;

/// @brief The main menu bar: File (Save, Quit), Edit (Undo, Redo), View (the panels, the layout), the Play / Pause /
/// Step / Stop buttons, what is being edited and the last message.
AYLO_EDITOR_API void drawToolbar(EditorState& state, contract::platform::IPlatform& platform);

/// @brief Undoes the newest edit of what is shown (Edit > Undo, Ctrl+Z): of the scene or actor being edited (not
/// while playing), of the material the Inspector shows, of the particle effect the Particles panel shows, or of the
/// animation graph the Animator panel shows.
AYLO_EDITOR_API void undoEdit(EditorState& state);

/// @brief Redoes the newest undone edit of what is shown (Edit > Redo, Ctrl+Shift+Z or Ctrl+Y).
AYLO_EDITOR_API void redoEdit(EditorState& state);

/// @return The Edit menu's text for the next undo (or redo, @p redo), with what it takes back: "Undo Move 'ship'";
/// none: there is nothing to undo.
[[nodiscard]] AYLO_EDITOR_API std::optional<std::string> nextEditText(const EditorState& state, bool redo);

/// @brief Duplicates the nodes selected in the capsule being edited (Edit > Duplicate, Ctrl+D), and selects the
/// copies. Nothing while playing, or with only the root selected.
AYLO_EDITOR_API void duplicateSelection(EditorState& state);

/// @brief Removes the nodes selected in the capsule being edited, with their subtrees (Edit > Delete, the Delete key
/// in the Hierarchy), and selects the root. Nothing while playing; the root stays.
AYLO_EDITOR_API void deleteSelection(EditorState& state);

/// @brief The submenus of the Create menu, one per group of scene::getObjectTemplates(), to draw in a menu; an object
/// the project cannot make is greyed out, its tooltip saying what is missing.
/// @return The object clicked; null: none.
[[nodiscard]] AYLO_EDITOR_API const scene::ObjectTemplate* createObjectItems(EditorState& state);

/// @brief The keys that act on the nodes selected, while the current window has the keyboard and no text is typed:
/// Ctrl+C, Ctrl+X, Ctrl+V, Ctrl+Shift+V (as a child), F2 and Delete.
AYLO_EDITOR_API void useEditKeys(EditorState& state);

/// @brief Asks which file to save @p node in (saveAsCapsule()), a free one in @p folder of the assets proposed.
AYLO_EDITOR_API void askSaveCapsule(EditorState& state, std::uint32_t node, const std::string& folder);

/// @brief Asks the name of a new scene, then makes and opens it.
AYLO_EDITOR_API void askNewScene(EditorState& state);

/// @brief Shows the scenes of the assets, to open one.
AYLO_EDITOR_API void askOpenScene(EditorState& state);

/// @brief Says over the last item that no scene is open, with buttons to make one and to open one.
AYLO_EDITOR_API void offerScene(EditorState& state);

/// @brief The popup these open. Called once a frame, after the panels.
AYLO_EDITOR_API void drawDialogs(EditorState& state);

/// @brief Ends the step of the history of the capsule being edited once no widget is held and no gizmo dragged, so a
/// slider dragged over many frames undoes in one go. Called once a frame, after the panels.
AYLO_EDITOR_API void endEditStep(EditorState& state);

/// @brief The Export panel (File > Export...): exports the game as a player gets it, with only the plugins it needs
/// and its files in one pack, the same as `aylo-export`, then shows what was kept and why.
AYLO_EDITOR_API void drawExportPanel(EditorState& state);

/// @brief The Project settings window (File > Project settings...): the plugins of the game and the settings of
/// `project.luau` (project/SettingsCatalog.hpp), changed in the text of the file where they are written, all at once
/// when applied. What the file computes is shown, and left to it.
AYLO_EDITOR_API void drawProjectSettingsPanel(EditorState& state);

/// @brief The Game panel: shows the scene the renderer draws into a texture, as big as the panel, and tells the input
/// bridge where it is so the mouse and the keyboard reach the game only when they should.
AYLO_EDITOR_API void drawGamePanel(EditorState& state, contract::renderer::IRenderer& renderer);

/// @brief The Scene panel, after Unity's Scene view: the world from the editor's own camera, through the renderer's
/// preview, docked with the Game panel. In 3D: right mouse + WASD/QE flies (Shift: faster), the middle mouse pans,
/// Alt + left mouse orbits, the wheel comes closer; in 2D: the middle mouse (or Alt + left) pans, the wheel zooms. A
/// click selects the entity under the mouse (its node while editing), F frames it, W, E and R pick the move, rotate and
/// scale gizmo, whose handles drag the selection's Transform (written to its node when the drag ends).
AYLO_EDITOR_API void drawScenePanel(EditorState& state, contract::renderer::IRenderer& renderer);

/// @brief The rest of the current window as a view of the world from @p camera, the renderer's preview @p slot, with
/// all the Scene panel does in it: its tools, its gizmos and what is dropped on it. The Scene panel and the Actor tabs.
AYLO_EDITOR_API void drawSceneView(EditorState& state, contract::renderer::IRenderer& renderer,
                                   scene::SceneCamera& camera, PreviewSlot slot);

/// @brief The Hierarchy panel: while editing a scene, the tree of its nodes, to select, add, delete and move them (drag
/// one onto another, or drop a capsule file to place an instance of it); while playing, the entities of the world,
/// by their parents, named by their Name.
AYLO_EDITOR_API void drawHierarchyPanel(EditorState& state);

/// @brief The Inspector panel: the components of the selected node of the scene, or of the selected entity while
/// playing, with their fields editable in place, and components to add and remove.
AYLO_EDITOR_API void drawInspectorPanel(EditorState& state);

/// @brief The Inspector's view of a material file (EditorState::inspectedMaterial): its shader (picked in a list), the
/// shader's uniforms by type, starting from its defaults, and its textures (drop an image), applied at once to every
/// drawing using it; Save writes the file.
AYLO_EDITOR_API void drawMaterialInspector(EditorState& state);
/// @brief Makes the whole window being drawn, the Inspector, take a `.glsl` file dropped on it as the shader of the
/// material it shows.
AYLO_EDITOR_API void dropOnMaterial(EditorState& state);
/// @brief The Inspector's view of a file of the assets (EditorState::inspectedAsset): what it is, the material edited
/// if it is one, and at the bottom, in a part whose height can be dragged, its picture (preview::AssetPreview).
AYLO_EDITOR_API void drawAssetInspector(EditorState& state);
/// @brief Writes the material the Inspector shows to its file.
AYLO_EDITOR_API void saveMaterial(EditorState& state);
/// @brief The Assets panel: the files of the game's assets, to open a scene, make new scenes, actors and folders,
/// rename and delete, and drag a file onto a node or a field.
AYLO_EDITOR_API void drawAssetsPanel(EditorState& state);

/// @brief Opens the capsule file @p path (in the assets) as the scene being edited, reading it first if it is not
/// known yet, and shows it in the world. Refused while playing; what went wrong goes to the status line.
AYLO_EDITOR_API void openScene(EditorState& state, const std::string& path);

/// @brief The Particles panel: the particle effects of the game, edited in place (the emitters playing one restart
/// with it, in the editor's view even while editing), a preview at the middle of the view, and "Copy as Luau", the
/// `engine.assets.particle` table of the effect, to paste in the script that makes it.
AYLO_EDITOR_API void drawParticlesPanel(EditorState& state);

/// @brief Reads the effect file @p path (in the assets) if it is not known yet, and shows it in the Particles panel.
AYLO_EDITOR_API void openEffect(EditorState& state, const std::string& path);

/// @brief The Animator panel: the animation graph opened (openAnimGraph()) as a node graph per layer, its parameters
/// on the left, the state or transition selected in an inspector on the right. Each edit is checked by writing the
/// graph and reading it back, applied in place (the animators running it follow at once) and undone with Ctrl+Z; Save
/// writes the file. "Preview" runs the graph on the Animation panel's model, its parameters set by hand.
AYLO_EDITOR_API void drawAnimatorPanel(EditorState& state, contract::renderer::IRenderer& renderer);

/// @brief Reads the graph file @p path (in the assets) if it is not known yet, and shows it in the Animator panel.
AYLO_EDITOR_API void openAnimGraph(EditorState& state, const std::string& path);

/// @brief Shows the file @p path, a model or a capsule, in the Animation panel, in place of what it showed; the panel
/// says why not otherwise.
AYLO_EDITOR_API void openPreview(EditorState& state, const std::string& path);

/// @brief Opens, in the Animation panel, the character just selected (EditorState::getSelectedAnimated()), running its
/// graph. What the user opens or closes after that stays so until another is selected.
AYLO_EDITOR_API void followInPreview(EditorState& state);

/// @brief Opens, in the Animator panel, the graph of the character just selected, unless the one shown has changes that
/// only Save keeps.
AYLO_EDITOR_API void followInAnimator(EditorState& state);

/// @brief Saves the graphs changed since they were saved, unless the user turned it off (EditorState::autoSaveGraphs):
/// before what reads their files, or ends the editor.
/// @return Whether none is left to save.
AYLO_EDITOR_API bool saveChangedGraphs(EditorState& state);

/// @brief Saves them once nothing changed for a moment. Called each frame.
AYLO_EDITOR_API void autoSaveGraphs(EditorState& state);

/// @brief The Actor windows: one tab per capsule opened alone (openPrefab()), docked with the Game panel, which goes on
/// showing the game. The tab in front is drawn from the renderer's preview and edited; the wheel zooms. None while no
/// capsule is open alone.
AYLO_EDITOR_API void drawActorPanel(EditorState& state, contract::renderer::IRenderer& renderer);

/// @brief The Animation panel: a model or a capsule dropped on it, alone at anim::kPreviewOrigin, seen from an orbit
/// camera through the renderer's preview, with its clips to play, pause, scrub, slow down and loop. Play ends it.
AYLO_EDITOR_API void drawAnimationPanel(EditorState& state, contract::renderer::IRenderer& renderer);

/// @brief Opens the capsule file @p path alone (prefab mode), in an Actor tab next to the Game panel, brought to the
/// front: the Hierarchy and the Inspector edit it until it is closed. A capsule already open gets its tab back instead
/// of a new one. Refused while playing.
AYLO_EDITOR_API void openPrefab(EditorState& state, const std::string& path);

/// @brief Deletes the files and folders @p paths of @p root from the disk. Those the editor had open are closed.
/// @return How many were deleted; the status line says the first that could not be.
AYLO_EDITOR_API std::size_t deleteAssets(EditorState& state, AssetRoot root, const std::vector<std::string>& paths);

/// @brief Closes the Actor tab of the capsule @p id. If it was the one shown, the scene is edited again.
AYLO_EDITOR_API void closeActor(EditorState& state, plugins::capsule::CapsuleId id);

/// @brief Edits the scene again, the actor shown alone keeping its tab: what clicking the Scene panel does.
AYLO_EDITOR_API void editScene(EditorState& state);

/// @brief Leaves prefab mode: every Actor tab closes, and the scene is edited again.
AYLO_EDITOR_API void closePrefab(EditorState& state);

/// @brief Keeps in the session what is being edited (EditorSession::kept), for the next App's editor: the scene, the
/// actor tabs, the selection by node paths, the Scene camera, and the unsaved capsules as text, written again only
/// when one changed or was saved. Nothing is kept while playing: the last edit's state stays.
AYLO_EDITOR_API void keepEditor(EditorState& state);

/// @brief Opens again what the session kept: the unsaved capsules first, then the scene, the actor tabs, the actor
/// shown, the selection and the Scene camera. A capsule, scene, actor or node that no longer exists is dropped with a
/// line in the Console.
AYLO_EDITOR_API void restoreEditor(EditorState& state);

/// @brief The Console panel: the program's output (the scripts' `print`, the engine's and the renderer's messages),
/// filtered by kind and by text, errors and warnings in colour.
AYLO_EDITOR_API void drawConsolePanel(EditorState& state);

/// @brief The Server panel: runs the game's server as a child process (start, stop, restart, its log), shows its status
/// and its clients through the admin channel (kick), sets the network simulation, inspects and edits the server's world
/// (entities, components, spawn, despawn, pause, step), and launches detached clients. It also keeps watching the
/// server and the clients while closed.
AYLO_EDITOR_API void drawServerPanel(EditorState& state);

/// @return How the Server panel starts the server now: its game folder, port and flags as typed. Play online starts the
/// server the same way.
[[nodiscard]] AYLO_EDITOR_API server::ServerOptions serverOptionsOf(const EditorState& state);

/// @brief The Stats panel: the frame rate, the plot of the last frame times, and what the renderer drew.
AYLO_EDITOR_API void drawStatsPanel(EditorState& state, const contract::renderer::IRenderer& renderer);

/// @brief The Plugins panel: the plugins added to the App in the order they were recorded, each with its kind (engine
/// or game), the plugins it requires and those that require it, a filter, and the plugins registered but not added.
AYLO_EDITOR_API void drawPluginsPanel(EditorState& state);

/// @brief The Behaviours panel: every Behaviour of the game (behaviour::catalogBehaviours()), with its hooks, a button
/// that opens its script, the capsule nodes that carry it (a click opens the capsule on the node), and how many
/// entities have it now (while playing, a button shows them in the Hierarchy). A Behaviour runs only on the entities
/// that carry it, so this is where the code that runs comes from.
AYLO_EDITOR_API void drawBehavioursPanel(EditorState& state);

}  // namespace aylo::editor::panels
