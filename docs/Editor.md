# Editor

The editor is the program `aylo-editor`: a static library, `aylo-editor` (`src/aylo/editor/`, target `editor`), whose
plugin `aylo.Editor` the program adds to the engine, and a `main` (`editor/app/main.cpp`). It runs the game inside the "Game" panel of a window of docked panels made with Dear ImGui (the docking
branch), and edits its scenes the way Unity does: while editing, the gameplay is paused and the panels change the
scene's capsule, saved to its file; while playing, they change the running world, and Stop puts the scene back. For what
a game developer does with it, see `manual/pages/editor.md`.

```sh
./aylo-editor examples/games/aylo_duel/game
```

```lua
engine.settings.editor.scene = "scenes/level.scene"  -- optional: the scene opened at start
```

The template of an empty game (`examples/games/template/game/`) names its `scenes/main.scene` and lists the plugins of
every object of the Create menu, so a new project opens on a scene that can be filled at once.

## Where it lives, and why

A program of its own, not a feature of a game and not a mode of the runtime. Game developers make their game in
`aylo-editor` and ship it with `aylo-runtime`, which does not know the editor:

- **Not in `plugins/`.** A game never ships it. It has its own folder, namespace `aylo::editor` and export macro
  `AYLO_EDITOR_API` (empty: the library is static, `AYLO_EDITOR_STATIC`).
- **A program, like the runtime.** `aylo-editor` links `engine` and `editor` (both static), and the Engine loads the
  plugins and backends from their libraries as in `aylo-runtime`. The editor library links the plugin libraries it uses
  (graphics, capsule, particle) for their types, which the Engine opens again by name: one copy, as the same file.
- **In the release zip, its own folder.** `editor/` holds `aylo-editor` next to a copy of `runtime/` (the build
  folder's layout: it loads the plugins next to itself and starts that `aylo-runtime` as its child server), outside
  `runtime/`, which is what a game ships (`docs/release/package.md`).
- **Always a debug run.** `EngineConfig::debug` is true, so `engine.isDebug` is true and hot reload defaults on, even in
  a release build. The check of the game plugins' signatures still follows the build type.
- **Both sides by default.** `RunMode::kStandalone` (both sides in one world, no network: a client alone would not run
  the server's gameplay) as a server with one local client, client 1 (`StandalonePlugin`: `net.ClientConnected` once, the
  keyboard is its input, packets loop back in the world, see `docs/network/design.md`), so a networked game loads and
  plays unchanged. "Play online" rebuilds it as `RunMode::kClient` against a child server (see
  [Playing online](#playing-online)). `--server` is refused. The program adds `aylo.Editor` through `EngineConfig::addPlugins`, reads
  its `editor` settings with `readEditorOptions()`, and gives `engine.args.editor` (true) to the project.
- **Dear ImGui is private to it.** It is the only module that includes `imgui.h` (no header of the editor does). The
  package is `imgui v1.92.9+b-docking`, with none of its backends: the editor does their work through the contracts.

| Folder | Holds |
|---|---|
| `editor/` | `EditorPlugin` (the two hooks, the frame, the default layout), `EditorState` (everything kept between frames) |
| `gui/` | `GuiContext` (the ImGui context and the UI fonts), `Theme` (the Catppuccin Mocha colors, shapes and tone widgets), `GuiInput` (the window's events to ImGui and to the game), `HeldMouse` (which picture a drag began on), `GameViewport`, `GuiMesh` (ImGui's draw data and textures for the renderer) |
| `play/` | `PlaySession`: Play, Pause, Step and Stop; `OnlinePlay`: the steps of Play online |
| `refactor/` | `AssetRename`: the references to a renamed file, in the text of the game's files. See [Renaming a file](#renaming-a-file) |
| `scene/` | `SceneEdit`: the capsule changes (copy a tree with nodes removed or moved, add, rename), commit, open, save, new files; `NodeCopy`: nodes copied, pasted, duplicated, taken out as a capsule; `ObjectTemplates`: what the Create menu and a dropped asset make; `CameraCheck`: whether a camera shows the game; `Isolation`: a capsule shown alone (prefab mode); `Extent`: how big an entity is, to frame it; `Timeline` / `KeyedHistory`: undo and redo of any document by whole copies, and `History`, the capsules' |
| `console/` | `ConsoleLog` (the last lines, from any thread), `OutputCapture` (the process's output into it) |
| `fonts/` | JetBrains Mono Nerd Font, Regular (the text) and Bold (`gui::pushEmphasisFont()`: dark text on a filled button or chip, where thin strokes look faded), with its OFL license. Embedded in the program by `utils.bin2c`, so the editor needs no file at run time; the Nerd Font icons (Font Awesome in the Play controls) come with it |
| `project/` | `ProjectText`: a `project.luau` read and changed in its text; `ProjectDraft`: its changes until they are applied; `SettingsCatalog`: what the window shows. See [Project settings](#project-settings) |
| `shell/` | `TextEditor`: a file opened in an external text editor; `WindowFile`: where the window was |
| `graph/` | `NodeGraph`: a node graph's view, selection and gestures, and its geometry (arrows between node borders, hit tests), for the Animator panel |
| `anim/` | `AnimationPreview`: a model or a capsule shown alone at `kPreviewOrigin` and its clips played, for the Animation panel; `PartPreview`: one part of a graph played alone, for the Animator panel |
| `preview/` | What an asset looks like: `ModelFile` (a model read by any thread, its images shrunk), `Subject` (what a picture shows of a material, a capsule or a model, and the `Picture` framed on it), `Thumbnails` (the Assets panel's) and `AssetPreview` (the Inspector's). See [Pictures of the assets](#pictures-of-the-assets) |
| `panels/` | The panels, `FieldEditor` (the widgets of a reflected value, the drag-and-drop of assets), `AssetChoices` (the files an asset field can hold), `SceneActions` (what the menus, keys and drops do to the scene), `Notice` (a message over a picture), `Dialogs` and `WorldView` |

`play/`, `scene/`, `preview/`, `anim/`, `graph/`, `console/` and `shell/` include no ImGui: the tests (`tests/plugins/EditorPlaySessionTests.cpp`,
`EditorSceneEditTests.cpp`, `EditorObjectTests.cpp`, `EditorPreviewTests.cpp`, `EditorHistoryTests.cpp`, `EditorTimelineTests.cpp`, `EditorIsolationTests.cpp`, `EditorConsoleTests.cpp`, `EditorPluginInfoTests.cpp`, `EditorAssetKindTests.cpp`, `EditorAnimationPreviewTests.cpp`, `EditorNodeGraphTests.cpp`) drive them without a window.

## How it reaches the screen and the window

The editor knows no GLFW and no Vulkan. What it needs from the backends is in the contracts, as plain data any tool can
use:

| Need | Where |
|---|---|
| Draw triangles over the frame | `IRenderer::drawMesh(const Mesh&)`: indexed triangles in framebuffer pixels, a texture and a clip per command (`contract/renderer/drawing/Mesh.hpp`) |
| A second picture of the world | `IRenderer::setScenePreview(slot, preview)` draws the world again from another view into a texture of its own, up to `kMaxScenePreviews` of them; `getPreviewTexture(slot)` gives it |
| A picture of one asset | `IRenderer::drawPicture(picture, texture)` draws a few models, sprites and shapes with lights of their own into a texture that is kept (`contract/renderer/view/Picture.hpp`) |
| Show the game inside a panel | `IRenderer::setSceneSize(size)` draws the scene into a texture of that size instead of the window; `getSceneTexture()` gives it, `getSceneSize()` is the window the game sees |
| Read what the frame drew | `IRenderer::getFrameStats()` (`contract/renderer/stats/FrameStats.hpp`) |
| Copy and paste | `IPlatform::setClipboardText()`, `getClipboardText()` (GLFW implements them), behind ImGui's clipboard |
| See the window's events first | the graphics plugin's `PlatformEventFilter` resource |
| Run a frame over the game | the graphics plugin's `ToolFrame` resource |

All of them are optional in the contracts: a renderer without them ignores the meshes, draws the scene into the window
and reports nothing. The Vulkan renderer implements them (`rendering/MeshPass.hpp`, `shaders/mesh.vert` and
`mesh.frag`, and the scene texture in `VulkanRenderer`, see `docs/Vulkan.md`).

### The two hooks of the graphics plugin

The editor adds no system. It sets two resources the graphics plugin inserted, so it needs no order against the plugins
that draw (the scheduler refuses two Render systems that touch the `Backend` without an order, and the graphics plugin
owns it):

- **`PlatformEventFilter`** (`plugins/graphics/PlatformEventFilter.hpp`): `aylo.graphics.events` calls it for each event
  before it becomes an ECS event. It may change the event, or return false to hide it from the game. The renderer is
  resized by the real `Resized` events whatever it decides.
- **`ToolFrame`** (`plugins/graphics/ToolFrame.hpp`): `aylo.graphics.endFrame` calls it after the overlay, just before
  the renderer ends the frame, with the platform and the renderer. It is not called while the window is minimized.
- **Cursor capture, only in the Game panel.** While the editor's `ToolFrame` draws, the graphics plugin captures the
  cursor a game wants only while `ToolFrame::lendsCursor` is set. `lendCursor()` (in `EditorPlugin.cpp`, each frame
  after the Game panel) sets it while the game plays (not paused), the Game panel has the focus and Escape did not free
  it (`gui::GuiInput::lendsCursor()`), and tells the input bridge whether the game holds the cursor: then every mouse
  event goes to the game, not ImGui, and Escape frees it (`GuiInput::isCursorFreed()`) whatever the game does, until a
  click on the picture of the game. See `docs/Input.md#cursor-lock`.

The editor reads and writes the world from that callback, which is not a system with declared access: it runs on the
main thread where nothing else runs, and the scheduler is serial. A parallel scheduler would need it to be an exclusive
system.

## Editing, playing

The editor starts **editing**: `Schedules::setPaused(true)` (`ecs`). A paused frame runs Startup, PreUpdate, PostUpdate
and Render, but neither FixedUpdate nor Update: the events come in, the global transforms and the
particles still run, the gameplay does not move. The animators are held (`anim::addHoldAnimatorsSystems()`, through the
animation plugin's `AnimatorHold`): while editing, a model shows its rest pose where the scene puts it, its animator
untouched, and in a paused game it keeps its pose; only those the Animation and the Animator panels preview play. A system that says it waits while paused
(`System::setRunsWhilePaused(false)`, a script's `whilePaused = false`) is left out of those phases too: the hooks of
a Behaviour wait by default, so an actor opened in the editor does not start. The clock still measures the frames, so `Time::delta` keeps its value
(an effect previews at its speed) and the fixed ticks of a paused frame are dropped, never caught up.

| Button | `PlaySession` | What happens |
|---|---|---|
| Play | `play()` | Remembers the entities alive, runs the simulation, and puts the Game panel in front with the keyboard (`EditorState::showGameInFront()`) |
| Pause / Resume | `togglePause()` | While playing |
| Step | `step()` | While playing and paused: the next frame runs whole, with one fixed tick (`Schedules::step()`) |
| Stop | `stop()` | Pauses, despawns every entity spawned since Play and every one that was in the scene then, wherever the game moved it (`removeParent()`), and respawns the open scene from its capsule (shows it again if its root is gone) |

Stop does not put back what is not the scene: the entities that were there before Play keep what the game did to them,
and the resources and the scripts' state stay as they are.

### Playing online

The toolbar has a choice next to Play: **Standalone** (the default, above) or **Online**, locked while a Play is under
way. Online tests the real thing, a server and its clients:

1. Play remembers the open scene, then starts the child server with the options of the Server panel (game folder, port,
   flags), unless one already runs; the bar shows "Starting server..." and a Cancel button.
2. Once the server answers on its admin channel (`ServerStatus::kRunning`), `OnlinePlay` asks the Engine for
   `requestReload(RunMode::kClient, <the program's flags> --host 127.0.0.1 --port <port>)`. The App is rebuilt between
   two frames, as for any reload: the editor is built again as a client, joins the server and runs at once.
3. Stop rebuilds the editor standalone and opens the scene again. **The server keeps running** (and its clients): stop
   it in the Server panel. The next online Play joins it without starting another.

While online the editor is a client, so nothing writes the replicated data (rule 6): no scene is edited or opened, the
Hierarchy lists the replicated entities, the Inspector shows them read-only, and the server's world is edited from the
Server panel's World tab. Pause and Step act on the client's schedule only; the server goes on (pause it in the Server
panel). The game's `project.luau` has to read `engine.args.host` and `engine.args.port` into `network.host` and
`network.port`, as it does for `aylo-runtime`: the editor passes the connection that way.

The state that must outlive the rebuild lives in an `EditorSession`, created by the program (`aylo-editor`'s `main()`)
and given to every `EditorPlugin` through `EditorOptions::session`; without one (tests), each plugin makes its own. If
the client cannot be built, the Engine goes back to standalone (`Engine::requestReload(mode, args)`) and `OnlinePlay`
gives up with a message in the bar.

What was being edited survives any rebuild the same way (a reload after `project.luau` is saved, Play online and back).
At the end of each frame spent editing, `panels::keepEditor()` writes it to `EditorSession::kept`
(`scene/KeptEditor.hpp`): the open scene, the actor tabs and the one shown, the selection as node paths
(`keepSelection()`), the Scene camera and tool, and each unsaved capsule as the text of its file (`keepCapsule()`), since
its values hold the old world's component ids; the text is written again only when a capsule changed or was saved
(`EditorState::keptChanged`). Nothing is kept while playing, so the last edit's state stays. A plugin built with a kept
state opens it on its first frame (`restoreEditor()`) instead of `editor.scene`: the unsaved capsules are read back
first (`restoreCapsules()`, twice, so one instancing another starts from its kept values) and marked unsaved, then the
scene, the actors and the selection (`findSelection()`). A capsule that no longer reads (a component gone from the
scripts), a scene, an actor or a node that no longer exists is dropped with a Console line. The undo history is not
kept: its steps hold the old world's values. The editor light, the choices of the View button and the folder of the
Assets panel (`KeptView`) are kept too.

The next run of the editor opens the same things. `scene::KeptEditorWriter` writes what is kept in a file per game,
`<cache>/aylo/editor/games/<folder>-<hash of its path>.txt` (`scene/KeptEditorFile.hpp`), a line per thing, when it
changed, twice a second at most, and once more as the session ends. The unsaved capsules are not in it: closing the
editor without saving loses them, as before. `EditorPlugin::build()` reads the file when the session has nothing kept.
`editor.scene` is opened instead when there is no file, when nothing of what it names exists any more, or when the
settings named another scene as it was written (its `start` line): a scene the user names in the settings since, wins.

### The Server panel

The editor supervises the server as a child process (`process::ChildProcess`, which pipes its output and always ends
it: the editor's exit stops every child). `ServerSupervisor` runs
`aylo-runtime --server <game> --port N --admin-port M --admin-token T`, with a free admin port and a random token, and
`AdminSession` talks to it over the admin channel (`docs/network/design.md`), retrying the datagrams the network drops.
Debug runs only, like the channel. The Server panel (View menu) has Start, Stop and Restart, the status (tick,
entities, uptime) and these tabs:

- **Log**: the child's output, also in the Console.
- **Players**: the connected clients (id, address, RTT, dropped messages) and a Kick button.
- **Network**: sliders for the added latency, jitter and loss, on both directions of the server's link.
- **World**: pause, step and resume the server; list, inspect and edit the entities (a field is sent as text, and the
  server decides: it stays authoritative), spawn and despawn.
- **Clients**: `ClientLauncher` starts N detached `aylo-runtime <game> --host 127.0.0.1 --port N [flags]` windows, each
  with its own flags (e.g. `--name p2`), lists them, kills one or all, and restarts them all when the server restarts.
  Their output reaches the Console as `[client N] ...`.

## Scenes

A scene is a capsule (`.scene`, `.actor`, `.capsule` under `<game>/assets/`, `docs/CapsuleFormat.md`): what the
editor edits is the capsule, the data the file holds, and the world only shows it.

- **Open.** `panels::openScene()` (a double-click in the Assets panel, or `editor.scene` at start) reads the file if the
  capsules do not know it yet (`CapsuleFiles::reload()`), then shows it as the level (`loadCapsule()`).
- **Change.** The Hierarchy and the Inspector change the capsule in the world's `Capsules`: a value through
  `Capsules::edit()`, the tree through `panels::changeScene()`, which every menu, key and drop goes through
  (`panels/SceneActions.hpp`): a copy of the capsule (`scene::cloneCapsule()`), changed, its nodes numbered again as the
  tree reads (`scene::editTree()`), then `Capsules::define()`, one undo step and the new selection. Either way the capsule is named in
  `ReloadedCapsules`, and the capsule plugin's Render system respawns what was spawned from it in the next frame,
  nested instances through their outermost capsule. That system and its queue are there with or without hot reload.
- **Save.** `scene::save()` writes `format::writeCapsule()` to the file (comments are lost, see the format). With hot
  reload on, the engine reads the saved file again, which changes nothing.
- **Undo.** `scene::Timeline<Value>` is the undo and redo of one document, by whole copies: a step is what changes
  between two `endStep()` calls, which `panels::endEditStep()` makes once a frame when no widget is held and no gizmo
  dragged. `KeyedHistory<Key, Value>` keeps one per document: `History` for the capsules (`copyCapsule()`),
  `EditorState::materialHistory` and `effectHistory` for the material the Inspector shows and the particle effects.
  Every edit names its step (`markEditedUnsaved("Move 'ship'")`, `markMaterialChanged()`, `markEffectChanged()`) and
  stamps it from `EditorState::editClock`: Undo takes back the newest step of what is shown (the edited capsule while
  editing, the material shown, the effect selected), and the Edit menu says which (`nextEditText()`). Each state has a
  version and the timeline knows the saved one (`markSaved()`, noted every frame the document is not unsaved), so an
  undo back to it clears the unsaved mark. A document whose revision (`Capsule::getVersion()`,
  `ParticleEffectAssets::getVersion()`) changed with no edit nor undo was read again from its file: its timeline starts
  over, saved. A capsule file deleted or renamed in the Assets panel is forgotten (`History::forget()`).
- **Names.** A capsule's spawn gives each entity a `aylo.Name` (`ecs/entity/Name.hpp`), the name of its node, the
  file's name for the root, unless the node gives one. In a scene the name *is* the node's: renaming changes the node.

## Prefab mode

A double-click on an `.actor` (or a `.capsule`) in the Assets opens it **alone**, in an Actor tab docked with the Game panel
(`panels::drawActorPanel()`), while the Game panel goes on showing the game (`panels::openPrefab()`, `scene::isolate()`). The capsule is
spawned under an anchor entity at `kIsolatedOrigin` (100000, 100000), far from anything a game places and near enough
for a float to place it to a hundredth of a unit. The anchor holds the offset, so the capsule's own values are those of
its file, and a respawn after an edit keeps it isolated (a reload keeps the root's other components, its `Parent`
included).

The system `aylo.editor.HoldActor` (PreUpdate, `scene::addHoldActorSystem()`) keeps the root on its anchor: it gives the
root *entity* the `Transform2D` and `Transform3D` it lacks, since a child is placed by its parent only if the parent has a
transform of its family (without them, the nodes of an actor with a bare root would be at the world's origin, in the
scene), and puts its position at 0. The position a capsule gives its root is only where an instance goes when nothing
places it, so it does not move the actor in its tab; its rotation and scale do show. The gizmo does not move that root,
and turning or scaling it writes back its rotation and scale, not its position.

Each capsule opened has its own tab (`closeActor()` closes one); opening one already open brings its tab to the
front. Only the tab in front is spawned and edited: clicking another tab swaps the isolation. The tab is the Scene panel's
view (`panels::drawSceneView()`: 2D or 3D, the grid, the gizmos, the drops) from a camera of its own, kept per actor in
`EditorState::actorViews`. `scene::frameActor()` puts it in front of the actor when the tab opens: in 2D on its root, in 3D
far enough to see it whole (`scene::extentOf()`, from the boxes of its models, so it waits for them to load). An actor with
a `Transform3D` anywhere is a 3D one; an empty one opens in the world the Scene panel shows. The game's camera is
untouched.

In 3D the anchor is at `kIsolatedOrigin3D` (20000, 0, 20000): a unit is a metre there, and a float still places a model to two
millimetres. `panels::placeInRoot()` takes a point of the picture back to the axes of the capsule's root, so what is
created or dropped goes where the tab shows it. A drop near the horizon stays within reach (`scene::groundUnder()`), and a
drop on a row of the Hierarchy is at the origin of that parent, the root included. The actor is lit by the lights and the sky of the game's world.

The Hierarchy and the Inspector edit the capsule (`EditorState::getEdited()`), Save writes it, and its instances in the scene
respawn with it. **Back**, the window's cross, opening a scene or Play end it (`scene::endIsolation()`). A `.scene` opens
as the level.

The preview draws the world, so what the game places near the capsule's place would show too: nothing does that far
away. A parallax layer follows the game's camera, not the preview, so it stays out of it.

## The Scene panel

After Unity's Scene view: the world from a camera that is not an entity, docked with the Game panel (which stays the
game's camera). Its parts are plain code the tests drive without a window:

- `scene/SceneCamera`: a pivot, a yaw and a pitch, a distance (3D), or a centre and a zoom (2D); `look()` (fly mode,
  the camera stays in place), `fly()`, `orbit()` (the pivot stays), `pan()` (the world follows the mouse), `dolly()`,
  `frame()`; `view3D()` and `view2D()`.
- `scene/Picking`: `pick3D()` casts the ray under the mouse (`CameraView3D::screenToRay()`) at a sphere per entity with
  a `GlobalTransform3D` (half its largest scale, at least 0.25); `pick2D()` takes the `GlobalTransform2D` origin nearest
  the mouse within 16 pixels. `entityOfNode()` and `nodeOfEntity()` go between the edited capsule's nodes and their
  entities, from the root the capsule spawned (its `CapsuleInstance`, not nested) down by the nodes' names; an entity
  inside an instance of another capsule gives the instance's node. `pickedNodeOf()` and `entityOfPicked()` go on inside
  it, with the path of `scene::findInner()`. A click on what is inside an instance selects the instance; a click on the
  instance selected goes in it (`panels::selectEntity()`): `pickUnder3D()` takes the part whose origin is nearest the ray,
  since the spheres of the parts cover each other. What is inside is read only, so it has no gizmo.
- **The bones in the Hierarchy**: under a node with an `aylo.Animator` (its own or its capsule's, `scene::valueOf()`), a
  folded "Bones" row lists those of its skeleton (`anim::skeletonOf()`). They are no nodes: a click selects the node and
  names the bone in the pictures (`EditorState::selectedBone`), and their menu exposes one (`panels::exposeBone()`).
- **The Hierarchy follows**: when the selection is not the one it showed last (`EditorState::revealed`), it unfolds the
  rows above it (`scene::isAbove()` inside an instance) and scrolls to it, once, in the scene's tree and in the world's.
- `scene/Gizmo`: the handles in panel pixels, `hitGizmo()`, and `dragGizmo()` / `dragGizmo2D()`, which turn a mouse move
  along (move, scale) or across (rotate) a handle into a new Transform. `followGizmo()` / `followGizmo2D()` move the
  other selected nodes as the dragged one moved: around their own origin, or with a center (`GizmoPivot::kCenter`, the
  Pivot / Center button of the tool row, in `EditorState::gizmoPivot`) their positions also turn and scale around it.
  In Center, the gizmo sits at the mean of the moved nodes' `GlobalTransform` positions, and the drag turns them around
  the mean of their local positions (`SceneDrag::center3D`, `center2D`), the dragged node included.

The panel asks for the renderer's preview (`ScenePreview`) with the camera's `view3D` and the grid as the preview's own
`lines` (3D, `world2D` false), or its `view2D` (2D). A drag changes the entity's `Transform3D`/`Transform2D` as it goes
(`EditorState::sceneDrag`); when it ends, while editing, the value is written to the node and the scene respawns
(`scene::respawn()`), marked unsaved. Each panel has a preview of its own (`panels::PreviewSlot`: the Scene panel, the
Actor tab, the Animation panel, the selected camera, what the Animator plays alone), asked for with `showPreview()`; `endPreviews()` stops those no
panel asked for this frame. Clicking the Scene panel while an actor is edited alone edits the scene again
(`editScene()`), and the actor keeps its tab.

A drag belongs to the picture it began on, wherever the mouse goes next: `gui::isHeldFrom()` keeps, in each window, the
press made on its picture. `ImGui::IsMouseDragging()` alone is true in every panel at once, so panning the graph of the
Animator also moved the camera of the Animation panel.

What the picture shows besides the world is chosen in the **View** button of the tool row (`panels/ScenePreviews`):

- `scene/EditorLight`: a sun and an ambient light given as the preview's `lighting`, so the game never sees them. In
  `kAuto`, only while nothing lights what the panel shows (`isLit()`): a lit material is black without a light.
- `scene/ColliderOutline`: the segments of the `Collider` and `Collider3D` of the selection, or of all, from the
  components alone (the editor does not link the physics plugin). They are drawn with ImGui over the picture: a collider
  as big as its model would be hidden by it with the depth test. The scale of the transform is not in them, as it is not
  in the body.
- The bones of the models selected (`drawBones()`, also in the Animation panel): `anim::bonesOf()` gives one segment per
  bone from its parent, the `AnimatorPose::model` matrices placed by the entity's `GlobalTransform3D`, while editing as
  while playing. Drawn with ImGui as well: the model would hide them. The joint under the mouse is named.
- The camera inset: what the selected `Camera2D` or `Camera3D` shows (`graphics::toView()`, as the graphics plugin does),
  in the proportions of the game's picture and with the game's lights.

What a selected camera sees is drawn in the scene too (`scene/CameraGizmo`): `cameraFrustum()` gives the lines of a
`Camera3D` (its near and far rectangles and the edges between them), added to those of the preview after the lights'
(`scene/LightGizmos`); `cameraFrame()` gives the corners of a `Camera2D`, drawn with ImGui over the 2D picture. Both start
from `graphics::toView()` and the size of the game's picture, so they are what the game shows, not a drawing of it.

The grid is drawn a little farther from the camera than it is, along the rays of the camera, so it is where it should be
on the screen and a floor at `y = 0` covers it: at the same depth, the two took turns as the camera moved.

The picture is also a drop target of the Assets panel, while editing: a file dropped on it is placed
(`panels::placeAsset()`) under the root of the edited capsule, at the world point under the mouse (2D: the view's
`screenToWorld()`; 3D: where the ray meets the ground, `y = 0`, else as far as the camera is from its pivot). See
[Building a scene](#building-a-scene). With no capsule open, a notice over the picture offers to make or open one.

## Building a scene

What a menu, a key or a drop changes is a function of `panels/SceneActions.hpp`, free of ImGui, so the tests drive it
without a window (`EditorObjectTests.cpp`):

- **Objects.** `scene/ObjectTemplates` holds the objects of the Create menu as **capsule text**, the format of the files:
  adding one is adding its nodes to `kObjects`. A `?` before a component makes it optional (a `Collider3D` without the
  physics plugin), a placeholder (`{font}`, `{image}`, `{effect}`) takes the first file of the kind the game has
  (`findObjectAssets()`). `whyUnavailable()` says which plugin or file is missing: the menu shows the object in gray with
  it, so nobody creates a node that shows nothing. `makeObject()` reads the text into a capsule, whose nodes are pasted.
- **Where it goes.** Under the root at the pivot of the Scene camera, or at the origin of the node it is made under. An
  interface object needs a `UiNode` parent: it goes in the canvas of the scene (`scene::findCanvas()`), made if there
  is none. The world a sprite, a text or an image is for (2D, 3D, interface) is `ObjectWorld`.
- **Assets.** `makeAssetObject()` turns a file into a node by its `AssetKind`: a model into a `MeshRenderer`, an image
  into a `SpriteRenderer` or, under a `UiNode`, a `UiImage`; a capsule is placed by `scene::placeInstance()`, which
  changes only the position of its root's transform; a material goes to the `MeshRenderer` it is dropped on
  (`setMaterial()`). A material held over a model shows on it before the drop: `panels::tryMaterial()` sets it on the
  entity of the world, never in the capsule, and `settleMaterial()` gives the entity its own back at the end of the first
  frame it is not over it.
- **Moving in the tree.** `NodeMove` puts several nodes under a parent, before one of its children. `scene::keepPose()`
  then gives each the transform that leaves it where it was in the world, as Unity does.
- **Clipboard.** `EditorState::copied` is a capsule of its own (`scene::copyNodes()`), so it can be pasted into another
  scene (`pasteNodes()`). An entity field that names a copied node follows the copy; one that names another is
  emptied (a duplicate, which stays in its capsule, keeps it).
- **A node as a capsule.** `scene::extractNode()` cuts a subtree out as a capsule and leaves an instance of it, which
  keeps the node's name, side and transform. The file is written before the scene changes; undo does not remove it.
- **An instance.** `scene/Instance.hpp` says what a node that instances a capsule shows: the components of that
  capsule's root (`inheritedComponents()`), under the ones the node sets itself (`changesOf()`; its transform is where it
  is, not a change). The Inspector shows both, and an edit of an inherited component gives the node its own value, a whole
  component. `panels::applyToCapsule()` gives those values to the capsule and writes its file (unless the capsule waits
  for a Save), `revertToCapsule()` drops them. A value naming a node of the scene cannot be applied
  (`whyNotApplied()`). The Hierarchy unfolds the nodes inside (`EditorState::selectedInner`, `findInner()`): read-only,
  since they are the capsule's, but for their **Active** box.
- **Active, inside an instance.** An instance changes only its own root, so a scene cannot hold "this node inside is off".
  The box waits in `EditorState::activeChange`, dropped when something else is selected, until **Apply to the capsule**:
  `panels::setActiveInCapsule()` then gives or takes `aylo.Disabled` in the capsule that has the node, which
  `scene::findDisabled()` finds through nested instances. The box of an instance its own capsule switches off works the
  same way: no value of the scene takes a component of the capsule away.
- **Unsaved and reread.** Hot reload reads a saved file again with the files that instance it. The editor tells
  `CapsuleFiles::setUnsaved()` which capsules have changes: those are left alone, or saving an actor would lose what was
  done in the scene.
- **No camera.** `scene::checkCamera()` looks at the world each frame: a mesh with no `Camera3D`, or nothing drawn at
  all, and the Game panel says so over its picture.

Dear ImGui empties a drag-and-drop payload in `EndDragDropTarget()` once it is delivered: read it before.

## Renaming a file

A move is a rename to another folder: `panels::moveAssets()` and `renameAsset()` share one path, and a folder moved takes
what it holds.

A file is named by its path everywhere, so `panels::renameAsset()` (`panels/AssetRenaming.cpp`) renames the file or the
folder and what names it. `refactor::updateReferences()` (`refactor/AssetRename.cpp`, no ImGui, no world) reads the text
files of `assets/` and `scripts/` and `project.luau`, and replaces a **quoted string** that is, whole, the old path: from
its root, relative to the file that holds it, or as a `require` writes it (`@scripts/...`, `./...`); what follows a `#`
(an animation of a model) stays. A text that only mentions the name is left alone and counted in
`RenameReport::mentions`, for the Console to say it.

A file that changed folder also names its neighbours from further: `refactor::followMove()` rewrites the names relative
to its old folder (the buffers of a `.gltf`, an `#include`, a `require("./x")`) when they lead to a file, before the
replacement above.

The Assets panel drags a file of the assets as `kAssetPayload`, which every target of the editor takes, and a folder or
a script as a payload of its own; `EditorState::assetsDragged` holds what is carried. The folders of the grid and of the
tree, the path bar and the empty space take the drop (`acceptDrop()`), and the move is done once the panel is drawn.

Several files are selected at once in `panels::AssetSelection` (no ImGui), held by `EditorState::assetSelection`: a click,
Ctrl+click, Shift+click and Ctrl+A. It only holds entries of the folder shown (`keepOnly()`, each frame). A press on one
of several leaves them selected, as it may start a drag; its release takes that one alone. `deleteAssets()` removes what
the popup listed (`EditorState::assetDoomed`), and closes the capsules that were open in it.

What is open follows without being saved: the text of each unsaved capsule goes through the same replacement, is read
back, and stays unsaved. When the renamed file is itself open in a tab, the editor closes and opens again
(`restoreEditor()`). The undo steps of the capsules that changed are forgotten, as they hold the old name, and
`Capsules::forgetAssetPath()` stops the old path from being loaded again.

Refused, with the reason in the status: a name with a `/`, a name another file has, a rename or a move while playing, or while a
material, an effect or an animation graph is not saved.

## Pictures of the assets

The Assets panel shows files as what they look like, and the Inspector shows the one clicked, bigger. Both are pictures
of the renderer (`IRenderer::drawPicture()`), apart from the world: nothing is spawned, and the game sees nothing.

- **What is shown.** A `preview::Subject` is made from a material on an engine mesh (`materialSubject()`; on a white
  rounded square if its shader draws no model), a shader through a material of its own with its default values
  (`shaderMaterialName()`, no file has it), a capsule with those it nests (`capsuleSubject()`: its models, or else its
  sprites and shapes; no text and no interface), or a model file (`modelSubject()`). `makePicture()` frames it.
  The drawings are those of the game: `mesh::pictureModelsOf()`, `sprite::toSprite()` and `shape::toShape()`.
- **What is loaded.** Images and models are read from their file by another thread (`readModelFile()`, `shrink()`) and
  freed once drawn, so looking at a folder does not load it in the game's `MeshAssets` and `TextureAssets`. Materials,
  shaders and capsules are the game's own, so an edit shows at once.
- **Thumbnails.** The panel calls `Thumbnails::find()` for each file on screen; `update()`, once a frame before the
  panels, makes one picture at a time, the first on screen first. A `Stamp` (the file's date, the material's values and
  id, `capsuleVersions()`) says when one is out of date: the old one shows until the new one is drawn. Only the
  `kMostKept` last seen are kept. A file that cannot be read keeps its icon, its error in the tooltip.
- **The Inspector.** `EditorState::inspectAsset()` says which file it shows, on the release of a click (a double-click
  opens and a drag carries, neither shows). `drawAssetInspector()` asks for a picture of the room left (`show()`), and
  `AssetPreview::update()` draws it every frame: a material follows its sliders, a shader its `TIME`.

## Animation preview

The Animation panel (ANIM-17 of `docs/animation/design.md`) plays clips on a model without a scene. `anim::AnimationPreview`
spawns an anchor at `kPreviewOrigin` (-20000, 0, 20000), far from the game and from the prefab mode's anchor, and under
it either a model file (an entity with a `MeshRenderer` and an `Animator` of that file, both loaded through their assets)
or a capsule (`spawnCapsule()`, then its first entity with an `Animator`). Playing a clip writes the animator's clip,
time, loop, speed and `playing`, and sets `direct`, so a capsule's graph waits. The animation runs in PostUpdate, which
runs while editing. The editor links `plugin-mesh` and `plugin-animation` for their types.

The clips of other files are in `AnimationPreview::added`: `anim::addClips()` reads a file, refuses one none of whose
clips moves a bone of the model (`bindClip()`), and the panel lists it under its name; playing one sets the animator's
`animations`. They come from a drop on the list, from a drop on the picture (a menu asks, as the file may be meant to
replace the model), and from the files the model's graph names, or else the graph the Animator edits
(`anim::addGraphClips()`). A file with no mesh shows nothing: the panel says to drop the character, and keeps the clips
when it comes.

The panel asks for the renderer's preview like the Scene panel, with the 3D world only (`world2D` false). It is drawn
after the Actor tabs and before the Scene panel, so it keeps the preview from the Scene panel and leaves it to an Actor
tab. Play ends the preview (it is no entity of the game, and its animator would be seen by the game's queries), and a
preview whose entities are gone (Stop despawns what was spawned while playing) is dropped.

## The node graph widget

The editor draws node graphs itself on an `ImDrawList` (decision A15 of `docs/animation/design.md`: no node editor
library). The part that thinks is `graph::NodeGraph`, with no ImGui: the caller owns its `GraphNode`s (an id, a position
and a size in graph units, a label) and `GraphLink`s (an arrow from one node to another); the widget keeps the
`GraphView` (the panel's corner, the graph point there, the zoom from 0.2 to 3), the selection (the focused node first,
or one link) and the gesture under way. `update()` takes a `GraphInput` (the mouse in pixels, its buttons, the wheel,
Shift or Ctrl, Delete) and returns `GraphEvents`:

| Gesture | Result |
|---|---|
| Left click on a node | Selects it (Shift or Ctrl adds or removes it); a drag then moves every selected node, `moved` each frame, `moveEnded` once a drag that moved ends |
| Left click on an arrow | Selects the link |
| Left drag on nothing | A box: the nodes it touches are selected when it is let go (added with Shift or Ctrl) |
| Right click | `contextNode`, `contextLink` or `contextCanvas` (the graph point): the caller opens its menu |
| `beginConnect(id)`, then a click on another node | `connected`, the new link; a click on nothing drops it |
| Delete or Backspace | `deletedNodes` and `deletedLinks`: the selection |
| Middle drag, wheel | Pans, zooms around the mouse; `frame()` fits the nodes in the panel |

The geometry is free functions, tested apart: `arrowBetween()` (the line between two centers cut by their borders,
moved aside to its right so two opposite links do not lie on each other, `arrowsOf()`), `arrowHead()`, `distanceTo()`,
`nodeAt()` (the topmost, the last drawn) and `nodesIn()`. Every call is linear in the nodes and links.

`gui::drawNodeGraph()` (`gui/NodeGraphWidget.cpp`) is the ImGui side: an invisible button over the rest of the window
reads the mouse into a `GraphInput`, then it draws the background grid, the arrows, a link being made, the nodes
(rounded boxes, a `NodeLook` each: their tone, highlighted for the state playing, a progress bar) and the box, in the
theme's tones (`gui::toneColor()`).

## The Animator panel

The Animator panel (ANIM-19 of `docs/animation/design.md`, `panels/AnimatorPanel.cpp`) edits the `.animgraph` opened by
a double-click in the Assets panel (`openAnimGraph()`) or made by its New. It works like the Particles panel: the graph
is edited in place in `AnimGraphAssets`, so the animators running it follow at once. `autoSaveGraphs()` writes the file
once nothing changed for half a second, and `saveChangedGraphs()` at once before what reads the files (Play, a file
renamed) or the end of the editor; with the **Auto-save** box off (`EditorState::autoSaveGraphs`, kept with the view), only
Save does. Hot reload sees the file written: `AnimGraphAssets::reload()` leaves a graph its file agrees with, so the undo
steps stay, and one changed since (`setUnsaved()`).

- **An edit is checked before it applies.** The panel copies the graph, changes the copy with an `anim::AnimGraphEdit`
  function (`addState()`, `removeState()`, `addTransition()`, `setParameterType()`, `removeLayer()`...), which keeps
  the lists' indices right, then `anim::checked()` writes it (`writeAnimGraph()`) and reads it back
  (`readAnimGraph()`). The graph read back, with its ids and triangulations made again, replaces the asset
  (`AnimGraphAssets::replace()`); a graph the game would refuse is not applied, and the reader's message is shown
  (`EditorState::animatorMessage`). The panel never holds a graph the game could not read.
- **Undo** is a `scene::KeyedHistory<AssetId, AnimGraph>` (`EditorState::graphHistory`), a fourth document of
  `EditHistory.cpp` beside the capsule, the material and the effect: whole copies of the graph, the newest step of what
  is shown undone first. Its revision is the entry's `version`, so a graph read again from a file changed elsewhere
  (a hot reload) with no edit starts the history over, saved.
- **The node graph** is the [node graph widget](#the-node-graph-widget), one layer at a time (`animatorLayer`): a node
  per state (`anim::nodeIdOf()`, the state's id folded to 32 bits, so a node keeps its id across edits), placed at
  `GraphState::place` (`editorX`, `editorY` in the file) or laid out in rows (`anim::placeOf()`), and an "Any state"
  node (`kAnyStateNode`), which the transitions from `*` leave: at `GraphLayer::anyPlace`, or left of the others until
  the first drag of the layer, which writes that place so it does not follow the states. A drag writes the places each frame,
  one step while the button is held. A connection adds a transition with `exit=1`, valid at once. A node's id comes from the
  state's name: when an edit, an undo or a redo renames it, `keepNodeSelected()` selects the node it has now
  (`anim::nodeAfter()`).
- **A blend is a graph of its own** (`panels/BlendTreeView.cpp`). A double click on the node (`GraphEvents::opened`), its
  menu or its inspector enters it (`enterBlend()`): `EditorState::animatorBlend` holds its node, which
  `keepNodeSelected()` keeps through a rename, and `blendGraph` the view and the selection in it, apart from the
  layer's. `anim::blendNodesOf()` (`anim/BlendTree.cpp`, no ImGui) lays it out: the start, with the parameters read, a
  node per motion whose id is its index, and the end. The inspector shows the motion selected
  (`drawMotionInspector()`), else the state. `enteredBlend()` gives the layer back when the state is gone, blends no
  more, or is in another layer.
- **What is entered plays alone** (`anim/PartPreview.cpp`, no ImGui; `panels/PartView.cpp`), under the graph of the
  blend. `anim::stateAlone()` makes a graph of that one state, in the base layer and in place, with the same parameters,
  so their indices hold. It runs on a model of its own (`EditorState::partPreview`), spawned at `kPartOrigin` from the
  file the Animation panel shows, whose preview goes on beside it. The graph is an entry of `AnimGraphAssets` with no
  file, replaced at each edit, so the model goes on with its time and its parameters. The sliders go from the first
  motion to the last (`anim::rangeOf()`), and the nodes show `anim::weightsOf()`. It is despawned in the first frame no
  panel plays it (`endUnusedPart()`).
- **A transition selected plays alone too**, in its inspector (`drawTransitionPreview()`), on the same model:
  `anim::playTransition()` runs a graph of the two states with no transition between them, and `updatePart()` writes each
  value of the animator (state, time, state faded out, fade) from `PartPreview::time`, its `timeScale` 0. So the slider
  gives the pose playing gives. `anim::timesOf()` says when the crossfade starts: at the transition's `exit`, or 0.7 s
  into the state left, and the picture goes on 0.7 s after it. A transition from any state is shown from the first state
  of its layer it may leave (`anim::leftBy()`).
- **A text field** (`graphTextField()`) gives what was typed at Enter or a click elsewhere. A click that selects another
  node leaves the field in the same frame, so the inspector shows what it did for that frame
  (`EditorState::graphTyping`): the name goes to the state it was typed for. The field of a mask's bone also takes what
  was typed at Escape. Next to it, `pickBone()` lists the bones of the model shown (`anim::boneNamesOf()`) with a search.
- **A model file dropped on the graph** gives a state per clip to the layer shown (`anim::addClipStates()`): each names
  its clip and its file, a clip the layer plays from that file already is left out, and the untouched state of a new
  graph (`anim::kNewGraph`) gives way to them. Dropped on the panel with no graph open, it makes the graph next to the
  file. The clip and file fields of a state and of a motion are the same function (`drawClipFields()`, `panels/ClipFields.hpp`): the list of
  clips is that of the file (`anim::clipsOf()`), and a clip the new file does not have becomes its first one.
- **The preview** runs the graph on the Animation panel's model (`anim::runGraph()`: the animator's `graph`, its
  state none so it enters the first one, `direct` false). `cursorOf()` reads where each layer is (state, part of its
  clip, the state faded out) to light the node and the arrow; the parameters column writes the animator's parameters
  (`setGraphParameter()`, as `engine.animation.set` does). A clip played in the Animation panel sets `direct` again,
  which stops it.

### Following the selection

The Animator and the Animation panels open the character selected, in the scene edited as in the game played (ANIM-21).
`EditorState::getSelectedEntity()` gives the entity selected and `anim::animatedOf()` the character it is or is a part of
(itself, the one under it when it is the only one or the entity is an actor, else the nearest above).
`getSelectedAnimated()` names it by its node, with its graph and the file that shows it alone
(`anim::previewFileOf()`: its actor, or its model), so an edit that spawns the scene again does not change it.
`followInAnimator()` and `followInPreview()` act once, when it is not the one each followed last (`followedGraph`,
`followedPreview`): what the user opens or closes after that stays. The Animator does not leave a graph that only Save
keeps (Auto-save off), and the preview runs the character's graph.

`liveOf()` gives the animator whose run is drawn: that character's while playing (shown only: parameters through
`parameterValue()`, layer weights through `layerWeight()`, nothing written), the preview's otherwise (driven by hand).
`anim::cursorOf()` takes any animator, so the node and arrow lit are computed the same way for both.

## The events timeline

The Animation panel draws, under its controls, the markers of the clip it plays (ANIM-20, `panels/EventsTimeline.cpp`):
the `[clip]` section of that clip that names no file (`anim::clipSectionOf()`), in the graph the Animator panel edits
(`graphEditorOf()`). It edits through the same path as the Animator (`panels/GraphEditor.hpp`: `applyGraph()`,
`editGraph()`, `saveGraph()`), so a change is checked, applied in place, undone as a step of `graphHistory` and saved
with the graph. `anim::addMarker()` makes the section when the clip has none, `removeMarker()` drops it once empty,
`moveMarker()` keeps a marker within the clip and an interval's length. The strip is an invisible button: a press on a
marker selects it (`EditorState::selectedMarker`) and a drag moves it, one step while the button is held; a press
elsewhere scrubs the clip; a double-click adds a marker.

## Console

`console::OutputCapture` points the process's standard output and error (file descriptors 1 and 2) at a pipe a thread
reads: the thread writes everything to the terminal as before, and the lines to a `console::ConsoleLog`, which the
Console panel shows, its errors and warnings in colour (a line that says "error" or "warning"). It catches everything:
the C library's output (Luau's `print`), C++ streams, the libraries' messages (the Vulkan loader). Standard output is
made line buffered while captured. It is the process's own output, so there is one capture, owned by the editor, and the
descriptors are put back when it goes. The text editor is started with its output thrown away, so it never holds
the pipe. `EditorOptions::captureOutput` turns it off (the tests do).

### The input line

The Console also has an input line that runs Luau in the game's scripts (`console::ScriptPrompt`, no ImGui, tested without
a window). The editor knows no Luau: the program gives the `EditorSession` a `console::ScriptBackend` (`aylo-editor` binds
it to `Engine::evaluateScript()` and `Engine::completeScript()`), so a program without one has no input line. The prompt
keeps the history (100 lines), writes `> line` and the result or `error: ...` in the `ConsoleLog`, and asks the backend
for the completions of the name before the cursor, once per name (`forget()` empties them when the App is rebuilt). The
panel adds Tab (the part all completions share), Up and Down (the history), and the completions as buttons above the line.

`Engine` forwards to the current App's `scripting::ScriptHost::evaluate()` and `complete()`
(`scripting/ScriptHostConsole.cpp`, the helpers in Luau in `scripting/console/ConsolePrelude.luau`). A line is compiled as
an expression, then as a statement; it runs in a thread of the sealed runtime with the loaded modules as locals
(`ModuleLoader::valueOf()`), `modules`, and a copy of `engine` without `ecs` (declaring on the schedule while it runs
is not safe). The tables the modules reach are unfrozen with `Table::unfreeze()` for the line and frozen again, except
the tables of `engine` and of the helpers. A line runs between two systems, in the tool frame. `manual/pages/editor.md`
explains it to the game developer.

The selected entity travels with each call as a `ScriptTarget{self, writable}` (`ScriptPrompt::setTarget()`, set by the
panel each frame; `writable` is false while the editor is online, a client of the server). The host binds it as `self`
and `entity(index, generation)` in `scripting/console/ConsoleTypes.cpp`: three usertypes, `ConsoleEntity`,
`ConsoleComponent` and `ConsoleVector` (a `vec2`/`vec4` field, so that `position.x = 0` writes the component instead of a table copy), whose indexes go through `view::readField()` / `view::writeField()` on the component's bytes in the
world (`getMut()` marks the component changed). They hold no pointer into the world: each access fetches the bytes, and
a handle checks the console's `ViewScope` generation, bumped after every line, so one kept past its line is an error.
The `__keys` pseudo-field lists the component and field names for the completion in the prelude.

## Opening a file in a text editor

"Open in text editor" (the Assets' menu, the Hierarchy's header) starts the program `editor.textEditor` names on the
file (`shell::openInTextEditor()`). A name of `shell::getTextEditors()` (`vscode`, `cursor`, `zed`, `system`...) is found
where that program is installed on the system the editor runs on, so one `project.luau` suits a team on several systems;
anything else is a command, its arguments included, whose program is on the PATH or is a path. With none, the first one
installed. `findTextEditor()` gives nothing for one that is not installed, and the status line says so.

No shell reads the command, and nobody waits for the program (`process::launchDetached()`). On Windows this is what
makes it fast: `code` is a script there (`code.cmd`), which starts Node.js to start `Code.exe`; the editor starts
`Code.exe` itself, from the folders programs are installed in, or from the `bin` the script is in.

## Project settings

**File > Project settings...** (`panels/ProjectSettingsPanel.cpp`) shows the plugins and the settings listed in
`project/SettingsCatalog.cpp`: a path, a label, a kind of field, the engine's default and a sentence of help each. To
show one more, add it there.

`project.luau` is a program, so its values are not read from what it gives when it runs, but found in its text.
`project::ProjectText` reads just enough Luau for that (`readTokens()`, then `engine.settings.<path> = <value>`, fields
of a table included) and changes a value where it is written; the comments, the branches and the layout stay.

| `ValueSource` | Example | In the window |
|---|---|---|
| `kAbsent` | | The engine's default; a change adds a line after the settings of the same section |
| `kWritten` | `= 4242` | Edited |
| `kFallback` | `= engine.args.port or 4242` | Edited, after the `or` |
| `kComputed` | `= WIDTH * 2` | Shown, greyed out |
| `kSeveral` | two values, one per branch of an `if` | Greyed out |

A plugin is added to, and removed from, **each** list the file has: a list in `if engine.args.headless` and another in
`else` are one list per way to run the game. A list the file computes is left alone.

The changes stay in a `project::ProjectDraft` until **Apply** writes them, so the game reloads once. It is in the
`EditorSession`, as that reload rebuilds the App. A file changed outside meanwhile is never written over. A plugin is
not removed while a scene is not saved: the scene is read again after the reload, and one that names a component nobody
has cannot be.

## Notices, and the plugins a drop needs

`EditorState::refuse()` says why what the user asked for is not done: on the status line, and in a notice over the
panels (`gui::Toasts`), shown for the time to read it. `notify()` is the same for good news the user did not ask for. The
notices are in the `EditorSession`: a reload does not take them away.

When an object of the Create menu, a dropped file, a material, an effect or an animation graph needs a plugin the game
does not list, `panels::addPlugins()` (`panels/MissingPlugins.cpp`) adds it to `project.luau` as the
[Project settings](#project-settings) do, and a notice says so. The game reloads, and `EditorSession::afterReload`, called
once by the first frame of the new App, finishes: it holds paths, never something of the App that is gone.
`scene::findMissingPlugins()` tells which plugins, from the components of the object.

Nothing is added, and a notice says why, when the file computes its list, when it names the plugin already (the game runs
without it: adding it again would reload for ever), when the engine has no such plugin, or while a material, an effect or
a graph is not saved: the reload keeps the scenes only.

## The panels

| Panel | File | What it does |
|---|---|---|
| Toolbar | `panels/ToolbarPanel.cpp` | One padded row (`gui::beginToolbar()`): on the left File (New scene, Open scene, Save, Ctrl+S; Project settings; Export; Quit, through `IPlatform::close()`), Edit (Undo, Ctrl+Z; Redo, Ctrl+Shift+Z or Ctrl+Y: `panels/EditHistory.cpp`; Cut, Copy, Paste, Rename, Duplicate and Delete of the selected nodes: `panels/SceneActions.cpp`), Create (`panels/CreateMenu.cpp`). The shortcuts use `ImGuiMod_Ctrl`, which Dear ImGui turns into Cmd on macOS (`ImGuiIO::ConfigMacOSXBehaviors`); the menus and buttons name them with `gui::shortcutText()` (`gui/Shortcut.hpp`), so they read Cmd+Z there and Ctrl+Z elsewhere and View (panels, Reset layout), as flat buttons opening popups; in the center the mode chip and the last message; on the right the Standalone / Online choice and Play / Pause / Step / Stop. The three groups are placed by `gui::beginToolbarGroup()` |
| Actor | `panels/ActorPanel.cpp` | One tab per capsule opened alone (`EditorState::actors`), docked with the Game panel; the one in front is the Scene panel's view of it, from a camera of its own; a tab's cross closes it |
| Game | `panels/GamePanel.cpp` | Asks for a scene texture as big as its content, draws it as an image, tells the input bridge where it is (`GameViewport`); says when no camera shows the game (`scene::checkCamera()`) |
| Scene | `panels/ScenePanel.cpp` | The world from the editor's camera (`scene::SceneCamera`, in `EditorState::sceneCamera`) through the renderer's preview, with a grid (the preview's own `lines`) in 3D; Unity's controls; click to pick (`scene::pick3D`, `pick2D`), F to frame; the W/E/R gizmo (`scene::Gizmo`) drawn over the picture with ImGui. See [The Scene panel](#the-scene-panel) |
| Hierarchy | `panels/HierarchyPanel.cpp` | Editing: the scene's node tree. A row takes a drop in three parts (before, in, after it), and the space below the rows takes one at the end of the root; what is dropped is the dragged row, with the selection it is part of, or an asset. A right-click opens the menu (create, rename, cut, copy, paste, duplicate, delete, save as a capsule), `useEditKeys()` the same by keys, and a rename is typed in the row (`EditorState::renaming`). What the user asks for while the rows are drawn is done after the last one (`TreeFrame::asked`): it renumbers the nodes. Ctrl+click (Cmd on macOS) adds or takes a node from the selection, Shift+click selects the rows between the last clicked node and this one (`EditorState::hierarchyOrder`, the rows as drawn); Delete or Backspace removes the selected nodes. The selection is `EditorState::selectedNode` (the one the Inspector and the gizmo show) and `alsoSelected`, the others, kept with the capsule's version: an edit of the tree drops them, and `getSelectedNodes()` gives them all, `selectNodes()` replaces them. Several nodes are removed at once (`TreeEdit::removed`), and duplicated by `scene::duplicateNodes()`: each topmost one (`topmostNodes()`, a node under another selected one goes with it) is copied with its subtree next to itself, named free among its siblings, and an entity field of a copy naming a node copied too names its copy. Playing: the world's entities by their `Parent` and `Children`, named by their `Name`, or a flat list filtered by component name |
| Inspector | `panels/InspectorPanel.cpp`, `panels/MaterialInspector.cpp` | An **Active** box on a node and on an entity adds or removes `aylo.Disabled` (hidden from the component list); on a node inside an instance it is applied to its capsule ([An instance](#building-a-scene)). **Add component** lists the Behaviours under their own heading: `behaviour::isBehaviour()` (`behaviour/BehaviourFiles.hpp`) calls a component one when the App has a hook system of its name (`<name>.onUpdate`... in its phase), since a Behaviour is a component and systems; their tags (`<name>.Started`, `<name>.Active`, `isBehaviourTag()`) are hidden, and a Behaviour's header has **Open script** (`findBehaviourFile()` finds the file of `scripts/behaviours/` that declares it). Editing: the selected node's name, side, instance and components (added with their type's default value, removed, edited). The fields are edited on a `ValueCopy` (a copy made with the type's hooks, so a list can change in it) by `editFields()` (`panels/FieldEditor.cpp`): a list item by item (move, remove, add a zero value), a text in a box, and an entity field of a node as a node reference (`plugins/capsule/NodeReference.hpp`, [CapsuleFormat](CapsuleFormat.md#node-references)): a list of the capsule's nodes, a node dropped from the Hierarchy (`kNodePayload`), **(none)**, and **(missing)** for one naming a removed node. Playing: the selected entity's components, the same way, lost at Stop. A `.material` clicked in the Assets (`EditorState::inspectedMaterial`): its shader (a list of the engine's and the game's, `findShaderChoices()`, or a `.glsl` dropped anywhere on the panel; a new shader keeps the values it also declares, `shader::fitMaterial()`), the shader's uniforms by type from their defaults, its textures (a list, or an image dropped), applied live through `MaterialAssets`; Save or Ctrl+S writes it (`shader::describeMaterial()`, `MaterialFile::write()`). Any image, model, material, shader or capsule clicked there (`EditorState::inspectedAsset`, `panels/AssetInspector.cpp`): what it is and its picture, turned with the mouse. Selecting a node or an entity leaves it. **Lock** (`EditorState::inspectorLock`) keeps what is shown whatever is selected: a node is followed by its path when its capsule gets a new version (`resolveInspectedNode()`), and the lock goes with it when it is deleted. **Reset** puts a component back to its `DefaultValue`, or one field (`copyField()`), which for an inherited component is what its capsule has |
| Assets | `panels/AssetsPanel.cpp` | A file explorer of two roots, `EditorState::assetRoot`: `<game>/assets` and `<game>/scripts` (`EditorState::scripts`). In `scripts/`, `scriptKindOf()` tells an entry point (`EditorOptions::scriptEntries`, read from `scripts.main`, `server`, `client`), a Behaviour (`behaviours/`), a module and type definitions (`.d.luau`), each with its icon; a double-click opens a script in the text editor, and the menu makes a **New script** (`AssetAction::kNewScript`), a folder or a Behaviour (no capsule, material or drag there). On the left a small tree of the folders of each root; on the right the folder shown as a grid of [pictures](#pictures-of-the-assets), or of icons (one per file type, told by `kindOf()` in `panels/AssetKind.cpp`, drawn with Nerd Font glyphs; small in the corner of a picture), with a breadcrumb, an up button and an icon size slider. Click selects (what has a picture goes to the Inspector), Ctrl, Shift and Ctrl+A [several](#renaming-a-file), double-click enters a folder or opens a capsule, drag carries a file's path, names are shown without their extension (`panels::shownName()`), which a rename keeps, and a scene shows its icon, its picture being in the Inspector; right-click opens the menu (new scene / actor / material / folder, open, [rename](#renaming-a-file), delete; **New Behaviour** writes `<game>/scripts/behaviours/<Name>.luau` from `behaviour::makeTemplate()` (`behaviour/BehaviourTemplate.luau`, embedded) and opens it in the text editor) |
| Console | `panels/ConsolePanel.cpp` | The program's output: filters by kind (info, warnings, errors) and by text, Clear, right-click to copy a line, follows new lines unless scrolled up |
| Particles | `panels/ParticlesPanel.cpp` | The effects of `ParticleEffectAssets`: edit the spawning, each particle and the forces, preview at the middle of the view, New, Save, Save as (`.particles` files), Copy as Luau |
| Animation | `panels/AnimationPanel.cpp` | A model or a capsule dropped from the Assets panel, shown alone (`anim::previewModel()`, `previewCapsule()`) and seen through the renderer's preview from its own orbit camera (`EditorState::animationCamera`, a `scene::SceneCamera`) over a one-metre grid; the clips of its skeleton on the left, Play / Pause, a time slider (which pauses), the speed and the loop. See [Animation preview](#animation-preview) |
| Animation's timeline | `panels/EventsTimeline.cpp` | The markers and intervals of the clip played, in the graph the Animator edits: placed, moved, renamed, sided, saved. See [The events timeline](#the-events-timeline) |
| Animator | `panels/AnimatorPanel.cpp` | The `.animgraph` opened, as a node graph per layer: the parameters on the left (their values while previewing), the inspector of the state, transition or layer on the right, Save and New, the Preview switch. See [The Animator panel](#the-animator-panel) |
| Stats | `panels/StatsPanel.cpp` | `io.Framerate`, the plot of the last frame times, `getFrameStats()` |
| Export | `panels/ExportPanel.cpp` | File > Export...: the output folder, the name, one pack or the folder, single-player or not (`shipping::ExportPanelState`, in the session), then `shipping::runExport()` with the session's `exporter`, and its result (the libraries kept and why, the size, the warnings, or the error). `aylo-editor` sets the exporter to `engine::exporting::exportGame()` on its game folder and the runtime next to it (the zip's `runtime/`, else its own folder); the editor library knows no engine. It runs on the frame, which waits for it |
| Behaviours | `panels/BehavioursPanel.cpp` | Every Behaviour of the game, read once a second by `behaviour::catalogBehaviours()` (`behaviour/BehaviourCatalog.hpp`): its hooks (`hooksOf()`), **Open script** (`findBehaviourFile()`), the capsule nodes that carry it (`Capsules::list()`, a click opens the capsule on the node: a scene as the level, another capsule alone) and how many entities have it now; while playing, **Show in Hierarchy** puts its name in the Hierarchy's filter. A Behaviour runs only on the entities that carry it, so this says where the code that runs comes from |
| Plugins | `panels/PluginsPanel.cpp` | The plugins added to the App (`App::getPlugins()`), in the order recorded: kind (engine for an `aylo.` name, else game), requires, required by, a name filter, and the registered plugins not added. The data is gathered by `collectPlugins()` (`panels/PluginInfo.cpp`), without ImGui |

`FieldEditor::editFields()` shows a reflected value field by field (`TypeInfo::fields`). It works on a byte copy of the
value, which shares what the value owns (a list's elements): only plain fields are changed in it, and the caller writes
it back whole (`Components::getMut()`) or copies it into the capsule (`ComponentValues::set()`, with the type's hooks).
The `exposedBones` of an `aylo.Animator` is a list of its own (`editExposedBones()`): each bone by its name, picked among
those of its `skeleton` (`anim::boneNamesOf()`, `pickBone()`), and marked when that model lacks it. `anim::chooseBone()`
makes the capsules remember the name, so a saved capsule writes it. An asset field shows the path the capsules know it by (or the effect's name), lists the
files it can hold, told by its name (`findAssetChoices()`: `mesh`, `texture`, `font`...), takes a file dropped from the
Assets panel, and loads an image as a texture (`TextureAssets::load()`) so it shows at once.
Parent, Children and CapsuleInstance are never shown, added or removed; in a scene, neither are Name (the node's name)
and GlobalTransform (computed).

### Particles

An effect comes from a `.particles` file ([particles design](particles/design.md#effect-files)) or from a script
(`engine.assets.particle({...})`). **New...** asks for a path in the assets, writes a small effect there and reads it
(`ParticleEffectAssets::reload()`); **Save** writes a file's effect back (`describeParticleEffect()`, its texture and
material named by the paths they were loaded from, then `ParticleFile::write()`); **Save as...** writes the effect
shown, a script's too, to another file and edits that one from then on. An edit marks the effect unsaved
(`EditorState::unsavedEffects`, a `*` in the list) until it is saved. A double-click on a `.particles` in the Assets
panel (`AssetKind::kParticles`) opens it there (`openEffect()`, which reads a file that failed again). The Particles
panel changes the effect in memory (`ParticleEffectAssets::replace()`, which bumps the effect's version: the emitters playing
it restart with the new one, `ParticleEmitter` and `EmitterState::effectVersion`), and **Copy as Luau** puts the
`engine.assets.particle` table of what it edits on the clipboard, to paste in the script. The curves, the texture and
the blending are kept and not edited. Preview spawns a `ParticleEmitter` at the middle of the `VisibleArea`; as the
particles run in PostUpdate and Render, they play while editing.

## One frame

`ToolFrame` runs `runFrame()` in `EditorPlugin.cpp`:

1. Open what was open the last time, or `editor.scene`, on the first frame (the capsule files are read once every plugin is built).
2. Tell ImGui the size of the window, the density of its pixels, the last frame's duration and the clipboard, and
   scale the panels to the screen (`gui::interfaceScale()`): the platform's content scale (2 on a screen set to 200%)
   over the framebuffer to window ratio. Where the window is measured in points (macOS, Wayland) that ratio already
   covers it, so the scale is 1; where both are pixels (X11, including through XWayland, and Windows) it is the
   content scale. `GuiContext::setScale()` rebuilds the style from its defaults at that scale (`ScaleAllSizes()`) and
   sets `FontScaleDpi`, so ImGui renders its glyphs again at that size and the text stays sharp.
3. `ImGui::NewFrame()`, the toolbar, the dockspace over the window (the panels are docked as by default on the first
   frame if no layout was kept; the layout file is `<cache>/aylo/editor/layout-<version>.ini`, its version raised when
   the panels change), then the panels.
4. `ImGui::Render()`, `gui::updateTextures()` (ImGui's font atlas, sent whole when it grows) and `gui::buildMesh()`, one
   `Mesh` with 32-bit indices, handed to `drawMesh()`.

## The input bridge

`gui::GuiInput::filter()` is the `PlatformEventFilter`. Every event feeds ImGui first, but the keys
pressed and the text typed in a game that plays: they are the game's alone (`GuiInput::keepsKeys()`), so that no shortcut
of the editor acts behind it. Pause, Stop or a click in another panel gives them back. Then:

- the mouse reaches the game while it is over the picture of the game, or a button pressed there is still down, with
  its position moved to the picture's origin and scaled to the scene's pixels;
- keys and text reach it while the Game panel has the focus and no ImGui text field wants the keyboard, and a key
  release always does, so no key stays down in the game;
- `Resized` becomes the size of the scene, the window the game sees (the graphics plugin also gives the game that size
  as `ViewInfo::framebuffer` and `window`, and bases the `VisibleArea` on it);
- everything else (the window closing, the focus, the gamepad) passes.

## Settings

| Key | Default | Meaning |
|---|---|---|
| `editor.scene` | none | The capsule file, in the assets, opened the first time the editor runs on the game, or once this names another one: a `.scene` as the level, anything else alone. After that, the editor opens what was open |
| `editor.textEditor` | the first one installed | The text editor that opens a file: a name (`"vscode"`), or a command, its arguments included (`"subl -n"`) |

The section is read when the editor is built (`readEditorOptions()`), and an unknown key in it is an error.

The window is titled `AYLO Editor - <Game>`, where `<Game>` is the game's `window.title`; with none, `AYLO Editor`.

Its size and its place are the editor's, never the game's `window` settings: 1600x900 the first time, then where it was
left. `keepWindow()` reads `IPlatform::getPlacement()` each frame into `EditorSession::window`, which the next App opens
its window at (a rebuild makes a new platform, so a new window), and `shell::writeWindowFile()` writes it next to the
layout (`window.txt`) once it is still, for the next run. The editor hands it to the graphics plugin as
`ToolFrame::window`, which becomes `WindowConfig::placement`. A maximized window keeps the size it goes back to.

## Limits

- One window: no ImGui viewports outside it. One preview picture a frame: the Actor tabs, the Animation panel and the
  Scene panel take turns. A renderer without the tool calls of `IRenderer` shows no panel, and one without
  `drawPicture()` leaves every file but the images with its icon.
- A capsule's picture leaves out its texts, its interface and its particles, and shows its models in their bind pose.
- A material has no revision: one read again by hot reload keeps its undo history. The gizmos are in the Scene panel
  only, along the world's axes (not the parent's turned ones).
- An entity with no component is not listed. An entity field names a node of the edited capsule only; while playing it
  is shown, not edited. Lists of a Luau component do not exist yet: the list editor serves the engine's components.
- The multiple selection is the Hierarchy's: a click in the Scene selects one node. In Center, the nodes turn around the
  mean of their local positions: right for siblings, approximate for nodes under different parents.
- The Particles panel edits the spawning, each particle and the forces; the curves, the texture, the material and the
  blending of an effect are kept, and are changed in its file.
- A rebuild of the App (`Engine::requestReload()`) keeps the scene, the unsaved changes and the selection, but not the
  undo history, the panels' scroll nor the game being played.

The tasks ED-01 to ED-05 lift these limits for the V1; the epic is #190.
- Online, edits are limited to the Server panel's World tab, and Play online needs a debug run (the admin channel).
