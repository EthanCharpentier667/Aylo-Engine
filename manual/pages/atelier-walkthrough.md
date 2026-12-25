# Walkthrough: the Atelier

The Atelier is the engine's 3D demo, written only in Luau, in `examples/games/atelier/game/`. A wooden mannequin hangs on
its stand in a painter's studio. It wakes up, falls off, gets up, looks at its hands and takes its two brushes; then you
walk it around the room and paint. This page follows one character through the [animation](animation.md) features: a
state machine, layers, markers, root motion, a ragdoll, bones, inverse kinematics, and a strike that acts only during
its window, all over the network. The studio around it is a [scene](capsules.md) you open and change in the
[editor](editor.md).

![The mannequin on its stand, in the studio](images/atelier.webp)

## Run it

The engine zip has the game too, in `templates/atelier/`. From the engine's repository:

```sh
./aylo-runtime --server examples/games/atelier/game
./aylo-runtime examples/games/atelier/game      # one per player
./aylo-editor examples/games/atelier/game       # the scene in the editor: press Play
```

| Input | Does |
|---|---|
| `W` `A` `S` `D` or the arrows | walk |
| left button | paint with the blue brush |
| right button | paint with the red brush |

A short click makes one sweep. Hold the button, and the brush follows the cursor. The first player gets the opening
cutscene; the others start beside the stand.

## The files

```
game/
  project.luau            settings
  scripts/
    shared/               required by both sides
      main.luau           loads the scene; the replicated components, the aim packet, the input actions
      rules.luau          the constants: sizes, speeds, and the moments of the clips
      surfaces.luau       what can be painted, as planes, and how far an arm reaches
      turn.luau, curve.luau                    rotations of a brush, values along a smooth curve
    behaviours/           what a node of the scene does by itself
      easel.luau          tells where the canvas is, wherever the scene puts the easel
      stand.luau          tips over as the first mannequin comes off it
      studio_camera.luau  the shots of the cutscene, then the view behind your mannequin
    server/
      main.luau           players, cutscene, fall, walk, brushes, animation
      paint.luau          the strokes
    client/
      main.luau           requires the files below
      look.luau           the screen effects that make the picture look painted
      painters.luau       the mannequins, where the server says
      brushes.luau        their brushes: on the floor, in the hands, on the back
      arm.luau, feet.luau the inverse kinematics of the arm that paints and of the feet
      strokes.luau, splats.luau                the paint
      aim.luau, dust.luau the cursor, the dust
  assets/                 models, materials, shaders, textures
    scenes/studio.scene                        the studio: the room, what lies in it, the lights, the camera
    actors/mannequin.actor                     a player's mannequin
    props/                                     what the scene places: the easel, the stand, a paint pot, the plants
    models/mannequin.animgraph                 the state machine, the ragdoll, the markers
```

The scripts of `examples/games/atelier/blender/` and the rig beside them make the models and the clips. You do not need
them to play or to change the scripts.

## The plugins

```luau
engine.settings.plugins = { "aylo.Input", "aylo.graphics", "aylo.Shader", "aylo.Mesh", "aylo.Animation", "aylo.Physics", "aylo.Ragdoll", "aylo.Capsule" }
engine.settings.physics.gravity3D = { 0, -32, 0 }
```

Both sides list them: the server plays the animations too, without drawing. The client adds `aylo.Ui`, to know where the
cursor is. Gravity is more than three times the Earth's: only the mannequin falls, and a small wooden figure should drop hard.

## The studio is a scene

Open the game in the editor: `studio.scene` is there, with its nodes in the Hierarchy. Move a pot, change the colour of a
light, drag a `props/plant_big.capsule` from the Assets, save, and the game has it. No script builds the room.

`shared/main.luau` loads the scene when the game starts, on both sides:

```luau
engine.ecs.system("atelier.LoadScene", {
	phase = "Startup",
	side = "both",
	run = function(ctx)
		engine.capsule.load(ctx, "scenes/studio.scene")
	end,
})
```

`engine.settings.editor.scene` in `project.luau` names the same file, so the editor opens it.

**Each node says its side.** What is only drawn (`Room`, `Paint`, `Plants`, `Lights`, `Camera`) is `side=client`. The
boxes under `Collision`, which the ragdoll falls on, are the server's. `Stand` and `Easel` are `both`: each side has its
copy.

**One prop, several times.** The three pots are instances of `props/paint_pot.capsule`. Each writes only what differs: its
place, and for two of them, the materials of its colour.

```text
[node path="Paint/OchrePot" instance="props/paint_pot.capsule" side=client]
aylo.Transform3D = { position = (-1.1, 0, -1.15), rotation = (0, -0.573576, 0, 0.819152) }
aylo.MeshRenderer = { materials = ["materials/tin.material", "materials/label_ochre.material", "materials/pot_paint_ochre.material", "materials/tin.material"] }
```

**A [Behaviour](behaviours.md) links a node to the scripts.** The brushes can paint the canvas, so the rules must know
where it is. The easel carries `atelier.Easel`, whose `onStart` says it. Move the easel in the editor, and the canvas you
paint moves with it:

```luau
local Easel = engine.behaviour("atelier.Easel", { fields = {}, side = "both" })

function Easel:onStart()
	local transform = self:getComponent("aylo.Transform3D")
	surfaces.placeEasel(transform.position, transform.rotation)
end
```

Two more nodes move by themselves, on the clients only: `Stand` carries `atelier.Stand`, and `Camera` carries
`atelier.StudioCamera`. The fields of a Behaviour are in the Inspector, so you can set how the camera follows without
opening a script:

```luau
local StudioCamera = engine.behaviour("atelier.StudioCamera", {
	fields = {
		offset = "vec3", -- where it follows from: metres from the mannequin's feet, in the room's axes
		lookHeight = "f32", -- what it looks at: metres over the mannequin's feet
		smoothing = "f32", -- how fast it follows: higher is tighter
	},
	defaults = { offset = { x = 0, y = 1.9, z = 3 }, lookHeight = 1, smoothing = 4 },
	side = "client",
	after = { "atelier.WatchPainters" },
})
```

## The mannequin is an actor

`actors/mannequin.actor` holds all that a mannequin is: its model, its animator, its ragdoll and its game data. The
server spawns one for each player:

```luau
local painter = engine.capsule.spawn(ctx, "actors/mannequin.actor", {
	["atelier.Painter"] = { position = rules.tbl(position), tip = rules.tbl(position), phase = rules.onStand },
	["aylo.Transform3D"] = { position = position },
})
ctx.commands:add(painter, "net.Owner", { client = client })
ctx.commands:add(painter, "net.PlayerInput", {})
```

It reaches the clients [with its look](capsules.md#actors-the-server-spawns): no client script adds the model. Its two
brushes are nodes of the actor, `BlueBrush` and `RedBrush`. They are `side=client`, so each client spawns its own, and the
server knows nothing of them.

The server keeps the list of the connected players, and gives a mannequin to each one that has none. It does not spawn it
when `net.ClientConnected` arrives: in the editor, you are connected while you edit the scene, before Play.

## One animator on each side

The actor gives the same animator to both sides:

```text
aylo.Animator = { skeleton = "models/mannequin_rigged.glb", graph = "models/mannequin.animgraph", applyRootMotion = false, exposedBones = ["Torso", "Hand.L", "Hand.R", "Foot.L", "Foot.R", "Head"] }
```

The server sets the parameters of the graph. The clients' animators follow it by themselves: no script sends an
animation. See [Which side](animation.md#which-side).

The graph has two layers:

- the **base layer** plays the cutscene, then stands or walks (`onStand`, `awaken`, `pickUp`, `idle`, `walk`);
- the layer **`brushes`**, masked to the torso and what hangs from it, draws a brush, strikes and puts it away. So the
  mannequin paints while it walks.

```text
[layer name="brushes"]
mask = { subtree="Torso" }

[state name="none"]
[state name="strikeLeft" clip="StrikeLeft" loop=false]
[transition from="*" to="strikeLeft" fade=0.08]
when = { parameter="strikeLeft" }
[transition from="strikeLeft" to="none" exit=1 fade=0.2]
```

See [Layers](animation.md#layers-shoot-while-running).

## The cutscene

`atelier.Painter` holds a `phase` and the time in it. The server's `atelier.Cutscene` system moves from one phase to the
next in `FixedUpdate`, and `atelier.Animate` gives the phase to the graph:

```luau
engine.animation.set(animator, "phase", data.phase)
```

**The clips move the mannequin.** `awaken` and `pickUp` are marked `rootMotion=true`. The animator does not apply it
(`applyRootMotion = false`): the server adds it to its own position and yaw, the only ones the clients draw.

```luau
local motion = ctx:get(painter, "aylo.RootMotion")
if motion and data.phase ~= rules.free then
	local turn = quat.fromEuler(0, data.yaw, 0)
	data.position = rules.tbl(rules.vec(data.position) + quat.rotate(turn, motion.translation))
	data.yaw = (data.yaw + motion.yaw + math.pi) % (2 * math.pi) - math.pi
end
```

**The fall is not in a clip.** For about a second, the [physics have the body](animation.md#fall-down-ragdolls). The
clip goes on underneath and waits on the floor; when the ragdoll stops, the bones go to it from where they lie.

```luau
local falls = painter.phase == rules.awakening
	and painter.phaseTime >= rules.fall.from
	and painter.phaseTime < rules.fall.to
if falls and not ragdoll.active then
	ragdoll.velocity = rules.vec(rules.fall.velocity)
	ragdoll.blend = rules.fall.blend
end
ragdoll.active = falls
```

A ragdoll needs something to land on: the floor and the walls are [`aylo.Collider3D`](physics.md#3d-bodies) boxes, the
nodes under `Collision` in the scene, on the server.

**The camera is a client's business.** `behaviours/studio_camera.luau` reads the phase and its time, and glides along a
list of shots.

## Painting: a strike and its window

A strike is an attack that leaves paint. A click only starts it; the brush paints during a part of it, and the server
decides which part.

1. `atelier.Brushes` reads `strikeLeft` and `strikeRight`. If the brush is on the back, it starts `drawStrike`, else
   `strike`. `atelier.Animate` triggers the state of that name in the graph.
2. In `drawStrike`, the hand must close on the brush first. The clip says when, with a server
   [marker](animation.md#footsteps-and-hit-windows-markers):

    ```text
    [clip name="DrawStrikeLeft"]
    marker = { name="grab", at=0.233, side="server" }
    ```

    `atelier.BrushMoments` reads `aylo.AnimationMarker` and writes that the brush is out.

3. `server/paint.luau` runs the strike in four stages: `raise`, `near` (the bristles come to the surface), `paint` and
   `lift`. **Only `paint` leaves something**: it is the window. It lasts `rules.sweepTime` for a click, or as long as the
   button is held.

This window is a stage of a script, not an `interval` of the clip, because the player decides how long it lasts. For a
blow whose length never changes, an [`interval`](animation.md#footsteps-and-hit-windows-markers) is all you need.

The client sends what the cursor points at, in an unreliable [packet](networking.md#your-own-messages), every frame. The
server does not trust it: it drops a surface or a number that makes no sense, and brings the point back within the arm's
reach (`surfaces.reach`).

## Paint as entities

Each time the bristles went 11 cm further, the server spawns a length of stroke:

```luau
engine.ecs.component("atelier.Stroke", {
	fields = { surface = "u32", start = "vec3", middle = "vec2", finish = "vec2", ... },
	replication = "spawnOnly",
})
```

- **`spawnOnly`**: paint never moves, so each length is sent once. A player who joins later gets all of it: see
  [Large worlds](networking.md#large-worlds).
- **What changes is a component of its own.** Paint in the air runs down after a while. The server adds the tag
  `atelier.Falls`, and the clients play the fall: the length itself is not sent again.
- **One model for every length.** `client/strokes.luau` gives each entity the same flat strip, and
  `shaders/stroke.glsl` bends it along its curve, from [values of its own](materials.md#one-value-per-drawing).
- **The oldest goes first**, past `rules.maxStrokes`.

## Brushes in the hands

The actor exposes the bones the scripts need (`"Torso"`, `"Hand.L"`, `"Hand.R"`, the feet and the head).

- **The arm** (`arm.luau`). While the server says the bristles are near a surface, an
  [`aylo.TwoBoneIK`](animation.md#feet-on-the-ground-eyes-on-a-target-ik-and-look-at) brings the hand where it holds the
  brush best, and an `aylo.LookAt` turns the chest and the head toward the paint. Their `weight` goes up and down
  smoothly, so the arm leaves its clip and comes back to it without a jump.
- **The feet** (`feet.luau`). The clip `Walk` has the markers `plantLeft` and `liftLeft`, and the same for the right.
  Between the two, an `aylo.TwoBoneIK` holds the foot where it landed: it does not slide.
- **The brushes** (`brushes.luau`) are children of the mannequin, not of its hands: one goes from the floor to a hand to
  the back, and points where the paint is. `atelier.HoldBrushes` places them each frame, once the bones have moved. It is
  a system and not a Behaviour, because a Behaviour has no hook in `PostUpdate`:

    ```luau
    phase = "PostUpdate",
    after = { "aylo.Animation.ExposeBones", "aylo.Animation.Sync" },
    before = { "aylo.Transform.Propagate" },
    ```

    See [Place something by a bone, in the same frame](animation.md#place-something-by-a-bone-in-the-same-frame).

## The painted look

The materials share one shader library, `shaders/lib/paint.glsl` (see [Shader libraries](shader-libraries.md)), and
`client/look.luau` ends the picture with [screen effects](screen-effects.md): a bloom, an anisotropic Kuwahara filter
between two sharpens, a little chromatic aberration, a vignette and the tonemap.

## What to take from it

1. The server owns what happens: the phase, the position, the brush that paints. The clients draw it, and may be as
   fancy as they like: the arm's IK, the dust and the camera never go over the network.
2. Put the moments of a clip in its graph, as markers. Then a script does not count frames.
3. Let each tool do its part: a clip for the acting, the physics for the fall, inverse kinematics for what must touch
   the world.
4. Replicate what a thing is, once, rather than what it looks like every frame.

## See also

- [Animation](animation.md), [2D and 3D](3d.md), [Physics](physics.md), [Networking](networking.md)
- [The AYLO Duel walkthrough](duel-walkthrough.md): a complete 2D game, with a menu and rounds
