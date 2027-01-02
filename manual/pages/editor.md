# Editor

The editor opens your game in a window of panels. You build your scenes there: you see what is in them, add, move and
delete what they hold, change their components and save them to their files. Then you press **Play** and the game runs
inside the editor, and **Stop** puts the scene back as you left it. It works like the editors you may know: what you
change while editing is saved, what you change while playing is lost at Stop.

## Start it

The editor is its own program, `aylo-editor`. You make your game in it, and you ship it with `aylo-runtime`. It is in
the `editor/` folder of the [engine zip](shipping.md#download-the-engine), next to `runtime/`:

```sh
./aylo-engine-0.3.0-linux-x86_64/editor/aylo-editor my_game/game
```

(`editor\aylo-editor.exe` on Windows.) Give it the folder with your `project.luau`; with no folder it opens `game/`
next to where you run it. `editor/` carries its own copy of the engine's plugins, so it runs from the zip as it is; you
never ship it, and [exporting](shipping.md) takes what your game needs from `runtime/`, not from `editor/`.

Nothing changes in your project. The editor runs both sides of the game in one process, the server's gameplay included,
with no network, and it is always a debug run: `engine.isDebug` is `true`, even in a release build. Your scenes are
[capsules](capsules.md), so list `aylo.Capsule`; the editor adds it if you forget. A networked game works there as it
is: you are client 1 of your own server, see [Standalone and the editor](networking.md#standalone-and-the-editor).

The first time, the editor opens the scene that `project.luau` names:

```luau
engine.settings.editor.scene = "scenes/level.scene"
```

An `.actor` named there opens alone (see below). A game made from `templates/game/` already names its
`scenes/main.scene`, which holds a camera, a sun and a sky, and its scripts load that same scene: what you add and save
there is what your players see.

After that, the editor opens where you closed it: the scene and the actor tabs, what was selected, the cameras, the
editor light and the folder of the Assets panel. Each game has its own, kept on your computer, not in the game's folder.
Name another scene in `project.luau` and the editor opens that one the next time.

!!! warning
    Save before you close the editor (Ctrl+S): changes you have not saved are not kept.

`engine.args.editor` is `true` when the game runs in the editor, if your project wants to know.

## The window

| Panel | What it is for |
|---|---|
| **Game** | The game, as big as the panel. While editing, it shows the scene; while playing, the game you play |
| **Scene** | The world seen from the editor's own camera, to look around, select and move things (see [The Scene panel](#the-scene-panel)). Docked with the Game panel |
| **Hierarchy** | While editing, the tree of the scene's nodes. While playing, the entities of the game, by their parents |
| **Inspector** | The components of what the Hierarchy selected, to change, add and remove; or the file you clicked in the Assets, with [its picture](#see-what-a-file-holds) |
| **Assets** | An explorer for your `assets/` and `scripts/` folders: the folders in a small tree on the left, the current folder on the right, each file as [what it looks like](#see-what-a-file-holds) or as the icon of its kind. Double-click a folder to enter it, right-click to make a scene, an actor, a material, a folder or a [Behaviour](#behaviours), [rename](#rename-or-move-a-file), delete, or drag a file onto a folder to move it there, or onto a field, the Scene or the Hierarchy. Names are shown without their extension; the icon tells the kind. Click a `.material` to edit it in the Inspector (see [Materials](materials.md#in-the-editor)). In `scripts/`, see [Scripts](#scripts) |
| **Particles** | Your particle effects, to tune and preview |
| **Animation** | A model or an actor alone, to play its clips (see [Animation](#animation)). Docked with the Game panel |
| **Animator** | An animation graph (`.animgraph`) as boxes and arrows, to edit its states, transitions, parameters and layers (see [Animator](#animator)). Docked with the Game panel |
| **Console** | What your game writes: your scripts' `print`, the engine's errors and warnings |
| **Stats** | The frame rate, the last frame times, and what the frame drew |
| **Behaviours** | Every [Behaviour](#behaviours) of your game: its hooks, its script, the capsule nodes that carry it, how many entities have it now |
| **Plugins** | The plugins your game loaded, in build order, each with its kind (engine or game), the plugins it needs and those that need it; a filter; and the plugins available but not loaded |
| **Export** | Opened by **File**, **Export...**: exports your game as a player gets it, as `tools/aylo-export` does (see [Shipping your game](shipping.md)) |

The window opens where you left it, at the size you gave it, also when your project is loaded again: `window.size` and
`window.fullscreen` are for your players, not for the editor.

Drag a panel by its tab to dock it elsewhere. The editor remembers where they are, and **View**, **Reset layout** docks
them as they were the first time. **File**, **New scene** and **Open scene** make and open a scene, **Save** (Ctrl+S)
saves it, [**Project settings**](#project-settings) changes `project.luau`, **Quit** closes the editor.
**Edit**, **Undo** (Ctrl+Z) and **Redo** (Ctrl+Shift+Z or Ctrl+Y) go back and forth through your changes to the scene or
actor you are editing, the material, the particle effect and the animation graph; **Edit**, **Cut**, **Copy**, **Paste**, **Rename**, **Duplicate** and **Delete** act on the selected nodes, and **Create**
adds [an object](#create-objects). On macOS, press Cmd
wherever this page says Ctrl (Ctrl+Z does nothing there); the editor's menus show Cmd+Z, Cmd+S and so on.

## The Scene panel

The **Scene** tab, next to **Game**, shows the world from a camera of the editor's own, as Unity's Scene view does:
the game's camera does not move, and what you see here is never what the player sees. Pick **3D** or **2D** at its
top.

| Input | 3D | 2D |
|---|---|---|
| Right mouse held, and W, A, S, D, Q, E | fly: the mouse turns the camera, the keys move it (Shift: faster) | |
| Middle mouse drag | pan | pan |
| Alt + left mouse drag | orbit around what you look at | pan |
| Wheel | come closer or go back | zoom |
| Left click | select the entity under the mouse | select the entity whose origin is near the mouse |
| F | frame the selection | centre on the selection |
| W, E, R | the move, rotate or scale tool | the same |

The 3D view draws a grid on the ground (y = 0), red along X and blue along Z. The selection gets the gizmo of the
tool: drag a handle (red X, green Y, blue Z) to move, turn or stretch it along that axis. While editing, a click
selects the scene's node the entity came from (the Hierarchy and the Inspector follow), and the change is written to
that node when you let go, so **File**, **Save scene** keeps it. While playing, it moves the entity itself, and Stop
puts it back. With several nodes selected in the Hierarchy, they all move, turn and scale together. The button next to
the tools chooses around what, as in Unity:

| Button | Gizmo | Rotate and scale |
|---|---|---|
| **Pivot** (crosshairs) | on the first node you picked | each node around its own origin |
| **Center** (dot in a circle) | at the center of the selected nodes | the selection as one, around that center |

The **View** button chooses what the picture shows besides the scene:

| Choice | What you see |
|---|---|
| **Grid** | The grid on the ground |
| **What the selected camera shows** | Select a `Camera3D` or a `Camera2D`: its picture is in the bottom right corner, with the lights of the game. "The scene has no light" there means that the game would be dark too |
| **Bones of the selection** | The bones of the model of what you select, and of what is inside an instance, over the model. Put the mouse on a joint to read its name. The Animation panel has the same choice: **bones** |
| **Colliders of the selection** | The outline of the `Collider3D` or `Collider` of what you select, and of what is inside an instance: green, or yellow for a sensor. The same choice is in the Inspector, under the collider: **Show in the Scene** |
| **Every collider** | All of them. An outline does not follow the scale of the node: the body has none, so set the size of the collider |
| **Editor light** | A sun and an ambient light that only the editor has. **Auto** uses them while the scene has no light of its own, so you see your models before you light them; **Always** uses them instead of your lights; **Never** shows the light of the game. Set where the sun is, its colour, its intensity and the ambient light |

Select a camera and the scene also shows, in light gray lines, what it sees: a pyramid cut from `nearPlane` to
`farPlane` for a `Camera3D` (a box when its `projection` is orthographic), a rectangle for a `Camera2D`. Turn the camera,
or change its `fieldOfView`, and the lines follow. The far end of a new camera is 1000 units away: bring `farPlane` closer
to see it whole.

The handles follow the world's axes and change the entity's own `Transform3D` (or `Transform2D`): for a child of a
turned parent, the move is along the parent's axes. A 3D entity is picked by a sphere as big as its scale, a 2D one
by its origin.

## Project settings

**File**, **Project settings...** changes [`project.luau`](project-settings.md) for you: tick a plugin, name the window,
choose the port, the gravity or the text editor, then click **Apply**. The game reloads, and your scene stays open.

| Page | Holds |
|---|---|
| **Plugins** | Every plugin of the engine and of your game, with what it is for. **Brought by** another one means it is there without being ticked. An exported game holds only what is ticked, and what that needs |
| **Game** | The scene the editor opens first, the background colour |
| **Window** | The title, the size, full screen, the cursor |
| **Network** | The port, the server a player joins |
| **Physics**, **Audio** | The gravity, the volumes... Read only when the game has the plugin, as the page says |
| **Editor** | The [text editor](#open-the-file) that opens your scripts |

The window writes each value where your file has it, and leaves your comments and your code alone. Hover a name to see
the setting it is. A value your file computes (`engine.settings.window.size = { WIDTH, HEIGHT }`), or gives in several
branches of an `if`, is greyed out: change it in the file, with **Open project.luau**.

!!! note "A file with two lists of plugins"
    A `project.luau` may set `engine.settings.plugins` twice, once in `if engine.args.headless then` and once in `else`:
    the games made with the engine 0.2.1 or older do. The game uses one list or the other, so a plugin belongs in both.
    Ticking it here adds it to each. If such a game also runs with `--headless`, give that branch
    `engine.settings.platform = "null"` and `engine.settings.renderer = "null"`: a plugin that draws needs them.

## Export your game

**File**, **Export...** opens the Export panel. Choose the output folder (by default `exports/`, next to your game's
folder), a name (by default your game folder's), whether the game goes in one pack (`game.pak`, on by default), and
whether it is [single-player](shipping.md#a-single-player-game) (off by default), then click **Export**. The panel then says where the export went, its size, each library it kept and why, and the warnings,
or why it stopped: the messages are those of [Shipping your game](shipping.md#when-the-export-stops). The editor waits
while it exports, a second or two for a small game. Save your scene first: the export takes the files as they are on
disk.

## Edit a scene

Double-click a `.scene`, `.actor` or `.capsule` file in the Assets panel to open it. Its nodes show in the Hierarchy and
in the Game panel. The gameplay waits: your systems in `FixedUpdate` and `Update` do not run while you edit, but your
`Startup` systems ran, and what follows the gameplay (positions of children, particles) keeps running. Characters stand in their
rest pose until you press Play.

| To | Do |
|---|---|
| Select a node | Click it in the Hierarchy or in the **Scene** view: the Hierarchy unfolds and scrolls to it |
| Select what is inside an instance | Unfold the instance in the Hierarchy; or click it in the **Scene** view, then click the part you want. The Inspector shows it, and F frames it. To change it, double-click its row: its capsule opens |
| Select several nodes | Ctrl+click adds a node to the selection or takes it out; Shift+click selects every row between the last node you clicked and this one |
| See the bones of a character | Unfold **Bones** under the node that has the [`aylo.Animator`](animation.md). Click a bone: its name shows in the **Scene** view. Right-click it: **Copy its name**, or **Expose it** to [attach things to it](animation.md#attach-things-to-bones) (on a node of the capsule you edit, not inside an instance) |
| Create an object | Right-click where there is no node, or a node to put the object below it; or the **Create** menu (see [Create objects](#create-objects)) |
| Create an empty node | **Create empty** in the same menus |
| Rename a node | F2, or right-click, **Rename**; Enter keeps the name, Escape gives it up. Two nodes of one parent cannot have the same name |
| Copy, cut, paste | Ctrl+C, Ctrl+X, Ctrl+V: pasted next to the selected node. Ctrl+Shift+V pastes below it. What you copied stays until the next copy, so it goes from one scene to another |
| Duplicate nodes | Ctrl+D, or right-click, **Duplicate**: each selected node is copied with what is below it, named like it with a number (`Crate2`) |
| Delete nodes | The Delete key, or right-click, **Delete**: the selected nodes go, with what is below them |
| Put nodes under another | Drag them onto it. They stay where they are on the screen: their transforms change to fit the new parent |
| Reorder nodes | Drag them between two rows: a line shows where they go. Below the last row, they go to the end, under the root |
| Place an asset | Drag a file from the Assets onto a row, between two rows or onto the **Scene** view (see [Place assets](#place-assets)) |
| Make a capsule of a node | Drag it onto a folder of the Assets, or right-click, **Save as capsule...** (see [Turn a node into a capsule](#turn-a-node-into-a-capsule)) |
| Spawn it on one side | Pick **Side** in the Inspector: `server`, `client` or `both` |
| Change a component | Drag a number, tick a box, type a text |
| Give an asset | Pick it in the list of the field, or drag a file from the Assets onto it: an image is loaded as a texture at once |
| Add a component | **Add component**, then type a part of its name, in any case, and pick it; your [Behaviours](#behaviours) are under their own heading |
| Remove a component | The cross on its header |
| Reset a component | Right-click its header, **Reset**: back to the values it has when you add it |
| Reset one field | Right-click it, **Reset** |
| Keep the Inspector on a node or a file | The padlock at its top right: select something else, or drag it onto a field, and the Inspector stays. Click it again to follow the selection |

An entity field of a copy (pasted or duplicated) that names a node copied with it names that node's copy. One that
names another node keeps it when you duplicate, and is emptied when you paste.

Every change shows in the Game panel at once. The Hierarchy says *not saved* until you save: **File**, **Save scene**, or
Ctrl+S. The file is written by the engine, as described in
[Reading and writing capsule files](capsule-files.md#when-the-engine-writes-a-file): only what differs from the
defaults is written, and the comments of a file you wrote by hand are lost.

**Undo** (Ctrl+Z) takes back the last change, **Redo** (Ctrl+Shift+Z or Ctrl+Y) makes it again. A change is what you do
in one gesture: a value dragged, a gizmo moved, a name typed, a node added, deleted or moved. The **Edit** menu names
it: **Undo Move 'ship'**, **Redo Delete 3 nodes**.

Each scene, each actor, each material and each particle effect has its own list of the last 100 changes, kept until you
close the editor or the game is rebuilt; saving does not clear it. Undo takes back the newest change among what you see:
the scene or actor you are editing, the material the Inspector shows and the effect the Particles panel shows. When
undoing brings a file back to what you last saved, it is no longer marked as not saved. If a file changes on disk and is
read again (hot reload), its list starts over from the new file.

While you type in a field, Ctrl+Z undoes the typing in that field. Changes made to the scene while playing are not in
the list: Stop takes them back.

When you save `project.luau`, the editor builds the game again with your new settings. It opens the scene and the
actor tabs you had, with your changes not saved yet, the nodes you selected and the Scene camera where it was. If a
change no longer fits the game (it uses a component your scripts stopped declaring) or a selected node is gone, the
Console says what was dropped. The undo list starts empty again.

Each entity a capsule spawns is named after its node (the file's name for the root), in the component `aylo.Name`.
The editor shows those names; your scripts can read them, and give names to the entities they spawn.

### With no scene

With no scene open, the Scene and Hierarchy panels say so, with two buttons: **New scene** asks for a name and makes the
file in your `assets/`, **Open a scene** lists those you have. To choose the one the editor
opens the first time, name it in `project.luau`:

```lua
engine.settings.editor = { scene = "scenes/main.scene" }
```

The Game panel shows what your players see, so it needs a camera to show a 3D scene: without one it says **No camera**,
and **Add a camera** puts a `Camera3D` in the scene. The Scene panel has its own camera and always shows the scene. A 2D
game needs none: the default view shows its origin.

### Create objects

Right-click in the Hierarchy, or open the **Create** menu at the top:

| Group | Objects |
|---|---|
| **3D object** | **Cube**, **Sphere**, **Capsule**, **Cylinder**, **Plane**: one of the [engine's meshes](3d.md), with a collider of its size when the game has `aylo.Physics` |
| **Light** | **Sun**, **Point light**, **Spot light**, and **Sky**, the ambient light and the background |
| **Camera** | **Camera 3D**, **Camera 2D** |
| **2D object** | **Rectangle**, **Circle**, **Sprite**, **Text** |
| **UI** | **Canvas**, **Panel**, **Text**, **Image**, **Button**, **Toggle**, **Slider**, **Text field** |
| **Effect** | **Particles**, **Sound** |

The new node is selected, and its name is ready to type over. It goes where the Scene view looks, or on its parent when
you right-clicked a node. A thing of the interface goes in the **Canvas** of the scene, which is made if there is none.

An object in gray needs something your game does not have: hover it to read what. A plugin is missing from
`engine.settings.plugins` ([Project settings](project-settings.md)), or your `assets/` have no font, no image or no
particle effect to show.

An object is a start: a node with components, as if you had added them one by one. Change them, add yours, then save.

!!! note
    A collider has its own size, which the scale of the node does not change. When you scale a cube, set the `size` of
    its `Collider3D` too.

### Place assets

| File | Dropped on the Scene view or the Hierarchy |
|---|---|
| A capsule (`.scene`, `.actor`, `.capsule`) | An instance of it |
| A model (`.glb`, `.gltf`, `.fbx`, `.obj`) | A node with a `MeshRenderer` that shows it |
| An image | A node with a `SpriteRenderer` that draws it; under a node of the interface, one with a `UiImage` |
| A sound | A node with an `AudioSource` |
| A particle effect (`.particles`) | A node with a `ParticleEmitter` |
| A material (`.material`) | No new node: the model under the mouse, or the row you drop it on, takes it. Over a model of the Scene panel, you see it before you let go |

On the Scene view, it goes at the point under the mouse: in 3D on the ground, `y = 0`. On a row of the Hierarchy, it goes
at the origin of that node, `(0, 0, 0)`. An instance of a capsule keeps the capsule's own rotation and scale.

When your game does not have the plugin a file needs (`aylo.Mesh` for a model), the editor adds it to
[`project.luau`](#project-settings), says so at the top of the window, and places the file once the game has reloaded.
**Create** does the same: hover an object to see the plugin it adds. If it cannot, the message says what to change.

### Rename or move a file

Right-click a file or a folder in **Assets**, **Rename**. You type the name only: the file keeps its extension.

To move it, drag it onto a folder: one shown on the right, one of the tree on the left, or one of the path above the
files. A folder moves with everything it holds. A file stays in its root: what is in `assets/` cannot go to `scripts/`.

To move or delete several files at once, select them first:

| To | Do |
|---|---|
| Add a file to the selection, or remove it | Ctrl+click it (Cmd on macOS) |
| Select every file from the last one clicked to this one | Shift+click it |
| Select the whole folder | Ctrl+A (Cmd+A on macOS) |
| Move what is selected | Drag any of the selected files onto a folder |
| Delete what is selected | Delete or Backspace, or right-click, **Delete**: the editor lists what it deletes and asks first |
| Rename the one selected | F2 |

Dropped on a field, the Scene or the Hierarchy, only the file you dragged is used.

Everything that names the file follows: the scenes, actors and materials, your scripts and `project.luau`. The Console
lists the files that changed. A scene with changes you have not saved keeps them, and stays not saved.

Only a path written whole, between quotes, can follow:

```luau
local crate = "models/crate.glb" -- follows crate.glb, renamed or moved
local path = "models/" .. name .. ".glb" -- does not: the path is only known when the game runs
```

The editor refuses a name another file of the folder already has, and asks you to save an open material, effect or animation graph,
or to stop the game, first.

### See what a file holds

In the Assets, an image, a 3D model, a material, a shader and a capsule show what they look like, with the icon of their
kind in the corner. The picture follows the file: save it, or change the material, and it is made again. The slider at
the top right makes the pictures bigger. A file that cannot be read keeps its icon, in which case hover it to read why.

Click one to see it in the Inspector, bigger:

| File | What the Inspector shows |
|---|---|
| An image | Its size in pixels and the image; the wheel zooms |
| A model | Its triangles, vertices, parts and bones, its size in units, and the model |
| A material | [Its values, to edit](materials.md#in-the-editor), and the material on a **Sphere**, a **Cube** or a **Plane**, changing as you edit |
| A shader | The same three shapes, with the shader's default values; if it does not compile, the errors with their lines |
| A capsule | What its nodes draw, and a button to open it |

Drag in the picture to turn around a 3D one, use the wheel to come closer, and double-click to go back to the first view.
Drag the bar above it to give it more room. A 2D material is shown on a white square.

The picture of a capsule leaves out its texts, its interface and its particles, and a shader of
[screen effects](screen-effects.md) has none: it changes the whole screen.

### Turn a node into a capsule

Drag a node from the Hierarchy onto a folder of the Assets. The node and what is below it become a `.capsule` file, and
the node becomes an instance of it, in the same place: from then on you can place others, and
[edit it alone](#edit-an-actor-alone) to change them all. If a file has that name already, the editor asks for another
one. **Save as capsule...**, in the node's menu, asks for the name first, and takes an `.actor` too.

The file is written at once; the scene is changed too, so save it. Undo puts the node back in the scene and leaves the
file. An entity field that named a node on the other side is emptied, and the Console says how many were: a capsule can
only name its own nodes.

### Change one instance, or all of them

Select an instance of a capsule in the scene: the Inspector shows every component its capsule gives it. Change one and
the change stays on this instance; its header turns to another color and says **(changed)**, or **(added)** for a
component the capsule does not have. The transform is where the instance is, so it never counts as a change.

| To... | Do |
|---|---|
| Give all your changes to the capsule | **Apply to the capsule**: its file is written, and every instance follows |
| Go back to what the capsule has | **Revert** |
| Do it for one component | Right-click its header: **Apply to...** or **Revert to...** |
| Switch every instance off | Untick **Active** on this one, then **Apply** next to the box |
| Edit the capsule itself | **Open**, next to its name |

If the capsule is open with changes you have not saved, Apply adds to them and leaves the Save to you. A component whose
entity field names a node of the scene cannot be applied: the capsule does not have that node.

Unfold an instance in the Hierarchy to see the nodes inside. You read them there and change them in their capsule, except
for **Active**: tick or untick it, then click **Apply to the capsule**. A scene cannot switch off one node inside one
instance, so nothing changes until you apply, and then every instance follows. The same buttons appear on an instance
that its own capsule switches off.

The arrow of an instance in the Hierarchy unfolds it: the nodes inside are greyed because they belong to the capsule.
Click one to look at its components, double-click it to open the capsule and change it.

### Edit an actor alone

Double-click an `.actor` (or a `.capsule`) in the Assets: it opens **alone**, in an **Actor** tab, next to the Game tab,
with nothing of your game around it, while the Game tab goes on showing your game. Open several actors and each gets a
tab of its own (opening one again brings its tab back). The tab works as [the Scene panel](#the-scene-panel) does, in 2D
or in 3D: its camera starts in front of the actor, and you move, turn, scale, create and drop things the same way. The
actor stays at the center of its tab: the position of its root is only where an instance goes when nothing places it, so
changing it moves nothing there, and the Move tool has no handle on the root. The actor is lit by the sun and the sky of the scene that is open, by its own lights, or by the
editor's light when it has none of them.
The Hierarchy shows its nodes, the Inspector its components, and you edit and save it as a scene. Every instance of it in
the scene follows your changes. **< Back**, at the top of the Hierarchy, or the window's cross, closes the
actor's tab and returns to the scene. A click on the **Scene** tab returns to it too, and the actor keeps its tab: click
it to edit the actor again. Drag a tab where you like, the editor remembers. A `.scene` you double-click opens as
the level.

What your scripts add to an entity in `PostUpdate` shows there too: give the look of an actor (its sprite) in
`PostUpdate` rather than `Update`, as `Update` does not run while you edit.

### Open the file

**Open in text editor**, at the top of the Hierarchy or in the menu of a file in the Assets (right-click), opens the file
in the first of these that is installed: Visual Studio Code, VSCodium, Cursor, Zed, Sublime Text, Notepad++, else your
system's own. Choose another one in **File**, **Project settings...**, **Editor**, or in `project.luau`:

```luau
engine.settings.editor.textEditor = "zed"  -- or a command: "subl -n"; it gets the file's path
```

### Scripts

The tree of the Assets panel has a second root, `scripts`: the Luau your game runs. Each file's icon says what it is
to the game, so you know where the code that runs comes from:

| Icon | Kind | What runs it |
|---|---|---|
| Play, yellow | Entry point | `project.luau` names it (`scripts.main`, `server`, `client`): it runs at start |
| Puzzle piece, green | Behaviour | a file of `scripts/behaviours/`: its hooks run only on the entities that carry its component |
| `</>`, blue | Module | runs when another file `require`s it |
| Tags, grey | Type definitions | a `.d.luau`, read by your editor's luau-lsp, never run |

Double-click a script to open it in your text editor; hover it to see its kind. Right-click a folder of `scripts/` to
make a **New script** (a module, `return Module`), a folder or a Behaviour; rename and delete work as in `assets/`.

### Behaviours

A [Behaviour](behaviours.md) is a script you attach to nodes. To make one, right-click in the Assets panel, **New
Behaviour**, and type its name, `Spinner`: the editor writes `scripts/behaviours/Spinner.luau` (next to `assets/`,
wherever you right-clicked) from a template and opens it in your text editor. The template declares `game.Spinner` with
one field, `speed`, and the hooks `onStart` and `onFixedUpdate`, on the server; the other hooks are there in comments.

The file runs without a `require`, and [hot reload](hot-reload.md) runs it as soon as you save it. Then select a node,
**Add component**: `game.Spinner` is under **Behaviours**. Its fields show in the Inspector like any component's, and the
scene saves them. Right-click the header of a Behaviour, **Open script**, to open its file again.

The **Behaviours** panel lists every Behaviour of your game:

- its hooks, and **Open script**;
- **Carried by**: the scenes and actors whose nodes have it, a click opens the capsule on that node;
- how many entities have it now; while playing, **Show in Hierarchy** lists them.

A Behaviour's code runs only on the entities that carry it, so this panel says where it runs. One that no capsule
carries runs only on the entities a script gives it (`ctx.commands:add`), and the panel says so.

A name is letters, digits and `_`, not starting with a digit: `Spinner`, `EnemyTurret`. A file of that name that exists
already is kept, and the status line says so. A Behaviour shows under **Behaviours** once it has a hook; the tags it keeps
its lifecycle in (`game.Spinner.Started`, `game.Spinner.Active`) never show.

### Fields

| Field | In the Inspector |
|---|---|
| Numbers, `bool`, `vec2`, `vec3`, `vec4` | Edit them: drag a number, or double-click it to type |
| Fixed arrays | One line per value, `name[0]`, `name[1]`... |
| Text of 255 bytes at most (`string`) | Edit it |
| Assets | The path of the file, or the name of a particle effect. Pick another in the list (the files of its kind in your `assets/`, and the [engine's own meshes](3d.md) for a `mesh`), or drop a file from the Assets on it |
| `exposedBones` of an [`aylo.Animator`](animation.md#attach-things-to-bones) | The names of the bones: **+ Add a bone** lists those of its `skeleton`, type to search. A name the model does not have is marked **not in the model** |
| Entity references | In a scene or an actor: the path of the node they name. Pick another node in the list, drop a node from the Hierarchy on it, or pick **(none)**. **(missing)** means the node it named was removed (saving writes it as none). While playing: read only |
| Lists (an engine list, or a [list field](components.md#list-fields) of yours) | One line per item, with **^** and **v** to move it, **x** to remove it, and **+ Add** for a new one at the end |
| Text of any length | Edit it |

## Play

| Button | What it does |
|---|---|
| **Play** | Runs the game from the scene as it is now, saved or not. The Game panel opens, comes in front and gets the keyboard |
| **Pause** / **Resume** | Freezes the gameplay, or lets it go on |
| **Step** | While paused: one frame, with one fixed tick |
| **Stop** | Back to editing: everything spawned since Play goes, and the scene is spawned again as you left it |

While editing, a character with an [`aylo.Animator`](animation.md) stands in the rest pose of its model, where the scene
puts it: it is animated from Play, and holds its pose while the game is paused. To see its clips without playing, use the
[Animation panel](#animation).

While editing, and while paused, the gameplay waits: `FixedUpdate` and `Update` do not run, nor do the hooks of the
[Behaviours](behaviours.md#while-the-game-is-paused). An actor with a Behaviour stays as you wrote it until you press
Play.

While playing, the Hierarchy shows every entity of the game, and the Inspector changes them as they run. Those changes
are lost at Stop: they are for trying things. After a click in another panel the keys go to the editor: click in the Game
panel to give them back to the game.

| Input | The game gets it when |
|---|---|
| Mouse move, click, wheel | The mouse is over the Game panel, or a button pressed there is still down. Its position is in the game's pixels, from the panel's top-left corner |
| Keys and typed text | The Game panel has the focus (click it) and no field of the editor is being typed in. While the game plays, the editor's shortcuts then wait: Ctrl+Z, Ctrl+S or Delete are the game's keys. **Pause**, **Stop** or a click in another panel gives them back to the editor |
| Window size | The game sees a window as big as the panel: that is the size it draws for, and the one its `Resized` events give |
| Captured cursor | The game plays (not paused) and the Game panel has the focus. Then every move and click goes to the game, wherever the hidden cursor is |

A game that captures the cursor for mouse-look ([Capture the cursor](input.md#capture-the-cursor-mouse-look))
gets it only in the Game panel, so the editor never loses its cursor while you edit. While the game holds it, press
**Escape** to get it back, even if the game never releases it; click on the game to give it back to the game. The menu
bar says so when the game captures it.

## Console

The Console shows what your game writes: your scripts' `print`, the engine's messages, the renderer's. Errors are in
red and warnings in yellow. Tick **Info**, **Warnings** and **Errors** to choose what shows, type in **Filter** to keep
the lines that hold a text, **Clear** to start again, and right-click a line to copy it. Everything still goes to the
terminal too.

### Running Luau in the game

The line at the bottom of the Console runs Luau in your game, while it runs: type it and press Enter. The line is
written back with `>`, then what it gave. It is the quickest way to try a value.

A line that is an expression gives its values, written as Luau; any other line is run as a statement and gives nothing:

```luau
config.player.size
config.player.size.x = 10
```

```
> config.player.size
{ x = 1, y = 2 }
> config.player.size.x = 10
```

The line sees:

| Name | What it is |
|---|---|
| Each module your scripts loaded | By its file name: `config` for `scripts/shared/config.luau`. If two files share a name, the second is named with its whole path: `other_config` for `other/config.luau` |
| `modules` | Every loaded module, by its path without the extension: `modules["shared/config"]` |
| `engine` | `engine.call`, `engine.hasCall`, `engine.isClient`... but not `engine.ecs`: a line cannot declare components or systems |
| The standard libraries | `math`, `string`, `table`... |
| `self` | The entity selected in the Hierarchy, or `nil` when none is selected (or it is gone) |
| `entity(index, generation)` | Another entity, from the two numbers the Inspector shows. `entity(bits)` takes the two joined in one number |

A module returns its table frozen, so your scripts cannot write its top level. The Console can: it unfreezes the module
tables for the time of the line, then freezes them again, so the game still cannot write them. The game sees a new value
the next time it reads it. A script that copied the value when it loaded (a component default, an entity already
spawned) keeps its copy: change the table the script reads every frame, or reload with the new value.

Variables a line creates are gone with it: keep the state in a module table. An error shows in red with its message,
and the game goes on.

### Components of an entity

`self` and `entity(...)` give an entity whose components you reach with a dot, and whose fields you read and write like
the ones of a table. The change lands in the entity at once:

```luau
self.Ship.speed
self.Ship.speed = 3
self["game.Ship"].position
```

```
> self.Ship.speed = 3
> self.Ship.speed
3
```

A component is named by its whole name (`self["game.Ship"]`), or by its last part (`self.Ship`) when only one component
has it. If two components share the last part, the one the entity has settles it; if it has both, or none, the line
fails and lists the whole names to write. A component the entity does not have gives `nil`; a name no component has is an
error, and so is a field the component does not have, or a value of the wrong type.

A `vec2` or `vec4` field gives a handle, so you can write one part: `self.Transform.position.x = 0`. To move it whole,
write a table: `self.Transform.position = { x = 0, y = 0 }`. A `vec3` is a Luau `vector`, which cannot be changed
in place: write the whole value.

The handles live for the line that made them: keep a number, not `self.Ship`, for the next line. The Console only
reads while you play online: the editor is then a client, and a client never writes replicated data.

**Completion.** While you type a name, the names it can become show above the line as buttons: click one, or press
**Tab** to complete as far as all of them agree. It completes module names, the fields of a table
(`config.player.` offers `size`), the components of `self` and their fields (`self.Ship.` offers `speed`), `engine` and
the standard libraries. **Up** and **Down** browse the lines you ran before.

!!! note
    The line runs in the game the editor shows, on whichever side the editor runs. It is a debug tool: what it changes is
    lost when the game is rebuilt (a change to `project.luau`, Play online). While you play online the editor is
    a client of the server, so the line changes the client only, never the server.

## Particles

The Particles panel lists your particle effects: the [effect files](particles.md#effect-files) your game loaded and the
effects your scripts make with [`engine.assets.particle`](particles.md). Pick one to tune
its spawning (rate, duration, loop, bursts, shape), each particle (lifetime, speed, angle, rotation, angular velocity,
size, color) and its forces (gravity, drag). The emitters playing it restart with your values at once, while you edit
too, and **Preview** plays it in the middle of the Game panel.

| To | Do |
|---|---|
| Make an effect | **New...**, then a path in your assets (`particles/smoke.particles`): the file is written and opened |
| Open an effect file | Double-click it in the Assets panel |
| Keep your changes | **Save** writes the effect back to its file; an effect not saved has a `*` in the list |
| Turn a script's effect into a file | **Save as...**, then a path; the panel edits the file from then on, and your script loads it with `engine.assets.particle("<path>")` |
| Keep a script's effect in the script | **Copy as Luau** puts the table of what the panel edits on your clipboard: paste its fields in the `engine.assets.particle` call |

The panel does not edit the curves, the texture, the material nor the blending: it keeps them, and you change them in the
file (or the script).

## Animation

The Animation panel shows one model by itself and plays its clips, to check a clip before a script or a graph uses it.
Drag a model (`.glb`, `.gltf`, `.fbx`) or an actor (a capsule with an [`aylo.Animator`](animation.md)) from the Assets
panel onto it: the model appears on a small grid, and its first clip plays. Drop another file to swap it, **Close** to
empty the panel.

When the animations of a character are in another file (`hero.glb` and `hero_anims.glb`, or one Mixamo file per
animation), show the character, then drop that file on the list of clips: its clips are listed under its name and play
on the character. The bones need [the same names](animation.md#files) in both files; if none matches, the panel says so.
The files the graph of the [Animator panel](#animator) names, or the actor's own graph, are listed without a drop.

| To | Do |
|---|---|
| Play a clip | Click it in the list on the left; it plays from its start |
| Add the clips of another file | Drop it on the list. Dropped on the picture, a file whose clips fit the model asks which you want: its clips on this model, or the file itself |
| Pause or play on | **Pause** / **Play** |
| See one instant | Drag the time slider: the clip pauses where you let go |
| Slow it down or speed it up | **speed**, from `0` (frozen) to `4` |
| Play it once | Untick **loop**: it stops on its last key |
| Look around | Right mouse (or Alt + left) turns around the model, the middle mouse moves the view, the wheel comes closer, F frames the model again |

### Events on a clip

Under the controls, a timeline of the clip playing holds its [markers and intervals](animation.md#footsteps-and-hit-windows-markers):
what a game hears as `aylo.AnimationMarker` events (a footstep, a hit window). They are kept in the graph the
[Animator panel](#animator) has open, in its `[clip]` section for that clip, so open the graph your game uses there
first. The yellow line is where the clip is; a marker's color says who hears it: green both sides, red the server, blue
the clients.

| To | Do |
|---|---|
| Add a marker | Double-click the timeline where it goes, or **+ Marker** at the yellow line |
| Add an interval | **+ Interval**: from the yellow line, a fifth of the clip long |
| Move one | Drag it along the timeline; an interval keeps its length |
| Rename it, give it its side | Click it: its name (Enter to apply), who hears it, and where it is (from 0, the clip's start, to 1, its end) appear next to the buttons |
| Delete it | Click it, **Delete** |
| See one instant | Click or drag on the timeline where there is no marker: the clip pauses there |
| Save | **Save graph** writes the graph's file, as the Animator panel's **Save** does; with its **Auto-save** ticked, it is written by itself |

Ctrl+Z takes a change back. The markers apply at once to the graph your scene runs.

An actor plays its own animator: its mesh, its materials and its [exposed bones](animation.md#attach-things-to-bones)
are there. Its graph waits while the panel plays a clip. The model is shown alone, far from your scene: nothing of your
game is in view, and nothing in your game sees it. Play closes the panel's model; it plays while you edit only.

## Animator

The Animator panel edits an [animation graph](animation.md#drive-it-with-a-state-machine) without opening the file.
Double-click an `.animgraph` in the Assets panel to open it, or press **New...** and give a path under `assets/`: the
editor writes a graph of one state there.

The fastest way to a graph is to drop a file with animations (`.glb`, `.gltf`, `.fbx`) from the Assets panel onto the
Animator: **each of its clips becomes a state**, with its clip and its file filled in, and the transitions are left to
you. With no graph open, the editor makes one next to the file (`hero_anims.animgraph` for `hero_anims.glb`), which
starts in the clip whose name holds "idle", or in the first one. The file can be the character's own or one that holds
only animations. Drop it again after you added a clip to it: only the new clips get a state.

The panel has three parts:

- **Parameters**, on the left: their names, types and defaults. **+ Parameter** adds one; **x** removes it and the
  conditions that test it.
- **The graph**, in the middle: one tab per layer (**+** adds a layer), each state a box, each transition an arrow.
  The entry state (the one an animator starts in) is yellow, a blend state is marked `(blend)`. **Any state** stands
  for `from="*"`: an arrow from it may pass from every state of the layer. Drag the boxes, **Any state** too, where you
  want them: their places are saved in the file.
- **The inspector**, on the right: the state or the transition you clicked; with nothing selected, the layer (its
  weight, mode and mask) and the graph (its default fade and root bone).

| To | Do |
|---|---|
| Add a state per clip of a file | Drop the file on the graph; the states go to the layer shown. A clip named `mixamo.com` gives a state named after its file |
| Add a state | Right-click on nothing: **New state** or **New blend state** |
| Choose what a state plays | Select it: **clip** lists the clips of its **file**. Pick the file in its list, or drop one on it; `(the model's own)` is the file of the animator's `skeleton`. |
| Add a transition | Right-click a state, **Make transition**, then click the state it goes to. It passes at the end of the clip (`exit=1`) until you give it conditions |
| Choose the first state | Right-click a state, **Set as entry state** |
| Test a parameter | Select the arrow, **+ Condition**, then pick the parameter and how it compares |
| Choose the bones a layer moves | With nothing selected, in the layer's **Mask**: type a bone's name and press Enter or click elsewhere, or **Pick a bone** in the list of the model the [Animation panel](#animation) shows (type to search). A bone takes those under it, **and under**; click that button to make it **alone** |
| Change which transition wins | Select it, **Earlier** or **Later**: the first that holds passes |
| Move states | Drag them; drag on nothing to select several in a box, Shift or Ctrl+click to add one |
| Delete | Select, then Delete; or right-click, **Delete** |
| Look around | The middle mouse moves the view, the wheel zooms, right-click on nothing, **Frame all** fits the layer |
| Save | Nothing to do: the file is written shortly after each change, and before the game plays. Untick **Auto-save** to write it only with **Save**; the title shows `*` while it has unsaved changes |

Every change is checked as the game would read the file: one the game would refuse (two states of the same name, a
transition with no condition and no exit) is not made, and the panel says why in red. A change applies at once to the
graph the game runs, so the animators of your scene follow it while you edit. Ctrl+Z takes it back.

To see the graph move a model, select a character of the scene, in the Hierarchy or the Scene panel: the Animator opens
its graph and the [Animation panel](#animation) shows it alone, running that graph. What you open by hand after that stays
until you select another one. Without a character, drop a model on the Animation panel and tick **Preview** in the
Animator: the model runs the graph from its entry state, the state playing is lit with a bar for how far its clip is,
and the arrow of a crossfade under way is drawn thick. The parameters column then shows their live values: drag a
number, tick a bool, press **Fire** for a trigger, and watch the transitions pass. A clip clicked in the Animation
panel stops the preview. With the preview's model there, the **clip** of a state that plays the model's own file is
picked in the list of its clips; without it, type the clip's name.

Select an arrow, and **Preview**, in its settings, plays that transition on the character, over and over: the end of the
state it leaves, the crossfade, then the state it enters. The bar under the slider shows the three, the crossfade in the
middle. Drag the slider to hold a pose, change **fade** or **exit time** and see the result at once. The conditions do
not count there, and an arrow from **Any state** is shown from one of the states it may leave.

### Blend trees

A [blend state](animation.md#blend-clips-by-a-parameter) holds several clips, its motions. Double-click it, or press
**Open blend tree** in the inspector, and the graph area shows what is inside: **Start**, with the parameters the blend
follows, a box per motion with its clip and where it plays alone, and **End**, the pose they give together. The button
with the layer's name, at the top, goes back to the states.

Under it, the character you selected plays the blend alone. Drag the slider of a parameter, from the first motion to the
last, and watch the clips mix: each box is lit while its clip counts, with a bar for its share of the pose. **Pause**
holds the pose, and the mouse moves the camera as in the [Animation panel](#animation). The sliders change neither the
file nor the game. With no character selected, drop a model on the picture.

| To | Do |
|---|---|
| Make a blend state | Right-click on nothing, **New blend state**; or tick **blend clips** on a state, whose clip becomes the first motion. The graph needs a `float` or `int` parameter |
| Choose the parameters it follows | With no motion selected: **x**, and **y** for a blend along two |
| Add a motion | **+ Motion**, or drop a file with animations on the blend: a motion per clip, each 1 further than the last |
| Change a motion | Click it: its **clip**, its **file**, and where it is on each parameter (**at**) |
| Remove a motion | Select it, then Delete; a blend keeps one at least |

### While the game plays

Press Play, then click a character in the Hierarchy: if its `aylo.Animator` runs a graph, the Animator panel opens
that graph and follows the character. The state it plays is lit, with a bar for how far its clip is; the arrow of a
crossfade under way is drawn thick; the parameters column shows the values the game gives them (a trigger reads `set`
until a transition takes it), and each layer's tab its weight. Run the character: you see it leave `idle` for `run`
as its `speed` grows. These values are the game's, so the panel shows them and does not change them; you can still
edit the graph, and the character follows the change at once. In the Scene panel, the selected character's skeleton
is drawn over its model, each bone a line from its parent.

The editor keeps where you put each state in the file, as `editorX` and `editorY` on its `[state]` line, and where you
put **Any state** on the `[layer]` line (`[animgraph]` for the base layer); the game ignores them. Saving writes the whole file again in a fixed order, so the comments and the layout of a file written by
hand are not kept.

## Pitfalls

!!! warning
    Stop only puts the scene back. What existed before Play and is not part of the scene keeps what the game did to it,
    and the resources and the state your scripts keep in variables stay as they are. If your game needs a clean start,
    have its `Startup` set it up, and restart the editor.

- An entity with no component does not appear in the Hierarchy.
- A material read again by hot reload keeps its undo list: an undo can bring back a value from before the reload.
- A scene cannot be opened while playing: press Stop first.
- A node turned, under a parent scaled differently on each axis, moves a little when you drag it out or in: a transform
  cannot hold the shear.
- The editor draws through the renderer you named. It needs one that can draw into a texture, which `vulkan` does. The
  pictures of the files need it too: with another one, only the images have theirs.
- Your game has no light, and the Scene panel does: this is the editor's light (**View**, **Editor light**). Press Play,
  or select the camera, to see the game's.
- Leave the editor out of what you ship: `aylo-runtime` has no editor, and `aylo-editor` is not part of what you ship.

## See also

- [Capsules](capsules.md): what a scene is, and how a game spawns and switches them.
- [Capsule file format](capsule-format.md): what the editor writes.
- [Particles](particles.md): the effects the Particles panel edits.
- [Animation](animation.md): the clips the Animation panel plays and the graphs the Animator edits.
- [Project settings](project-settings.md#editor): the `editor` section.
