/*
** EPITECH PROJECT, 2026
** aylo
** File description:
** EditorState
*/

#pragma once

#include <array>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <glm/ext/vector_float2.hpp>
#include <glm/ext/vector_float3.hpp>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <unordered_map>
#include <variant>
#include <vector>

#include "aylo/contract/platform/IPlatform.hpp"
#include "aylo/contract/renderer/view/ScenePreview.hpp"
#include "aylo/ecs/entity/Entity.hpp"
#include "core/asset/AssetId.hpp"
#include "editor/EditorSession.hpp"
#include "editor/Export.hpp"
#include "editor/anim/AnimationPreview.hpp"
#include "editor/anim/PartPreview.hpp"
#include "editor/behaviour/BehaviourCatalog.hpp"
#include "editor/console/ConsoleLog.hpp"
#include "editor/graph/NodeGraph.hpp"
#include "editor/gui/GuiContext.hpp"
#include "editor/gui/GuiInput.hpp"
#include "editor/panels/AssetKind.hpp"
#include "editor/panels/AssetSelection.hpp"
#include "editor/play/PlaySession.hpp"
#include "editor/preview/AssetPreview.hpp"
#include "editor/preview/Thumbnails.hpp"
#include "editor/process/ClientLauncher.hpp"
#include "editor/scene/EditorLight.hpp"
#include "editor/scene/Gizmo.hpp"
#include "editor/scene/History.hpp"
#include "editor/scene/Isolation.hpp"
#include "editor/scene/ObjectTemplates.hpp"
#include "editor/scene/Picking.hpp"
#include "editor/scene/SceneCamera.hpp"
#include "editor/scene/Timeline.hpp"
#include "editor/server/ServerPanelState.hpp"
#include "editor/server/ServerSupervisor.hpp"
#include "plugins/animation/AnimGraph.hpp"
#include "plugins/capsule/Capsule.hpp"
#include "plugins/particle/ParticleEffect.hpp"
#include "plugins/shader/Material.hpp"
#include "plugins/transform/Transform.hpp"

namespace aylo::ecs {
class App;
class World;
}  // namespace aylo::ecs

namespace aylo::editor {

/// @brief What the Assets panel is asking for, through its popup.
/// @brief The folder of the game the Assets panel browses.
enum class AssetRoot : std::uint8_t {
    kAssets,   ///< `assets/`: capsules, images, sounds...
    kScripts,  ///< `scripts/`: the Luau the game runs.
};

enum class AssetAction : std::uint8_t {
    kNone,          ///< Nothing.
    kNewScene,      ///< A new `.scene` in the target folder.
    kNewActor,      ///< A new `.actor` in the target folder.
    kNewFolder,     ///< A new folder in the target folder.
    kNewMaterial,   ///< A new `.material` in the target folder.
    kNewBehaviour,  ///< A new Behaviour in `scripts/behaviours/`, whatever the target folder.
    kNewScript,     ///< A new Luau module in the target folder of `scripts/`.
    kRename,        ///< A new name for the target file or folder.
    kDelete,        ///< Removing the target file or folder.
};

/// @brief Another node selected while a gizmo handle is dragged: it moves as the dragged one does.
struct SceneFollower {
    ecs::Entity entity;                       ///< Its entity.
    std::uint32_t node{0};                    ///< Its node, written back when the drag ends.
    plugins::transform::Transform3D start3D;  ///< Its Transform3D when the drag began.
    plugins::transform::Transform2D start2D;  ///< Its Transform2D when it began.
};

/// @brief A gizmo handle being dragged in the Scene panel.
struct SceneDrag {
    ecs::Entity entity;                       ///< The entity moved; its Transform changes as it goes.
    scene::GizmoHandle handle;                ///< The handle, as it was when the drag began.
    plugins::transform::Transform3D start3D;  ///< The entity's Transform3D when it began.
    plugins::transform::Transform2D start2D;  ///< Its Transform2D when it began.
    bool spatial{true};                       ///< Whether it moves the Transform3D (else the 2D one).
    float startX{0.0F};                       ///< The mouse when it began, in panel pixels.
    float startY{0.0F};                       ///< The mouse when it began, in panel pixels.
    std::optional<std::uint32_t> node;        ///< The node written back when it ends; none: while playing.
    std::vector<SceneFollower> followers;     ///< The other nodes selected, moved along; none while playing.
    std::optional<glm::vec3> center3D;        ///< What they all turn and scale around (GizmoPivot::kCenter), in 3D.
    std::optional<glm::vec2> center2D;        ///< The same in 2D; none: each node around its own origin.
};

/// @brief The nodes selected with EditorState::selectedNode, in a capsule as it was: a change of its tree (a new
/// version, Capsules::define()) numbers its nodes again, and the selection is then dropped.
struct NodeSelection {
    plugins::capsule::CapsuleId capsule;  ///< The capsule they are nodes of.
    std::uint32_t version{0};             ///< Its version when they were selected.
    std::vector<std::uint32_t> nodes;     ///< The nodes, besides EditorState::selectedNode.
};

/// @brief A node inside an instance, unfolded in the Hierarchy and shown by the Inspector: it is its capsule's, so it
/// is read here and edited there.
struct InnerSelection {
    plugins::capsule::CapsuleId capsule;  ///< The capsule edited, which has the instance.
    std::uint32_t instance{0};            ///< The node of it that is the instance.
    std::vector<std::uint32_t> path;      ///< The way to the node from there (scene::findInner()).
};

/// @brief What the Hierarchy showed selected last: when the selection is another, it unfolds and scrolls to it once,
/// and the user may fold it again.
struct RevealedSelection {
    std::optional<plugins::capsule::CapsuleId> capsule;  ///< The capsule edited; none while playing.
    std::optional<std::uint32_t> node;                   ///< Its node.
    std::vector<std::uint32_t> path;                     ///< The way inside it, when it is an instance.
    ecs::Entity entity;                                  ///< The entity, while playing.
    bool operator==(const RevealedSelection& other) const = default;
};

/// @brief A character selected, as the animation panels follow it: one that differs from the last followed is opened in
/// them. It names the node, not its entity, which every edit of the scene spawns again.
struct AnimatedSelection {
    std::optional<plugins::capsule::CapsuleId> capsule;  ///< The capsule edited; none: the game plays.
    std::optional<std::uint32_t> node;                   ///< The node selected in it.
    std::vector<std::uint32_t> inner;                    ///< The way to the one inside it, if it is an instance.
    ecs::Entity playing;                                 ///< While the game plays, the entity selected.
    core::asset::AssetId graph;                          ///< The graph its animator runs; the empty id: none.
    std::string file;                                    ///< The file showing it alone (anim::previewFileOf()).

    [[nodiscard]] bool operator==(const AnimatedSelection& other) const = default;
};

/// @brief The "Active" box of a node that belongs to a capsule the scene instances, changed in the Inspector and not
/// applied to that capsule yet: a scene cannot hold it, since an instance changes only its own root.
struct ActiveChange {
    plugins::capsule::CapsuleId capsule;  ///< The capsule that has the node.
    std::uint32_t node{0};                ///< The node of it to switch on or off.
    bool active{true};                    ///< What the box says.
};

/// @brief A node the Inspector is locked on: found again by its path once the tree of its capsule changed.
struct LockedNode {
    plugins::capsule::CapsuleId capsule;  ///< The capsule that has it.
    std::uint32_t node{0};                ///< Its index, in that version of the capsule.
    std::uint32_t version{0};             ///< The version of the capsule the index is of.
    std::string path;                     ///< The path of the node in the capsule ("Boss/Turret"); ".": the root.
};

/// @brief The Inspector is locked on the file it shows (EditorState::inspectedAsset).
struct LockedAsset {};

/// @brief What the Inspector keeps showing whatever is selected: a node, a file, or an entity while playing.
using InspectorLock = std::variant<LockedNode, LockedAsset, ecs::Entity>;

/// @brief A material held over a model, which wears it until the drop or until it leaves (panels::tryMaterial()).
struct MaterialTried {
    ecs::Entity entity;           ///< The model, in the world.
    core::asset::AssetId before;  ///< The material it had.
    bool held{false};             ///< Whether the material was over it this frame.
};

/// @brief A node being renamed in place in the Hierarchy.
struct NodeRename {
    std::uint32_t node{0};         ///< The node, of the capsule edited.
    std::array<char, 256> text{};  ///< What is typed.
    bool started{false};           ///< Whether its field has the keyboard yet.
};

/// @brief What the editor asks in a popup of its own (panels::drawDialogs()).
enum class Dialog : std::uint8_t {
    kNone,         ///< Nothing.
    kSaveCapsule,  ///< The file a node is saved in (panels::saveAsCapsule()).
    kNewScene,     ///< The name of a new scene, opened once made.
    kOpenScene,    ///< Which scene of the assets to open.
};

/// @brief How the editor is set up: from the `editor` settings, or by a test.
struct EditorOptions {
    std::optional<std::filesystem::path> layoutFile;  ///< Where the layout is kept, the window's place next to
                                                      ///< it; empty: not kept; none: the cache.
    std::string scene;                                ///< The scene opened at start (`editor.scene`); empty: none.
    std::string
        textEditor;  ///< The command that opens a file (`editor.textEditor`); empty: shell::defaultTextEditor().
    bool captureOutput{true};  ///< Whether the Console shows the program's output (OutputCapture).
    std::string gameTitle;     ///< The game's window title (`window.title`), shown in the editor's own; empty: none.
    /// The entry points `project.luau` names (`scripts.main`, `server`, `client`), as paths in `scripts/` without their
    /// extension, for the Assets panel to tell them from the other scripts.
    std::vector<std::string> scriptEntries;
    /// What survives from one App to the next (the child server, the Console, Play online); null: the plugin makes
    /// its own, which lives and dies with its App.
    std::shared_ptr<EditorSession> session;
};

/// @brief Everything the editor keeps between two frames: the Dear ImGui context, the bridge that feeds it, the play
/// session, the scene being edited, what the panels show and what they remember. The plugin's two hooks (the event
/// filter and the tool frame) share it, and it goes with them when the App is destroyed.
// The fields are grouped by meaning, not by size.
// NOLINTNEXTLINE(clang-analyzer-optin.performance.Padding)
struct AYLO_EDITOR_API EditorState {
    static constexpr std::size_t kFrameHistory = 120;  ///< How many frame times the Stats panel plots.

    /// @param app The App the editor runs in; it must outlive the state.
    /// @param layoutFile Where the layout of the panels is kept; empty: it is not.
    /// @param session What outlives the App: the child server, the Console, the steps of Play online.
    EditorState(ecs::App& app, const std::filesystem::path& layoutFile, std::shared_ptr<EditorSession> session);
    ~EditorState() = default;
    EditorState(const EditorState& other) = delete;
    EditorState& operator=(const EditorState& other) = delete;
    EditorState(EditorState&& other) = delete;
    EditorState& operator=(EditorState&& other) = delete;

    std::shared_ptr<EditorSession> session;    ///< What outlives this App; the members below point into it.
    ecs::App* app;                             ///< The App: its schedules (pause) and its world.
    ecs::World* world;                         ///< What the panels show: the App's world.
    std::unique_ptr<gui::GuiContext> context;  ///< The ImGui context, destroyed with the editor.
    std::shared_ptr<gui::GuiInput> input;      ///< Feeds ImGui; shared with the window's event filter.
    play::PlaySession play;                    ///< Whether the game is being played, and what Stop puts back.
    std::filesystem::path assets;              ///< The game's assets (AssetDirectory); empty: none.
    std::filesystem::path scripts;             ///< The game's scripts, next to its assets; empty: none.
    std::vector<std::string> scriptEntries;    ///< The entry points (EditorOptions::scriptEntries).

    std::optional<plugins::capsule::CapsuleId> scene;  ///< The scene open; none: no scene is.
    std::optional<scene::Isolation> prefab;  ///< The actor shown alone (prefab mode), over the scene; none: not.
    std::vector<plugins::capsule::CapsuleId> actors;  ///< The actors open, one tab each; prefab shows one of them.
    std::unordered_map<plugins::capsule::CapsuleId, scene::ActorView> actorViews;  ///< What each actor is seen through.
    std::optional<plugins::capsule::CapsuleId> focusActor;  ///< The actor whose tab to bring to the front next frame.
    std::optional<std::uint32_t> selectedNode;              ///< The node of the edited capsule the Inspector shows.
    std::optional<NodeSelection> alsoSelected;              ///< The other nodes selected (Ctrl+click, Shift+click).
    RevealedSelection revealed;                             ///< What the Hierarchy unfolded to show last.
    std::optional<InnerSelection> selectedInner;            ///< The node inside the instance selected; none: itself.
    std::optional<ActiveChange> activeChange;  ///< What the box of the node shown waits to apply; none: as it is.
    std::string openNext;  ///< The capsule the Inspector's buttons open alone, once it is drawn; "": none.
    std::optional<std::uint32_t> openNextNode;         ///< The node to select in it; none: its root.
    std::vector<std::uint32_t> hierarchyOrder;         ///< The nodes the Hierarchy drew last, top to bottom.
    std::optional<NodeRename> renaming;                ///< The node being renamed in place; none: none is.
    std::optional<plugins::capsule::Capsule> copied;   ///< The nodes copied (scene::copyNodes()); none: none were.
    scene::ObjectAssets objectAssets;                  ///< What the objects of the Create menu show at first.
    Dialog dialog{Dialog::kNone};                      ///< What the editor's popup asks.
    bool openDialog{false};                            ///< Whether that popup opens this frame.
    std::uint32_t dialogNode{0};                       ///< Dialog::kSaveCapsule: the node saved.
    std::array<char, 256> dialogText{};                ///< The text its field starts with, then what is typed.
    std::vector<plugins::capsule::CapsuleId> unsaved;  ///< The capsules changed since they were saved or opened.
    scene::History history;                            ///< The undo and redo of the capsules edited.
    scene::KeyedHistory<core::asset::AssetId, plugins::shader::Material>
        materialHistory;  ///< The undo and redo of the materials edited in the Inspector.
    scene::KeyedHistory<core::asset::AssetId, plugins::particle::ParticleEffect>
        effectHistory;  ///< The undo and redo of the particle effects edited.
    scene::KeyedHistory<core::asset::AssetId, plugins::animation::AnimGraph>
        graphHistory;            ///< The undo and redo of the animation graphs edited in the Animator panel.
    std::uint64_t editClock{0};  ///< Stamps the steps of all of them: Undo takes back the newest of what is shown.
    ecs::Entity selected;        ///< The entity the Inspector shows while playing.

    AssetAction assetAction{AssetAction::kNone};  ///< What the Assets panel's popup asks for.
    std::string assetTarget;                      ///< The folder or file of assetAction, in assetActionRoot.
    std::vector<std::string> assetDoomed;  ///< The files and folders the popup asks to delete, in assetActionRoot.
    AssetRoot assetActionRoot{AssetRoot::kAssets};  ///< The folder assetTarget is in.
    AssetRoot assetRoot{AssetRoot::kAssets};        ///< The folder the Assets panel browses.
    bool openAssetPopup{false};                     ///< Whether the popup opens at the end of the panel.
    std::string assetFolder;                        ///< The folder the Assets panel shows, in assetRoot; "": the root.
    std::vector<std::string> assetsDragged;  ///< The files and folders dragged from the panel, in assetsDraggedRoot.
    AssetRoot assetsDraggedRoot{AssetRoot::kAssets};  ///< The folder they are in.
    std::optional<std::string> assetsDroppedIn;  ///< The folder they were dropped in: moved once the panel is drawn.
    panels::AssetSelection assetSelection;       ///< The files and folders selected in the folder shown.
    std::string inspectedAsset;  ///< The file the Inspector shows, in the assets; "": none (a node or an entity).
    panels::AssetKind inspectedKind{panels::AssetKind::kOther};  ///< What that file is.
    std::optional<InspectorLock> inspectorLock;  ///< What the Inspector is locked on; none: it shows what is selected.
    std::string inspectedMaterial;  ///< The same file, when it is a `.material`, edited there; "": it is not.
    std::optional<MaterialTried> materialTried;  ///< The material held over a model; none: none is.
    bool materialUnsaved{false};                 ///< Whether it changed since it was read or saved.
    std::string materialError;                   ///< Why it could not be read; "": it could.
    std::vector<std::string> shaderChoices;      ///< What the list of shaders of a material offers, read when it opens.
    std::vector<std::string> imageChoices;       ///< The same for a texture of a material.
    float assetIconSize{64.0F};                  ///< How big the Assets panel draws an icon, in pixels.
    preview::Thumbnails thumbnails;              ///< The pictures of the files in the Assets panel.
    preview::AssetPreview assetPreview;          ///< The picture of inspectedAsset, in the Inspector.
    float previewHeight{240.0F};                 ///< How high the Inspector draws it, in pixels.
    std::array<char, 64> boneSearch{};           ///< What is typed in the list of bones open (panels::pickBone()).
    std::array<char, 256> maskBone{};            ///< The bone being typed in the mask of a layer.
    std::string maskBoneTyped;                   ///< The same a frame ago: Escape empties the field, not the word.
    bool graphTyping{false};                     ///< Whether a field of the Animator panel was typed in last frame.
    std::array<char, 256> textField{};           ///< The text the rename fields of the Inspector and the Animator edit.
    std::array<char, 256> assetName{};           ///< The name the popup of the Assets panel asks for: its own, as the
                                                 ///< Inspector fills textField with the name of what is selected.
    std::array<char, 64> filter{};               ///< What the Hierarchy keeps while playing: a component name.
    std::array<char, 64> componentFilter{};      ///< What the Inspector's "Add component" list keeps.
    std::string status;                          ///< The last thing that happened, shown in the menu bar.
    bool cursorCaptured{false};                  ///< Whether the game held the cursor captured last frame.
    std::filesystem::path windowFile;  ///< Where the window's placement is kept (WindowFile.hpp); empty: it is not.
    bool windowChanged{false};         ///< Whether the window moved or changed size this frame.
    bool windowUnwritten{false};       ///< Whether its placement is still to be written to windowFile.
    double windowMovedAt{0.0};         ///< When it last moved, in the platform's seconds.
    std::string windowTitle;           ///< The title the first frame gives the window; then empty.
    std::string startScene;            ///< The scene the first frame opens (`editor.scene`); then empty.
    bool restoreKept{false};  ///< Whether the first frame opens what the session kept (EditorSession::kept) instead.
    bool keptChanged{true};   ///< Whether a capsule changed or was saved since the unsaved ones were last kept.
    std::string textEditor;   ///< The command that opens a file in a text editor.
    std::shared_ptr<console::ConsoleLog> console;  ///< The program's output; null if it could not be captured.
    server::ServerSupervisor* supervisor;          ///< The server run as a child process (Server panel); the session's.
    process::ClientLauncher* clients;              ///< The detached clients; the session's.
    server::ServerPanelState& serverPanel;         ///< What the Server panel remembers between frames; the session's.
    std::array<char, 64> pluginFilter{};           ///< What the Plugins panel keeps: a part of a name.
    std::array<char, 128> consoleFilter{};         ///< What the Console keeps: a part of a line.
    std::array<char, 512> consoleInput{};          ///< What is typed in the Console's input line.
    bool focusPrompt{false};                       ///< Whether the next frame gives the input line the keyboard.
    bool promptActive{false};                      ///< Whether the input line had the keyboard in the last frame.
    std::size_t consoleSeen{0};                    ///< The lines the Console has shown, to scroll to new ones.
    bool consoleInfo{true};                        ///< Whether the Console shows the other lines.
    bool consoleWarnings{true};                    ///< Whether it shows the warnings.
    bool consoleErrors{true};                      ///< Whether it shows the errors.
    contract::platform::IPlatform* platform{nullptr};     ///< The window of the frame being built: its clipboard.
    std::string clipboard;                                ///< The clipboard's text, kept for ImGui until its next read.
    std::optional<core::asset::AssetId> selectedEffect;   ///< The particle effect the Particles panel edits.
    std::vector<core::asset::AssetId> unsavedEffects;     ///< The effects changed since they were read or saved.
    std::array<char, 256> effectPath{};                   ///< The path the Particles panel's New and Save as ask for.
    bool effectSaveAs{false};                             ///< Whether its popup saves the effect (else makes one).
    bool openEffectPopup{false};                          ///< Whether the popup opens at the end of the panel.
    ecs::Entity preview;                                  ///< The entity playing that effect for a preview; null: none.
    scene::SceneCamera sceneCamera;                       ///< The Scene panel's camera.
    scene::GizmoTool gizmoTool{scene::GizmoTool::kMove};  ///< The Scene panel's tool (W, E, R).
    scene::GizmoPivot gizmoPivot{scene::GizmoPivot::kPivot};  ///< Around what it turns several nodes (Pivot / Center).
    std::optional<SceneDrag> sceneDrag;                       ///< The gizmo handle being dragged; none: none is.
    scene::EditorLight editorLight;                           ///< What lights the panels of the editor, not the game.
    bool showGrid{true};           ///< Whether the Scene panel and the Actor tabs show the grid of the 3D world.
    bool showCameraInset{true};    ///< Whether they show what the selected camera does, in a corner.
    bool showColliders{true};      ///< Whether they outline the colliders of what is selected.
    bool showAllColliders{false};  ///< Whether they outline every collider.
    bool showBones{true};          ///< Whether they, and the Animation panel, draw the bones of what is selected.
    std::string selectedBone;      ///< The bone clicked in the Hierarchy: the pictures name it; "": none.
    /// The renderer's previews a panel asked for this frame, by panels::PreviewSlot.
    std::array<bool, contract::renderer::kMaxScenePreviews> previewsUsed{};

    double lastTime{0.0};          ///< The platform's time at the previous frame, in seconds.
    bool buildLayout{true};        ///< Whether the first frame docks the panels as by default, if no layout was kept.
    bool dockActor{false};         ///< Whether focusActor's tab is new, so it docks next to the Game panel.
    bool keepTabs{false};          ///< Whether this frame is the first: the tabs in front stay those of the layout.
    int framesToGame{0};           ///< Frames the Game panel still asks for the focus (showGameInFront()).
    int framesToFront{0};          ///< Frames before the Assets and the Scene panels come in front of a default layout.
    bool resetLayout{false};       ///< Whether the next frame docks them as by default anyway.
    bool showGame{true};           ///< Whether the Game panel is open.
    bool showScene{true};          ///< Whether the Scene panel is open.
    bool showHierarchy{true};      ///< Whether the Hierarchy panel is open.
    bool showInspector{true};      ///< Whether the Inspector panel is open.
    bool showAssets{true};         ///< Whether the Assets panel is open.
    bool showStats{true};          ///< Whether the Stats panel is open.
    bool showParticles{true};      ///< Whether the Particles panel is open.
    bool showConsole{true};        ///< Whether the Console panel is open.
    bool showServer{true};         ///< Whether the Server panel is open.
    bool showPlugins{true};        ///< Whether the Plugins panel is open.
    bool showBehaviours{true};     ///< Whether the Behaviours panel is open.
    bool showAnimation{true};      ///< Whether the Animation panel is open.
    std::string animationDropped;  ///< A model dropped on the one shown: which of the two uses.
    std::optional<anim::AnimationPreview> animationPreview;  ///< The model the Animation panel shows; none: none.
    scene::SceneCamera animationCamera{.pivot = anim::kPreviewOrigin + glm::vec3{0.0F, 1.0F, 0.0F},
                                       .pitch = -0.25F,
                                       .distance = 4.0F};  ///< The Animation panel's camera, around the model.
    float animationSpeed{1.0F};                            ///< How fast the Animation panel plays its clip.
    bool animationLoop{true};                              ///< Whether it loops it.
    std::optional<AnimatedSelection> followedPreview;      ///< The character the Animation panel last followed.
    std::optional<AnimatedSelection> followedGraph;        ///< The one the Animator panel last followed.
    std::string animationMessage;                          ///< Why the last model dropped on it was not shown.
    std::optional<anim::PartPreview> partPreview;  ///< What the Animator panel plays alone: a blend or a transition.
    bool partUsed{false};                          ///< Whether the panel played it this frame.
    scene::SceneCamera partCamera{.pivot = anim::kPartOrigin + glm::vec3{0.0F, 1.0F, 0.0F},
                                  .pitch = -0.25F,
                                  .distance = 4.0F};    ///< Its camera, around the model.
    bool showAnimator{true};                            ///< Whether the Animator panel is open.
    std::optional<core::asset::AssetId> selectedGraph;  ///< The animation graph the Animator panel edits.
    std::vector<core::asset::AssetId> unsavedGraphs;    ///< The graphs changed since they were read or saved.
    bool autoSaveGraphs{true};  ///< Whether they are saved by themselves, shortly after their last change.
    std::optional<std::chrono::steady_clock::time_point>
        graphChangedAt;                          ///< When one last changed; none: what is not saved waits for Save.
    graph::NodeGraph animatorGraph;              ///< The Animator panel's view and selection of the graph.
    std::size_t animatorLayer{0};                ///< The layer of the graph it shows.
    glm::vec2 animatorMenuAt{0.0F};              ///< Where its canvas menu was opened, in the graph.
    std::optional<std::uint32_t> animatorBlend;  ///< The blend state it is in, by its node; none: it shows the layer.
    graph::NodeGraph blendGraph;                 ///< The view and the selection in that blend.
    bool blendFrame{true};                       ///< Whether it fits the blend in its view next frame.
    bool animatorFrame{true};                    ///< Whether it fits the layer in its view next frame.
    std::optional<std::size_t> selectedMarker;   ///< The marker the events timeline edits, of its clip.
    bool markerDrag{false};                      ///< Whether the timeline's drag moves that marker.
    std::string animatorMessage;                 ///< Why its last edit was refused; "": none was.
    std::array<char, 256> graphPath{};           ///< The path the Animator panel's New asks for.
    bool openGraphPopup{false};                  ///< Whether that popup opens at the end of the panel.
    std::vector<behaviour::BehaviourEntry> behaviours;  ///< What the Behaviours panel shows (catalogBehaviours()).
    double behavioursRead{-1.0};                    ///< When behaviours was read, in ImGui's seconds; below 0: never.
    bool showExport{false};                         ///< Whether the Export panel is open (File > Export...).
    std::array<float, kFrameHistory> frameTimes{};  ///< The last frames' durations, in milliseconds, as a ring.
    std::size_t frameCursor{0};                     ///< Where the next frame time goes in frameTimes.

    /// @return The capsule the Hierarchy and the Inspector edit: the prefab shown alone, else the scene.
    [[nodiscard]] std::optional<plugins::capsule::CapsuleId> getEdited() const noexcept;

    /// @return The camera of the picture the capsule edited is shown in: the actor's tab, else the Scene panel.
    [[nodiscard]] const scene::SceneCamera& getEditCamera() const;

    /// @return The nodes of the edited capsule selected: selectedNode first, then the others still valid (alsoSelected,
    /// while the capsule keeps its version); empty when no node is.
    [[nodiscard]] std::vector<std::uint32_t> getSelectedNodes() const;

    /// @brief Selects the instance @p instance of the edited capsule, and the node @p path leads to inside it
    /// (scene::findInner()): the one the Inspector shows.
    void selectInner(std::uint32_t instance, std::span<const std::uint32_t> path);
    /// @return The node inside an instance that is selected, as scene::entityOfPicked() takes it; nothing when a node
    /// of the capsule edited is, or none.
    [[nodiscard]] std::optional<scene::PickedNode> getSelectedInner() const;
    /// @return Its entity, or nothing.
    [[nodiscard]] std::optional<ecs::Entity> getSelectedInnerEntity() const;
    /// @return The entity selected, in the game while it plays, else in the capsule edited: the one inside an instance
    /// if that is what is selected. Nothing when none is.
    [[nodiscard]] std::optional<ecs::Entity> getSelectedEntity() const;
    /// @return The character it is or is a part of (anim::animatedOf()); nothing when there is none.
    [[nodiscard]] std::optional<AnimatedSelection> getSelectedAnimated() const;
    /// @brief Opens the Game panel if it is closed, puts its tab in front and gives it the keyboard: a game played is
    /// meant to be seen and to get its keys.
    void showGameInFront() noexcept;

    /// @brief Selects @p nodes of the edited capsule: the first is the one the Inspector shows; none selects nothing.
    void selectNodes(std::span<const std::uint32_t> nodes);

    /// @return Whether the edited capsule changed since it was saved.
    [[nodiscard]] bool isEditedUnsaved() const noexcept;

    /// @brief Notes that the edited capsule changed: it is not saved, and the change can be undone (History), as a step
    /// named @p label ("Move 'ship'") if it starts one.
    void markEditedUnsaved(std::string_view label = {});

    /// @brief Has the Inspector show the file @p path of the assets, of @p kind, in place of the node or the entity;
    /// nothing while it is locked.
    void inspectAsset(const std::string& path, panels::AssetKind kind);

    /// @brief Has the Inspector go back to the node or the entity selected; nothing while it is locked.
    void inspectNoAsset();

    /// @brief Locks the Inspector on what it shows: the file, the node selected, or the entity selected while playing.
    /// Selecting something else then leaves it there, until unlockInspector().
    void lockInspector();

    /// @brief Has the Inspector show what is selected again.
    void unlockInspector();

    /// @return The node of the edited capsule the Inspector shows: the one it is locked on, else the one selected;
    /// nothing if none is, or if it is locked on something else.
    /// @details Unlocks it when the node it was locked on is gone. A node renamed or moved in the tree is followed.
    [[nodiscard]] std::optional<std::uint32_t> resolveInspectedNode();

    /// @brief Notes that the material the Inspector shows changed: it is not saved, and the change can be undone.
    void markMaterialChanged(std::string_view label);

    /// @brief Notes that the particle effect @p id changed: it is not saved, and the change can be undone.
    void markEffectChanged(core::asset::AssetId id, std::string_view label);

    /// @brief Notes that the animation graph @p id changed: it is not saved, and the change can be undone.
    void markGraphChanged(core::asset::AssetId id, std::string_view label);

    /// @brief Notes that the edited capsule changed through the history itself (an undo, a redo): it is not saved.
    void markEditedRestored();

    /// @brief Notes that the edited capsule was saved.
    void markEditedSaved();

    /// @return Which document other than a scene has changes that are not saved, to name it to the user: a reload of
    /// the game loses them, while it keeps the scenes; "": none.
    [[nodiscard]] std::string_view getUnsavedDocument() const noexcept;

    /// @brief Says why what the user asked for is not done: on the status line, and in a notice nobody misses
    /// (gui::Toasts).
    void refuse(std::string reason);

    /// @brief Says what happened, where refuse() says why nothing did: for what the user did not ask for.
    void notify(std::string news);
};

}  // namespace aylo::editor
