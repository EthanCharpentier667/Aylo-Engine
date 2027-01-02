# Animation

The animation plugin reads the skeletons and the animation clips of your 3D models: the bones a character is rigged
with, and the moves (walk, run, attack) made for it in Blender, Maya or Mixamo. It runs on the server and on the
clients, and needs no window: the server reads the same files, as it is the one that will move the characters. Add it
in `project.luau`:

```luau
-- project.luau
engine.settings.plugins = { "aylo.Mesh", "aylo.Animation" }
```

It requires `aylo.Transform`, which comes with it.

!!! note "What is there today"
    You can play a clip on a model, crossfade to another, slow it down, stop it, hear when it ends, and let a state
    machine of an `.animgraph` file pick and blend the clips from values your scripts set. Layers and the bones a
    script can follow come next, on this page.

## Play a clip

Give a model an `aylo.Animator` next to its `aylo.MeshRenderer`. Its `skeleton` is the same model file, and it plays
one of the file's clips:

```luau
-- scripts/main.luau (both sides)
local heroMesh = engine.assets.mesh("characters/hero.glb")
local hero = engine.assets.animations("characters/hero.glb")

engine.ecs.system("game.SpawnHero", {
	phase = "Startup",
	side = "client",
	run = function(ctx)
		local animator = { skeleton = hero }
		engine.animation.play(animator, "Idle")
		ctx.commands:spawn({
			["aylo.Transform3D"] = {},
			["aylo.MeshRenderer"] = { mesh = heroMesh },
			["aylo.Animator"] = animator,
		})
	end,
})
```

Every frame, the plugin moves the clip's time, computes the pose of every bone, and the model is drawn in that pose.
Before the file is read, the model shows its rest pose.

To change what plays, write the animator from a system that lists it under `write`:

```luau
engine.ecs.system("game.HeroMoves", {
	phase = "Update",
	side = "client",
	query = { read = { "game.Hero" }, write = { "aylo.Animator" } },
	run = function(ctx)
		for _, hero, animator in ctx.query do
			if hero.speed > 3 then
				engine.animation.crossfade(animator, "Run", 0.2)
			elseif hero.speed > 0.1 then
				engine.animation.crossfade(animator, "Walk", 0.2)
			else
				engine.animation.crossfade(animator, "Idle", 0.3)
			end
		end
	end,
})
```

Calling `play` or `crossfade` every frame is fine: a clip already playing goes on, without starting again.

While it fades out, the clip you leave goes on as it was: at its own speed, and held on its last pose if it does not
loop and is over. The `loop` and `speed` you pass are those of the new clip.

### Clips from other files

A Mixamo character comes as one file for the character and one file per animation. Ask for each file, and name the
file of the clip with `animations`:

```luau
local hero = engine.assets.animations("characters/hero.fbx")
local jump = engine.assets.animations("characters/jump.fbx")

-- in a system that writes the animator:
engine.animation.play(animator, "mixamo.com", { animations = jump, loop = false })
```

Mixamo names every clip `mixamo.com`, so the file tells them apart. The clip moves the bones of the same names (see
[Files](#files)).

In a [graph](#drive-it-with-a-state-machine), a state names the file the same way:
`[state name="jump" clip="mixamo.com" animations="characters/jump.fbx"]`. The editor writes these lines for you: drop the
file on its [Animator panel](editor.md#animator), and each clip becomes a state.

### Hear that a clip ended

A clip played with `loop = false` stops on its last key: `playing` turns `false` and the event `aylo.AnimatorFinished`
is sent once.

```luau
engine.ecs.system("game.BackToIdle", {
	phase = "Update",
	side = "client",
	events = { read = { "aylo.AnimatorFinished" } },
	run = function(ctx)
		for event in ctx.events.read("aylo.AnimatorFinished") do
			if event.clip == engine.assetId("Attack") then
				print("the attack of", event.entity, "is over")
			end
		end
	end,
})
```

### Which side

The plugin computes the pose on the server and on the clients, so both get the same pose. Each side needs the
`aylo.Animator` itself: put it in a [capsule](capsules.md) (`aylo.Animator = { skeleton = "characters/hero.glb", clip =
"Idle" }`), which every side spawns, or add it on each side.

**The server decides what plays.** On a server, the plugin gives each animated entity an `aylo.AnimatorSync`, which is
replicated: the clip, the state of each layer of the graph, its time, and the parameters, layer weights and speeds your
scripts set. Each client's animator follows it. So your server scripts call `engine.animation.set`, `trigger`, `play`,
`setLayerWeight`, `setLayerSpeed` or `replaceAnimations`, or write `timeScale`, and every client shows the same thing, even a trigger that
came and went between two snapshots: the client enters the state the server entered. A client runs the same graph
between snapshots, so the motion stays smooth; it jumps to the server's time only when it is more than a fifth of a
second off (`0.15` of a blend's cycle). No bone pose crosses the network. The sync is sent when something in it changes,
and its times once a second: about a hundred bytes then, nothing in between.

A client never writes `aylo.AnimatorSync`. A client script may still drive its own animators (a menu's model, an
effect) when they are not replicated: give them `replicate = false`, which keeps an animated entity of the server
off the network too.

## Drive it with a state machine

Picking clips with `if`s in a system grows hard to follow once a character can walk, run, jump and attack. An
**animation graph** moves that logic to a file: it lists the character's **states** (each plays one clip), the
**transitions** between them, and the **parameters** they test. Your scripts only set the parameters (how fast the
character goes, whether it is on the ground, that it just attacked) and the graph picks what plays.

```text
# assets/characters/hero.animgraph
[animgraph fade=0.2]

[parameter name="speed" type=float]
[parameter name="grounded" type=bool default=true]
[parameter name="attack" type=trigger]

[state name="idle" clip="Idle"]
[state name="walk" clip="Walk"]
[state name="run" clip="Run" speed=1.2]
[state name="attack" clip="Slash" loop=false]

[transition from="idle" to="walk"]
when = { parameter="speed", above=0.1 }

[transition from="walk" to="idle"]
when = { parameter="speed", below=0.1 }

[transition from="walk" to="run"]
when = { parameter="speed", above=4 }
when = { parameter="grounded", equals=true }

[transition from="run" to="walk"]
when = { parameter="speed", below=4 }

[transition from="*" to="attack" fade=0.05]
when = { parameter="attack" }

[transition from="attack" to="idle" exit=1]
```

Give the animator the graph instead of a clip, and feed the parameters from a system that writes it:

```luau
-- scripts/main.luau (both sides)
local heroMesh = engine.assets.mesh("characters/hero.glb")
local hero = engine.assets.animations("characters/hero.glb")
local heroGraph = engine.assets.animgraph("characters/hero.animgraph")

engine.ecs.system("game.SpawnHero", {
	phase = "Startup",
	side = "client",
	run = function(ctx)
		ctx.commands:spawn({
			["aylo.Transform3D"] = {},
			["aylo.MeshRenderer"] = { mesh = heroMesh },
			["aylo.Animator"] = { skeleton = hero, graph = heroGraph },
			["game.Hero"] = {},
		})
	end,
})

engine.ecs.system("game.FeedHeroGraph", {
	phase = "Update",
	side = "client",
	query = { read = { "game.Hero" }, write = { "aylo.Animator" } },
	run = function(ctx)
		for _, hero, animator in ctx.query do
			engine.animation.set(animator, "speed", hero.speed)
			engine.animation.set(animator, "grounded", hero.onGround)
			if hero.justAttacked then
				engine.animation.trigger(animator, "attack")
			end
		end
	end,
})
```

The animator starts in the first state of the file. Every frame, the plugin passes the first transition, in the file's
order, that leaves the current state and whose conditions all hold, and crossfades into its state's clip. In a capsule,
name the file: `aylo.Animator = { skeleton = "characters/hero.glb", graph = "characters/hero.animgraph" }`.

### Parameters

| Type | Holds | Set it with |
|---|---|---|
| `float` | any number | `engine.animation.set(animator, "speed", 2.5)` |
| `int` | a whole number | `engine.animation.set(animator, "weapon", 2)` |
| `bool` | `true` or `false` | `engine.animation.set(animator, "grounded", true)` |
| `trigger` | set or not | `engine.animation.trigger(animator, "attack")` |

A parameter no script set has its `default` (`0` or `false` when the file gives none). A **trigger** stays set until a
transition that tests it passes, then turns off by itself: one `trigger` call, one attack, even if a system calls it
several frames in a row before the transition can pass.

The values live in the animator (`parameterNames` and `parameterValues`), so a parameter set on one entity changes
only that entity. `engine.animation.get(animator, name)` gives back what a script set, or `nil`.

### Transitions

A transition passes when:

- the animator is in its `from` state, or `from = "*"` and it is in any state but `to`;
- its `exit`, when it has one, is reached: the part of the clip already played, from `0` to `1` (`exit=1`: the clip's
  end, for a clip with `loop=false`; on a looping clip, the end of the current loop);
- each of its `when` lines holds.

| `when` on a | Writes | Holds when |
|---|---|---|
| `trigger` | `when = { parameter="attack" }` | the trigger is set |
| `bool` | `when = { parameter="grounded", equals=true }` (or `differs`) | the value is, or is not, the one given |
| `float`, `int` | `when = { parameter="speed", above=4 }`, or `below`, `atLeast`, `atMost`, `equals`, `differs` | the comparison is true: `above` and `below` leave the number out, `atLeast` and `atMost` take it in |

One transition passes a frame at most, and the order of the file decides between two that could pass: put a
`from="*"` transition first so that it wins over the others.

### Blend clips by a parameter

Switching between walk and run at a speed of 4 makes the character jump from one pace to the other. A **blend state**
mixes several clips instead, by the value of a parameter: at speed 0 it plays idle, at 1.5 walk, at 5 run, and in
between a mix of the two nearest. Give the state an `x` parameter and one `motion` line per clip, at the value where
that clip plays alone:

```text
[parameter name="speed" type=float]

[state name="move" x="speed"]
motion = { clip="Idle", x=0 }
motion = { clip="Walk", x=1.5 }
motion = { clip="Run", x=5 }
```

Your script sets `speed` as before, and the state follows it every frame, with no transition. The clips stay **in
step**: each one is at the same part of its cycle, so a left foot down in the walk is a left foot down in the run,
and the feet do not slide while the mix changes. Make the clips of one blend start on the same foot.

For a character that walks in every direction (strafing), give the state a second parameter, `y`, and place each clip
on a plane:

```text
[parameter name="moveX" type=float]
[parameter name="moveY" type=float]

[state name="strafe" x="moveX" y="moveY"]
motion = { clip="Idle", x=0, y=0 }
motion = { clip="Forward", x=0, y=1 }
motion = { clip="Back", x=0, y=-1 }
motion = { clip="Left", x=-1, y=0 }
motion = { clip="Right", x=1, y=0 }
```

```luau
-- in a system that writes the animator; `move` is the character's direction in its own frame
engine.animation.set(animator, "moveX", move.x)
engine.animation.set(animator, "moveY", move.y)
```

Between three clips, the engine mixes the three; past the outermost clips, it plays the nearest edge between two of
them. A state is either one clip (`clip=`) or a blend (`x=` and its `motion` lines), and the transitions in and out
of it work the same. In a blend state, the animator's `time` is the part of the cycle played, from `0` to `1`, and
`clip` is none.

### Layers: shoot while running

A character that shoots while it runs plays two things at once: the legs run, the arms and chest aim and fire. Give
the graph a **layer** for the upper body. Every state before the first `[layer]` is in the **base** layer, the one you
had so far; the states after a `[layer]` section are that layer's, with a state machine of their own on the same
parameters. A `mask` says which bones the layer moves: `subtree` takes a bone and every bone under it, `bone` a bone
alone. A layer with no mask moves every bone.

```text
[parameter name="speed" type=float]
[parameter name="shoot" type=trigger]

[state name="idle" clip="Idle"]
[state name="run" clip="Run"]
[transition from="idle" to="run"]
when = { parameter="speed", above=0.1 }
[transition from="run" to="idle"]
when = { parameter="speed", below=0.1 }

[layer name="upper"]
mask = { subtree="Spine" }

[state name="none"]
[state name="shoot" clip="Shoot" loop=false]
[transition from="none" to="shoot" fade=0.1]
when = { parameter="shoot" }
[transition from="shoot" to="none" exit=1 fade=0.2]
```

```luau
-- in a system that writes the animator; `speed` is how fast the character moves, `fired` whether it shot
engine.animation.set(animator, "speed", speed)
if fired then
    engine.animation.trigger(animator, "shoot")
end
```

The legs follow `speed` in the base layer, and the `upper` layer plays the shot on the spine and everything above it.
A state with no `clip` in a layer above the base (`none` here) moves nothing: the bones keep the pose of the layers
below, so the layer fades in when it enters `shoot` and out when it goes back. A transition goes between two states of
the same layer, and the first state of a layer is where it starts. Layers apply in the file's order, each over the
ones before it.

**Weight.** A layer has a `weight`, from `0` (it does nothing) to `1` (its pose replaces the one below on its bones),
`1` by default. Set it in the file, `[layer name="upper" weight=0.5]`, or change it from a script, to raise a gun
slowly for instance:

```luau
engine.animation.setLayerWeight(animator, "upper", aim) -- aim from 0 to 1
```

**Additive layers.** With `mode=additive`, a layer adds what its clips do on top of their first key, instead of
replacing the pose: a breath, a recoil, a flinch, played over whatever the character does. Make such a clip start
from a neutral pose, since its first key is what is taken away.

```text
[layer name="breath" mode=additive weight=0.6]
[state name="breathe" clip="Breathe"]
```

Layers work while a script drives the base layer with `play` or `crossfade`, too: the base layer waits, the others go
on.

### Slow motion and freezes

`aylo.Animator` has a `timeScale` that multiplies the time of the whole character: the legs, every layer and the
crossfades under way. `0.25` is slow motion, `1` the normal pace, `0` a freeze.

```luau
-- server: ice freezes a character, then lets it go
engine.ecs.component("game.Frozen", { fields = { left = "f32" }, presence = "serverOnly" })

engine.ecs.system("game.Freeze", {
	phase = "Update",
	query = { write = { "game.Frozen", "aylo.Animator" } },
	run = function(ctx)
		for _, frozen, animator in ctx.query do
			frozen.left = math.max(frozen.left - ctx.time.delta, 0)
			animator.timeScale = if frozen.left > 0 then 0 else 1
		end
	end,
})
```

A frozen character holds its pose: its graph changes no state, and a trigger set meanwhile waits until it moves again.
`timeScale` is about the animation only: [root motion](#walk-with-the-feet-root-motion) stops with it, but an entity
your script or physics moves goes on.

To change the pace of **one layer**, give its name to `setLayerSpeed`. The number multiplies the `speed` of whatever
state the layer plays, and stays when it changes state:

```luau
engine.animation.setLayerSpeed(animator, "upper", 2) -- a haste effect: it reloads twice as fast
```

The layer's markers and its transitions with an `exit` follow, since they depend on where its clip is. Crossfades keep
their duration. The layer of the states before the first `[layer]` is named `"base"`.

Do not use the animator's `speed` for this in a character with a graph: it drives the base layer only, and the graph
writes it each time that layer changes state.

### Change weapon: the same graph, other clips

A character moves the same way with a rifle and with a pistol, but its clips differ. Keep one graph, and one file of
clips per weapon, where the clips have the **same names**. `replaceAnimations` then makes the graph play one file in
place of another:

```luau
-- while loading, on both sides
local rifle = engine.assets.animations("characters/rifle.glb")
local pistol = engine.assets.animations("characters/pistol.glb")

-- in a system that writes the animator:
engine.animation.replaceAnimations(animator, rifle, pistol) -- every clip of rifle.glb now comes from pistol.glb
engine.animation.replaceAnimations(animator, rifle, nil) -- those of rifle.glb again
```

It reaches every state and every motion of the graph that uses the first file, in **every layer**. A state that names no
file uses the character's own: give that file's id to replace it. Call the function again with a third file to change
weapon once more: the second argument stays the file the graph names. Several files can be replaced at once, one call
each.

What to know:

- The change is immediate, in the state the character is in, at the same time of the clip. There is no crossfade.
- A clip the other file does not have, by its exact name, goes on from the file the graph names, and the console says
  so once.
- The [markers](#footsteps-and-hit-windows-markers) of the clip replaced still fire, at the same part of the new clip. A
  `[clip]` section that names the other file gives it markers of its own.
- A clip your script starts with `play` or `crossfade` is not replaced: you name its file yourself.
- Call it on the server: the clients follow. They need the files too, so ask for them while loading on both sides.

### Footsteps and hit windows: markers

A footstep sound when a foot lands, a hit that counts only while the sword swings: give the clip **markers** in the
graph file. A `[clip]` section names a clip and lists its `marker` lines (an instant) and `interval` lines (a window,
from one point to another), each at a part of the clip, from `0` (its start) to `1` (its end). Each says its `side`:
`"client"` for what is seen and heard, `"server"` for gameplay, `"both"` (the default) for both.

```text
[clip name="Walk"]
marker = { name="footstep", at=0.25, side="client" }
marker = { name="footstep", at=0.75, side="client" }

[clip name="Slash" animations="characters/attacks.glb"]
interval = { name="hit", from=0.3, to=0.55, side="server" }
```

Each time an animator of this graph passes one, the plugin sends the event `aylo.AnimationMarker`, on the sides the
marker names only, in the order they are passed: `entity`, `clip`, `name`, and `phase`, `"instant"` for a marker,
`"begin"` and `"end"` when an interval is entered and left.

```luau
-- client: a step sound
engine.ecs.system("game.Footsteps", {
	phase = "Update",
	side = "client",
	events = { read = { "aylo.AnimationMarker" } },
	run = function(ctx)
		for event in ctx.events.read("aylo.AnimationMarker") do
			if event.name == "footstep" then
				-- play the step sound at the entity
			end
		end
	end,
})

-- server: the blade hurts while the "hit" window is open
engine.ecs.system("game.HitWindow", {
	phase = "Update",
	side = "server",
	events = { read = { "aylo.AnimationMarker" } },
	components = { write = { "game.Sword" } },
	run = function(ctx)
		for event in ctx.events.read("aylo.AnimationMarker") do
			if event.name == "hit" then
				local sword = ctx:get(event.entity, "game.Sword")
				if sword then
					sword.active = event.phase == "begin"
				end
			end
		end
	end,
})
```

A frame that passes several markers, even around the loop more than once, sends each one, in order. Without
`animations`, a `[clip]` section is for the clip of that name in any file; with it, for that file's only. In a blend
state, the markers of the clip with the most weight are sent, so a walk and a run blended do not both step. The clip
being faded out sends none, and neither does a clip a script plays on an animator without a graph.

### Walk with the feet: root motion

Some clips carry the character: a walk that steps forward, a lunge, a turn on the spot. Played as they are, the model
walks away from its entity and snaps back when the clip loops. Mark the state `rootMotion=true` and the plugin takes
that motion out of the clip and moves the entity instead: the model stays on its entity, and the entity goes where the
feet go.

```text
[state name="lunge" clip="Lunge" rootMotion=true]
[state name="turnLeft" clip="TurnLeft" rootMotion=true]
```

Each frame, the plugin measures how far the clip's root bone moved on the ground (`x` and `z`) and how much it turned
around the up axis, and writes it in the component `aylo.RootMotion` of the entity: `translation`, a vector in the
entity's own axes, and `yaw`, in radians. Then, unless the animator's `applyRootMotion` is `false`, it moves the
entity's `aylo.Transform3D` by it, turned by the entity's rotation and scaled by its scale. The root's height (a jump, a
crouch) stays in the pose.

The root is the first bone the clip moves, its hips in most rigs. If your rig has another, name it in the
`[animgraph]` section: `root="Hips"`.

To stop at walls, let your script move the entity: set `applyRootMotion = false` and give the motion to
[`engine.physics.moveAndSlide3D`](physics.md), as you would a walking speed.

```luau
engine.ecs.system("game.Lunge", {
	phase = "Update",
	side = "server",
	query = { read = { "aylo.RootMotion" }, write = { "aylo.Transform3D" }, with = { "game.Fighter" } },
	calls = { "aylo.physics.moveAndSlide3D" },
	run = function(ctx)
		for entity, motion, transform in ctx.query do
			-- the motion is in the entity's own axes: turn it into the world's
			local delta = engine.math.quat.rotate(transform.rotation, motion.translation)
			local moved = engine.physics.moveAndSlide3D(ctx, entity, transform.position, delta)
			transform.position = moved.position
			local quat = engine.math.quat
			transform.rotation = quat.normalize(quat.multiply(transform.rotation, quat.fromEuler(0, motion.yaw, 0)))
		end
	end,
})
```

The entity needs an `aylo.Collider3D` and a kinematic `aylo.RigidBody`. `aylo.RootMotion` holds the motion of the last
frame: read it once a frame, in `Update`, not in `FixedUpdate`, which may run twice in a frame or not at all.

Only a state of the base layer moves the entity. In a crossfade, the motion is the one of the state being entered;
while a script drives the animator with `play` or `crossfade`, there is none. Setting the animator's `time` yourself
does not move the entity either: only the time that passes does.

### Back to the direct functions

`engine.animation.play`, `crossfade` and `stop` still work on an animator that has a graph: the graph waits while your
script drives it (a cutscene, an emote). `engine.animation.resume(animator)` hands it back: the graph crossfades from
the clip playing to its current state's clip, over the graph's `fade`, and goes on from there.

### Edit while the game runs

With hot reload on (a debug run), saving an `.animgraph` file reads it again. An animator in a state the new file
still has stays in it and keeps its clip's time; one whose state is gone enters the first state. A file with a mistake
is reported, and the animators keep the last graph that worked.

The editor's [Animator panel](editor.md#animator) edits a graph as boxes and arrows, and previews it on a model; the
Animation panel's [timeline](editor.md#events-on-a-clip) places the markers of a clip.

The whole format (every section, key and default) is in the [Reference](#the-animgraph-file).

## Attach things to bones

A sword in a hand, a hat on a head, a light on a shoulder: list the bones you need in the animator's `exposedBones`,
and each gets an entity of its own, a child of the model, that follows its bone every frame. Attach your entities to
that bone entity as to any parent.

```luau
-- scripts/main.luau (both sides)
local heroModel = engine.assets.animations("characters/hero.glb")
local swordMesh = engine.assets.mesh("props/sword.glb")

engine.ecs.system("game.SpawnHero", {
	phase = "Startup",
	side = "client",
	run = function(ctx)
		local hero = ctx.commands:spawn({
			["aylo.Transform3D"] = {},
			["aylo.MeshRenderer"] = { mesh = engine.assets.mesh("characters/hero.glb") },
			["aylo.Animator"] = { skeleton = heroModel, exposedBones = { engine.assetId("hand_r") } },
			["game.Hero"] = {},
		})
		ctx.commands:spawn({
			["aylo.Transform3D"] = { position = vector.create(0, 0.1, 0) }, -- in the hand's axes
			["aylo.MeshRenderer"] = { mesh = swordMesh },
			["game.Sword"] = { owner = hero },
		})
	end,
})

-- The bone's entity exists from the frame after the model is read: attach the sword once it does.
engine.ecs.system("game.HoldSword", {
	phase = "Update",
	side = "client",
	calls = { "aylo.animation.bone" },
	query = { read = { "game.Sword" }, without = { "aylo.Parent" } },
	run = function(ctx)
		for sword, held in ctx.query do
			local hand = engine.animation.bone(ctx, held.owner, "hand_r")
			if hand then
				ctx.commands:setParent(sword, hand)
			end
		end
	end,
})
```

`engine.animation.bone(ctx, entity, name)` gives the entity of the exposed bone `name` of `entity`'s animator, or
`nil` while it has none yet. To move the sword to the other hand, expose both bones and call `setParent` with the
other one: the sword keeps its own `aylo.Transform3D`, now in the other hand's axes.

Each bone entity has:

- an `aylo.Transform3D` the plugin writes every frame: the bone's pose in the model's axes, so its
  `aylo.GlobalTransform3D` is the bone in the world, ready to read (where the tip of a blade is when it hits);
- an `aylo.Name`, the bone's name, which the editor's hierarchy shows under the model while the game plays;
- an `aylo.Bone` (below).

Write the bone's names as the model file names them: Mixamo's are `mixamorig:RightHand`, Blender's what you called
them. Taking a bone out of `exposedBones` despawns its entity, **with what you attached to it**.

### Place something by a bone, in the same frame

A child of a bone entity follows it with no script. When a script places the thing itself (a brush that points at what
it paints, a rope between two hands), do it in `PostUpdate`, once this frame's animation has moved the bones and before
the engine works out where everything is drawn:

```luau
engine.ecs.system("game.HoldBrush", {
	phase = "PostUpdate",
	side = "client",
	query = { read = { "game.Hero" } },
	components = { write = { "aylo.Transform3D" } },
	calls = { "aylo.animation.bone" },
	after = { "aylo.Animation.ExposeBones", "aylo.Animation.Sync" },
	before = { "aylo.Transform.Propagate" },
	run = function(ctx)
		-- read the bone entity's aylo.Transform3D (in the model's axes), write your entity's
	end,
})
```

In `Update`, the bones are still where the last frame left them: what you place swings behind a hand that moves fast.
[The Atelier walkthrough](atelier-walkthrough.md#brushes-in-the-hands) shows a whole one.

### Turn a bone from a script

To make a head look at something, or aim an arm, give the bone a rotation after the animation: write its
`aylo.Bone`'s `rotation` (where the bone points, in the model's axes) and `weight` (`0`: the animation alone, `1`:
your rotation alone, in between a mix). The model is drawn with it, and the bones below follow.

```luau
engine.ecs.system("game.LookAhead", {
	phase = "Update",
	side = "client",
	query = { write = { "aylo.Bone" } },
	run = function(ctx)
		for _, bone in ctx.query do
			if bone.name == engine.assetId("head") then
				bone.rotation = engine.math.quat.fromEuler(0, math.rad(30), 0) -- turned 30 degrees to the left
				bone.weight = 1
			end
		end
	end,
})
```

The rotation is in the model's axes, not the world's: for a target in the world, turn its direction by the inverse of
the model's rotation first. The rest of the bone's axes depend on the rig (which way a head bone looks at rest); try
a rotation on your model and keep the one that fits.

### Feet on the ground, eyes on a target: IK and look-at

Two constraints do the usual procedural work for you after the animation, on the entity of an exposed bone:

- `aylo.TwoBoneIK` bends a leg or an arm so that its end reaches a point: a foot on a step or a slope, a hand on a
  handle. Put it on the **end** bone (the foot, the hand); its parent (the knee, the elbow) and grandparent (the hip,
  the shoulder) bend with it. Only the end bone needs to be exposed.
- `aylo.LookAt` turns a bone so that one of its axes points at a point: a head following the player, a turret.

Both take their `target` **in the world**: the plugin brings it into the model's axes, where the character is this
frame. Add the component to the bone entity once, then write its `target` every frame.

```luau
-- Each foot stands on the ground under it, found by a ray.
engine.ecs.system("game.PlantFeet", {
	phase = "Update",
	query = { read = { "aylo.Transform3D" }, with = { "game.Hero" } },
	components = { write = { "aylo.TwoBoneIK" } },
	calls = { "aylo.animation.bone", "aylo.physics.raycast3D" },
	run = function(ctx)
		for hero, transform in ctx.query do
			for _, name in { "foot_l", "foot_r" } do
				local foot = engine.animation.bone(ctx, hero, name)
				local hit = engine.physics.raycast3D(ctx, transform.position + vector.create(0, 1, 0),
					vector.create(0, -1, 0), 2, { ignore = hero })
				if foot and hit then
					local ik = ctx:get(foot, "aylo.TwoBoneIK")
					if ik then
						ik.target = hit.point
					else
						ctx.commands:add(foot, "aylo.TwoBoneIK", { target = hit.point })
					end
				end
			end
		end
	end,
})
```

Cast each ray from above where the animation puts that foot: here from the character's position for short, from
the foot's side in a real game (`engine.math.quat.rotate(transform.rotation, vector.create(0.1, 0, 0))` for a foot 10
cm to the left). The animator lists `exposedBones = { engine.assetId("foot_l"), engine.assetId("foot_r") }`.

The knee bends the way the animation bends it. To choose, set `usePole = true` and a `pole`, a point in the world
the knee (or the elbow) points toward: in front of the character for a knee, behind it for an elbow. The foot keeps
the orientation the animation gives it; to lay it flat on a slope, turn it with its `aylo.Bone` `rotation` (above),
from the ray's `normal`. A target out of reach stretches the leg straight toward it.

```luau
-- The head follows the player, but turns no more than 70 degrees from where the animation points it.
ctx.commands:add(head, "aylo.LookAt", { target = playerPosition, maxAngle = math.rad(70), weight = 0.8 })
```

`axis` is the bone's own axis that should point at the target, `(0, 0, 1)` by default; it depends on the rig, as for
`rotation`: try `(0, 1, 0)` on a Blender rig, whose bones run along their `y`. `weight` blends each constraint with
the animation (`0`: the animation alone), so you can fade a constraint in and out: bring `weight` down to `0` while the
character jumps.

The constraints are not sent over the network: like the bone entities, each side has its own. Run the system that
sets them on the side that draws them, the client (`side = "client"`), or on both when the server needs the bones in
place too (a hitbox on a hand). Several constraints on one animated entity run from the top of the skeleton down; on
one bone, the IK before the look-at.

### Hitboxes: know which bone was hit

A headshot, a hit reaction on the arm that was struck: give the bones their own colliders. Spawn an entity with an
`aylo.BoneHitbox` naming the animated entity and the bone, an `aylo.Transform3D`, and the [3D physics](physics.md#3d-bodies)
components of a moving wall: an `aylo.Collider3D` and an `aylo.RigidBody` of type `"kinematic"`. The plugin puts it on
its bone every frame, after the animation, the root motion and the constraints; the bone does not need to be exposed.

```luau
engine.ecs.system("game.SpawnHitboxes", {
	phase = "Update",
	side = "server",
	query = { read = { "game.Hero" }, without = { "game.HasHitboxes" } },
	run = function(ctx)
		for hero in ctx.query do
			ctx.commands:add(hero, "game.HasHitboxes", {})
			ctx.commands:spawn({
				["aylo.BoneHitbox"] = { animator = hero, bone = engine.assetId("head") },
				["aylo.Transform3D"] = {},
				-- a ball 10 cm up the head bone, on the hitbox layer only
				["aylo.Collider3D"] = { shape = "sphere", radius = 0.12, offset = vector.create(0, 0.1, 0), layer = 4, mask = 0 },
				["aylo.RigidBody"] = { type = "kinematic" },
			})
		end
	end,
})
```

A ray, a shape cast or an overlap that touches it gives the hitbox's entity; its `aylo.BoneHitbox` says whose bone it
is:

```luau
local hit = engine.physics.raycast3D(ctx, muzzle, aim, 100, { mask = 4 })
if hit then
	local hitbox = ctx:get(hit.entity, "aylo.BoneHitbox")
	if hitbox and hitbox.bone == engine.assetId("head") then
		-- a headshot on hitbox.animator
	end
end
```

The system that reads it lists `components = { read = { "aylo.BoneHitbox" } }` and `calls = { "aylo.physics.raycast3D" }`.

- The hitbox is placed at the bone's joint, turned as the bone, at scale `1`: size its collider in metres, whatever
  the rig's scale, and move it along the bone with the collider's `offset` (in the bone's axes).
- Put the hitboxes on a [layer](physics.md#layers) of their own, with `mask = 0`, so they push nothing and only
  the queries that ask for that layer (`mask = 4` above) see them. Give the character's own capsule a mask without
  it, or it would stand on its own hands.
- The physics moves the bodies at the next fixed step: a query sees the hitboxes where the model was drawn the frame
  before, which is where the player saw it.
- The [debug view](physics.md#the-debug-view) draws them as any other collider.
- Despawn the hitboxes with their character: a hitbox whose character is gone stays where it was.

## Fall down: ragdolls

When a character dies, let the physics take its body: it falls on the stairs, over a wall, the way the blow sent it.
Add the ragdoll plugin on both sides; it brings the animation and the [physics](physics.md#3d-bodies) with it:

```luau
-- project.luau
engine.settings.plugins = { "aylo.Mesh", "aylo.Animation", "aylo.Physics", "aylo.Ragdoll" }
```

Then say which bones have a body, in the character's `.animgraph`:

```text
[ragdoll]
body = { bone="hips", tip="chest", radius=0.11, mass=10 }
body = { bone="chest", tip="head", radius=0.13, mass=20, swing=30 }
body = { bone="head", radius=0.1, mass=5, swing=40, twist=40 }
body = { bone="upperarm_l", mass=2, swing=80, twist=30 }
body = { bone="forearm_l", mass=1.5, joint="hinge", min=-130, max=0 }
body = { bone="thigh_l", radius=0.07, mass=7, swing=60 }
body = { bone="calf_l", mass=4, joint="hinge", min=0, max=130 }
# and the same on the right
```

Give the character an `aylo.Ragdoll`, off, and turn it on from the server when it dies:

```luau
engine.ecs.component("game.Health", { fields = { value = "f32" } })

engine.ecs.system("game.Die", {
	phase = "Update",
	side = "server",
	query = { read = { "game.Health", "aylo.Ragdoll" } },
	run = function(ctx)
		for hero, health, ragdoll in ctx.query do
			if health.value <= 0 and not ragdoll.active then
				ctx.commands:patch(hero, "aylo.Ragdoll", {
					active = true,
					velocity = vector.create(0, 2, -4), -- the blow, on top of its own speed
				})
			end
		end
	end,
})
```

To get it up again, set `active` back to `false`: the bones go from where they lie to the animation in `blend` seconds.
Start a clip that begins on the ground in the same frame, and the character stands up from its fall:

```luau
ctx.commands:patch(hero, "aylo.Ragdoll", { active = false, blend = 0.4 })
engine.animation.play(animator, "GetUp", { loop = false }) -- animator: an aylo.Animator the query writes
```

**Describe the bodies.** Each `body` is a capsule from its bone to its `tip` (by default the bone's first child, so
name one for the hips and the chest, which have several), hung from the body of the nearest bone above it in the list.
The first bone from the top, the hips, holds the rest. Ten to fifteen bodies make a person; leave the fingers, the
shoulders and the twist bones out, they follow. The `joint` says what the body may do:

| `joint` | The body may | For | Its keys |
|---|---|---|---|
| `"cone"` (the default) | lean up to `swing` degrees every way, and turn on itself up to `twist` degrees each way | the spine, the neck, a shoulder, a hip | `swing` (`45`), `twist` (`20`) |
| `"hinge"` | turn around one axis of the bone, from `min` to `max` degrees | a knee, an elbow | `min`, `max` (required), `axisX`, `axisY`, `axisZ` (`1`, `0`, `0`) |
| `"fixed"` | nothing | a helmet, a tail's stump | |

Angles count from the model's **rest pose**, the one it has with no clip: in a T-pose the arms are out to the side, so
a shoulder needs a `swing` of 80 or more to let them hang. If a knee bends the wrong way, swap the signs of `min` and
`max`; if it bends sideways, try another axis. The [debug view](physics.md#the-debug-view) shows the capsules and the joints.

**While it is down:**

- The entity's `aylo.Transform3D` follows the hips along the ground, so your camera and your distances still work. Do not
  move the character: skip your movement system while `ragdoll.active`.
- The entity's own `aylo.Collider3D` is taken off, and given back when it gets up: a query `with = { "aylo.Collider3D" }`
  no longer finds the character. The bodies take its `layer` and `mask`.
- Its [hitboxes](#hitboxes-know-which-bone-was-hit), exposed bones and what you attached to them follow the fallen bones.
  The animator goes on underneath: its markers are still sent.
- When it gets up, the entity faces where the hips face.

**Push one body.** On the server, each body is an entity with an `aylo.RagdollPart` that names its character and its
bone, and the usual `aylo.Transform3D`, `aylo.Collider3D`, `aylo.RigidBody` and `aylo.Velocity3D`. They exist from the
frame after `active` was set:

```luau
engine.ecs.system("game.ShootTheHead", {
	phase = "FixedUpdate",
	query = { read = { "aylo.RagdollPart" }, with = { "aylo.Collider3D" } },
	calls = { "aylo.physics.applyImpulse3D" },
	after = { "aylo.Physics.SyncBodies" },
	before = { "aylo.Physics.SyncToPhysics" },
	run = function(ctx)
		for part, body in ctx.query do
			if body.bone == engine.assetId("head") then
				engine.physics.applyImpulse3D(ctx, part, vector.create(0, 0, -1))
			end
		end
	end,
})
```

**On the network**, the server simulates and the clients draw what it sends (about 200 bytes for a person, nothing once
the body is still). Only the server writes `aylo.Ragdoll`. The bodies of one character do not collide with each other, and a
ragdoll moves as a whole: you cannot make one arm fall alone.

## List the clips of a model

```luau
-- scripts/main.luau (both sides)
local hero = engine.assets.animations("characters/hero.glb")

engine.ecs.system("game.ListHeroClips", {
	phase = "Startup",
	side = "server",
	calls = { "aylo.animation.clips" },
	run = function(ctx)
		for _, name in engine.animation.clips(ctx, hero) do
			print("hero can play", name)
		end
	end,
})
```

`engine.assets.animations` asks for the file and gives its id at once; `engine.animation.clips` reads the file the first
time it needs it, and gives the names of its clips in the file's order.

## Files

| Format | Extensions | Notes |
|---|---|---|
| glTF 2.0 | `.glb`, or `.gltf` with its files | A clip is one glTF animation; its name is the animation's. Step, linear and cubic spline keys are kept as they are. |
| FBX | `.fbx` | A clip is one animation stack (a take), named as the file names it (see below). Its keys are sampled. |

Blender names the clip of an FBX file after its armature and its action, with a bar between: `Armature|Walk`.

The same file can hold the model and its clips, or only an armature and its clips: a Mixamo animation exported
"without skin" is fine. Clips of another file move a model's bones by their names, so keep the names of the bones the
same between the files of one character.

!!! warning "One exporter per character"
    A clip of another file moves each bone as that file sets it. Two exporters can give the same rig different
    bone frames. Blender's FBX export turns and scales its armature, and its glTF export does not. So export a
    character and all its animations to the same format, from the same tool: all FBX from Mixamo, or all glTF from
    Blender.

Every model is in metres with Y up, whatever its file says, as for [models](3d.md#models-aylomeshrenderer).

Both renderers draw a skinned model. Vulkan takes any number of bones; raylib moves the first 128 bones of a model,
and the vertices of a bone past them stay where the file put them. A character of a usual rig (Mixamo has about 65
bones) fits in both.

## Reference

### aylo.Animator

| Field | Type | Default | Meaning |
|---|---|---|---|
| `skeleton` | asset | none | The model file whose skeleton moves: the same file as the `aylo.MeshRenderer`'s `mesh` |
| `animations` | asset | none | The file of the clip; none: the `skeleton`'s file |
| `clip` | asset | none | The clip's name (`"Walk"`); none: the rest pose |
| `time` | number | `0` | Seconds into the clip; a looping clip keeps it within the clip's length. In a [blend state](#blend-clips-by-a-parameter), the part of the cycle played, `0` to `1` |
| `speed` | number | `1` | Multiplies the time of the clip, so of the **base layer only**: `2` twice as fast, `0` frozen, below `0` backward. A graph writes it with the `speed` of each state the base layer enters. For every layer at once, use `timeScale` |
| `timeScale` | number | `1` | Multiplies the time of the whole animator, every layer and crossfade included: `0.5` twice as slow, `0` or less frozen (the graph changes no state). See [Slow motion and freezes](#slow-motion-and-freezes) |
| `loop` | boolean | `true` | Whether the clip starts again at its end; `false` stops on its last key |
| `playing` | boolean | `true` | `false`: the time of the base layer stands still; the layers above it go on |
| `fromAnimations`, `fromClip`, `fromTime` | asset, asset, number | none | The clip being faded out, during a crossfade |
| `fromSpeed`, `fromLoop` | number, boolean | `1`, `true` | The `speed` and `loop` that clip was playing with: it keeps them while it fades out, so a clip that is over stays on its last pose |
| `fade`, `fadeDuration` | number | `0` | Seconds since the crossfade started, and how long it lasts; `0`: no crossfade |
| `graph` | asset | none | An `.animgraph` file that picks the clip; none: your scripts do |
| `state` | asset | none | The graph's current state, as `engine.assetId("walk")` |
| `direct` | boolean | `false` | `true`: `play`, `crossfade` or `stop` drive the animator and the graph waits until `resume` |
| `parameterNames`, `parameterValues` | list of assets, list of numbers | empty | The graph's parameters a script set, as `engine.assetId(name)` and its value |
| `fromState` | asset | none | The graph's state being faded out, during a crossfade: a blend state fades out as a blend |
| `layerStates`, `layerTimes` | list of assets, list of numbers | empty | Each [layer](#layers-shoot-while-running) above the base, in the file's order: its current state and the seconds into its clip |
| `layerFromStates`, `layerFromTimes`, `layerFades`, `layerFadeDurations` | lists | empty | Each layer's crossfade under way, as `fromState`, `fromTime`, `fade` and `fadeDuration` for the base layer |
| `layerNames`, `layerWeights` | list of assets, list of numbers | empty | The layers whose weight a script set, as `engine.assetId(name)`, and their weight, `0` to `1` |
| `layerSpeedNames`, `layerSpeeds` | list of assets, list of numbers | empty | The layers whose speed a script set, as `engine.assetId(name)`, and what multiplies the speed of their states |
| `replacedAnimations`, `replacementAnimations` | lists of assets | empty | The files another one [replaces](#change-weapon-the-same-graph-other-clips) in the graph, and the file each one plays instead |
| `replicate` | boolean | `true` | On a server, whether the entity gets an `aylo.AnimatorSync` that the clients' animators follow (and so is replicated). See [Which side](#which-side) |
| `applyRootMotion` | boolean | `true` | Whether the plugin moves the entity's `aylo.Transform3D` by its [root motion](#walk-with-the-feet-root-motion); `false`: your script does, from `aylo.RootMotion` |
| `exposedBones` | list of assets | empty | The bones that get an entity, as `engine.assetId("hand_r")`; in a capsule, `exposedBones = ["hand_r"]`. See [Attach things to bones](#attach-things-to-bones) |

Both sides. You rarely write the `from`, `fade`, `state`, `direct`, `parameter` and `layer` fields:
`engine.animation.crossfade`, `set`, `trigger`, `setLayerWeight`, `setLayerSpeed` and the graph do. `replaceAnimations`
writes `replacedAnimations` and `replacementAnimations`.

### Functions

| Function | Does |
|---|---|
| `engine.animation.play(animator, clip, options?)` | Plays `clip` (its name) from its start. `options`: `animations` (the clip's file), `loop`, `speed`, `fade` (seconds of crossfade, `0` by default). A clip already playing goes on |
| `engine.animation.crossfade(animator, clip, duration, options?)` | As `play`, blending from what played over `duration` seconds. `options`: `animations`, `loop`, `speed`. A crossfade under way is cut short: the new one starts from the clip that was playing |
| `engine.animation.stop(animator)` | Stops the base layer in its pose (`playing = false`); its graph waits. The layers above it go on: to freeze the whole character, set `timeScale` to `0` |
| `engine.animation.resume(animator)` | Plays on from where it stopped (`playing = true`), and hands the animator back to its graph if it has one |
| `engine.animation.set(animator, name, value)` | Sets the graph parameter `name` to `value`, a number or a boolean (stored as `1` or `0`) |
| `engine.animation.trigger(animator, name)` | Sets the trigger `name`, until a transition testing it passes |
| `engine.animation.get(animator, name)` | The value a script gave the parameter `name` (a number), or `nil` |
| `engine.animation.setLayerWeight(animator, layer, weight)` | Sets the weight of the layer named `layer`, from `0` to `1` |
| `engine.animation.layerWeight(animator, layer)` | The weight a script gave the layer `layer`, or `nil` (the file's `weight` applies) |
| `engine.animation.setLayerSpeed(animator, layer, speed)` | Multiplies the speed of the states of the layer named `layer` (`"base"` for the first one): `0.5` twice as slow, `0` stopped, below `0` backward |
| `engine.animation.layerSpeed(animator, layer)` | What multiplies the speed of the layer `layer`: the number a script gave, or `1` |
| `engine.animation.replaceAnimations(animator, from, to)` | Every state and motion of the graph that plays a clip of the file `from` plays the clip of that name of the file `to`, in every layer. `from` and `to` are ids, from `engine.assets.animations`; with `to` `nil`, the clips of `from` again |

`animator` is an `aylo.Animator` from a query that writes it, or the table you give to `spawn`. These functions only
write its fields: they need no `calls`.

### aylo.Bone

On the entity of each exposed bone, child of the animated entity. Both sides, made by each side: it is not sent over
the network.

| Field | Type | Default | Meaning |
|---|---|---|---|
| `animator` | entity | | The animated entity, the bone entity's parent |
| `name` | asset | | The bone's name, as `engine.assetId("hand_r")` |
| `rotation` | quaternion `{ x, y, z, w }` | the identity | Where a script turns the bone, in the model's axes |
| `weight` | number | `0` | How much of `rotation` replaces the animation: `0` none, `1` all |

### aylo.TwoBoneIK

On the entity of the end bone of a chain of three (a foot, a hand). Both sides, not sent over the network.

| Field | Type | Default | Meaning |
|---|---|---|---|
| `target` | vector | `(0, 0, 0)` | Where the end bone goes, in the world |
| `pole` | vector | `(0, 0, 0)` | With `usePole`, a point in the world the middle bone (the knee) points toward |
| `usePole` | boolean | `false` | Whether `pole` chooses the bend; `false`: the animation's bend |
| `weight` | number | `1` | `0`: the animation alone; `1`: the constraint alone |

### aylo.LookAt

On the entity of an exposed bone. Both sides, not sent over the network.

| Field | Type | Default | Meaning |
|---|---|---|---|
| `target` | vector | `(0, 0, 0)` | The point to look at, in the world |
| `axis` | vector | `(0, 0, 1)` | The bone's own axis that points at it |
| `maxAngle` | number | `math.pi` | Radians the bone may turn from where the animation points it |
| `weight` | number | `1` | `0`: the animation alone; `1`: the constraint alone |

### aylo.BoneHitbox

On an entity of its own (not a child), with an `aylo.Transform3D` the plugin writes every frame. Both sides.

| Field | Type | Default | Meaning |
|---|---|---|---|
| `animator` | entity | | The animated entity whose bone it follows |
| `bone` | asset | | The bone's name, as `engine.assetId("head")` |

A bone the skeleton lacks, or an animated entity with no pose yet, leaves the hitbox where it is.

### aylo.Ragdoll

With the `aylo.Ragdoll` plugin, on an entity with an `aylo.Animator` whose graph has a `[ragdoll]` section. Both sides,
replicated: written by the server only.

| Field | Type | Default | Meaning |
|---|---|---|---|
| `active` | boolean | `false` | Whether the physics moves the bones; the animation does otherwise |
| `blend` | number | `0.3` | Seconds from the fallen pose back to the animation, once `active` is `false` again; `0`: at once |
| `velocity` | vector | `(0, 0, 0)` | Metres per second added to every body when it starts, on top of the entity's own speed |

Removing the component ends the ragdoll at once, without a blend.

### aylo.RagdollPart

On the entity of each body of an active ragdoll. Server only, spawned and despawned by the plugin.

| Field | Type | Meaning |
|---|---|---|
| `animator` | entity | The character |
| `bone` | asset | The bone it moves, as `engine.assetId("head")` |

### aylo.RagdollPose

Written by the server, replicated to the clients, never written by a script.

| Field | Type | Meaning |
|---|---|---|
| `position` | vector | Where the hips' bone is, in the world |
| `rotations` | list of quaternions | How each bone of the `[ragdoll]` section is turned in the world, in its order; empty when there is no ragdoll |

### aylo.RootMotion

| Field | Type | Default | Meaning |
|---|---|---|---|
| `translation` | vector | `(0, 0, 0)` | How far the clip's root moved on the ground during the last frame, in the entity's own axes (`y` is always `0`) |
| `yaw` | number | `0` | How much it turned around the up axis during the last frame, in radians, counterclockwise seen from above |

Given by the plugin to an animator whose state has `rootMotion=true`, on both sides, and written each frame: zero when
the state has none. Not replicated: the entity's transform is.

### aylo.AnimatorSync

Written by the server, replicated to the clients, never written by a script. Read it to know what the server plays.

| Field | Type | Meaning |
|---|---|---|
| `animations`, `clip`, `speed`, `loop`, `playing`, `direct` | as in `aylo.Animator` | The base layer's clip and how it plays |
| `states` | list of assets | The base layer's state, then each other layer's |
| `times` | list of numbers | The time of each, when the server wrote it (once a second, or when a state changes) |
| `fades` | list of numbers | The crossfade each had left then, in seconds |
| `parameterNames`, `parameterValues`, `layerNames`, `layerWeights`, `layerSpeedNames`, `layerSpeeds`, `replacedAnimations`, `replacementAnimations` | lists | As in `aylo.Animator` |
| `timeScale` | number | As in `aylo.Animator` |

### aylo.AnimationMarker

| Field | Type | Meaning |
|---|---|---|
| `entity` | entity | The entity whose animator passed the marker |
| `clip` | asset | The clip's name, as `engine.assetId("Walk")` |
| `name` | string | The marker's name |
| `phase` | string | `"instant"` for a marker; `"begin"` or `"end"` for an interval entered or left |

Sent in the PostUpdate that passed it, on the side the marker names (`server`, `client` or `both`); in a single-player
game, which runs both sides, every marker once. See [Footsteps and hit windows](#footsteps-and-hit-windows-markers).

### aylo.AnimatorFinished

| Field | Type | Meaning |
|---|---|---|
| `entity` | entity | The entity whose animator played the clip |
| `clip` | asset | The clip's name, as `engine.assetId("Attack")` |

Sent once, on each side that plays the clip, when a clip with `loop = false` reaches its end. The sprite animator has
its own event, `aylo.AnimationFinished`.

### Files and calls

| Form or function | Returns | Notes |
|---|---|---|
| `engine.assets.animations(path)` | animations id | a `.gltf`, `.glb` or `.fbx` file under `assets/`; the same id as `engine.assetId(path)`. Both sides |
| `engine.animation.clips(ctx, animations)` | `{ string }` | the names of the clips of the file, in its order; an empty list for a file with none. `ctx` is a system's, or a Behaviour's `self` |
| `engine.assets.animgraph(path)` | graph id | a `.animgraph` file under `assets/`; the same id as `engine.assetId(path)`. Both sides |
| `engine.animation.bone(ctx, entity, name)` | entity or `nil` | the entity of the exposed bone `name` of `entity`'s animator; `nil` while it has none. Needs `calls = { "aylo.animation.bone" }` |

| Call | Arguments | Result |
|---|---|---|
| `aylo.animation.load` | `path` | `animations`, the file's id; prefer the `engine.assets.animations` form |
| `aylo.animation.loadGraph` | `path` | `graph`, the file's id; prefer the `engine.assets.animgraph` form |
| `aylo.animation.clips` | `animations` | `names`, the clip names, and `error`, why the file could not be read (`""` when it was) |
| `aylo.animation.bone` | `entity`, `name` | `bone`, the bone's entity, and `found`, whether it has one; prefer `engine.animation.bone` |

### The .animgraph file

The file is text, in the style of [capsule files](capsule-format.md): sections in brackets with `key=value` pairs,
strings in double quotes, `#` for comments. The sections may come in any order, except `[animgraph]`, which comes
first when you write it, and `[layer]`, whose place says which states are its own. The first `[state]` is where an
animator starts.

`[animgraph]`, optional:

| Key | Value | Default | Meaning |
|---|---|---|---|
| `format` | number | `1` | The version of the format; this engine reads `1` |
| `fade` | seconds | `0.2` | The crossfade of a transition that gives none, and of `resume` |
| `root` | string | the first bone a clip moves | The bone whose motion moves the entity, in the states with `rootMotion=true` |
| `editorX`, `editorY` | number | none | Where the editor's [Animator panel](editor.md#animator) draws the **Any state** of the base layer. The game ignores them |

`[parameter]`:

| Key | Value | Default | Meaning |
|---|---|---|---|
| `name` | string | required | Its name, once in the file |
| `type` | `float`, `int`, `bool` or `trigger` | required | What it holds |
| `default` | number, or `true`/`false` | `0`, `false` | Its value until a script sets it; a trigger has none |

`[state]`:

| Key | Value | Default | Meaning |
|---|---|---|---|
| `name` | string | required | Its name, once in the file |
| `clip` | string | none | The clip it plays; none: the rest pose. Not with `x` |
| `animations` | string | the `skeleton`'s file | The file of the clip, under `assets/` (as `"characters/jump.fbx"`). Not with `x` |
| `speed` | number | `1` | The animator's `speed` in this state; in a [layer](#layers-shoot-while-running) above the base, how fast its clip plays |
| `loop` | `true`/`false` | `true` | Whether the clip (a blend's cycle) loops |
| `x` | string | none | A `float` or `int` parameter: the state blends its `motion` lines by it |
| `y` | string | none | With `x`, a second parameter: the motions are points on a plane |
| `rootMotion` | `true`/`false` | `false` | The clip's root motion moves the entity instead of the model (see [root motion](#walk-with-the-feet-root-motion)). Only in the base layer |
| `editorX`, `editorY` | number | none | Where the editor's [Animator panel](editor.md#animator) draws the state. The game ignores them |

The `motion` lines of a blend state, at least one:

| Key | Value | Default | Meaning |
|---|---|---|---|
| `clip` | string | required | The clip's name |
| `animations` | string | the `skeleton`'s file | The file of the clip, under `assets/` |
| `x` | number | required | Where the clip plays alone, on the `x` parameter |
| `y` | number | required with a `y` parameter, refused without | Where it plays alone, on the `y` parameter |

`[layer]`, followed by its `mask = { ... }` lines; the states after it, up to the next `[layer]`, are its own, and it
has at least one:

| Key | Value | Default | Meaning |
|---|---|---|---|
| `name` | string | required | Its name, once in the file; `base` is the name of the states before the first `[layer]` |
| `mode` | `override` or `additive` | `override` | Replace the pose below on its bones, or add what its clips do on top of their first key |
| `weight` | `0` to `1` | `1` | Its weight until a script sets one |
| `editorX`, `editorY` | number | none | Where the editor's [Animator panel](editor.md#animator) draws the layer's **Any state**. The game ignores them |

| Mask line | Meaning |
|---|---|
| `mask = { subtree="Spine" }` | The bone `Spine` and every bone under it |
| `mask = { bone="Head" }` | The bone `Head` alone |

A layer with no `mask` line moves every bone. A name the skeleton does not have masks nothing.

`[clip]`, the markers of one clip, followed by its `marker = { ... }` and `interval = { ... }` lines:

| Key | Value | Default | Meaning |
|---|---|---|---|
| `name` | string | required | The clip's name |
| `animations` | string | any file | The clip's file, under `assets/`; without it, the clip of that name in any file |

| Line | Keys | Meaning |
|---|---|---|
| `marker` | `name`, `at` (`0` to `1`), `side` | An instant of the clip |
| `interval` | `name`, `from` and `to` (`0` to `1`, `to` above `from`), `side` | A window of the clip |

`side` is `"server"`, `"client"` or `"both"` (the default).

`[ragdoll]`, once at most, with no key, followed by its `body = { ... }` lines, at least one (see
[ragdolls](#fall-down-ragdolls)):

| Key | Value | Default | Meaning |
|---|---|---|---|
| `bone` | string | required | The bone the body moves, once in the section |
| `tip` | string | the bone's first child | The bone its capsule reaches |
| `radius` | number above `0` | `0.06` | The capsule's radius, in metres; scaled with the entity |
| `mass` | number above `0` | `3` | In kilograms |
| `joint` | `"cone"`, `"hinge"` or `"fixed"` | `"cone"` | How it hangs from the body above it; not used by the topmost one |
| `swing`, `twist` | degrees, `0` to `180` | `45`, `20` | With `"cone"` only |
| `min`, `max` | degrees, `-180` to `0` and `0` to `180` | required | With `"hinge"` only |
| `axisX`, `axisY`, `axisZ` | numbers, not all `0` | `1`, `0`, `0` | With `"hinge"` only: the axis it turns around, in the bone's own axes; when you give one, those you leave out are `0` |

`[transition]`, followed by its `when = { ... }` lines (see [Transitions](#transitions)):

| Key | Value | Default | Meaning |
|---|---|---|---|
| `from` | string | required | The state it leaves, or `"*"` for any state of `to`'s layer but `to` |
| `to` | string | required | The state it enters |
| `fade` | seconds | the graph's `fade` | The crossfade into `to` |
| `exit` | `0` to `1` | none | The part of the clip played before it may pass |

A transition needs a `when` or an `exit`.

## Errors

| Message | Cause |
|---|---|
| `engine.assets.animations: expected the file's path first` | The form got something that is not a non-empty string. |
| `engine.animation.clips: expected the system's ctx (or a Behaviour's self) first` | Called without a `ctx`, at the top of a script for instance: call it from a system. |
| `engine.animation.clips: expected the animations second: their id, from engine.assets.animations` | The second argument is not an asset id. |
| `engine.animation.clips: Animations 'characters/hero.glb': ...` | The file could not be read: missing, not a model, or broken. The rest of the message says why. |
| `engine.animation.clips: no such animations: ask for them with engine.assets.animations` | The id was never asked for with the form. |
| `engine.animation.play: expected an aylo.Animator first, from a query that writes it` | The first argument is not a component or a table. |
| `engine.animation.play: expected the clip's name second` | The clip is not a name (a string) or an asset id. |
| `engine.animation.play: unexpected 'louder', expected 'animations', 'loop', 'speed', 'fade'` | An option the function does not know. |
| `engine.animation.crossfade: expected the fade's duration third: seconds, 0 or more` | The duration is missing or negative. |
| `engine.assets.animgraph: expected the file's path first` | The form got something that is not a non-empty string. |
| `engine.animation.set: expected the parameter's name second` | The name is not a non-empty string. |
| `engine.animation.set: expected the value third: a number or a boolean` | The value is missing, or a string. |
| `engine.animation.setLayerWeight: expected the layer's name second` | The name is not a non-empty string. |
| `engine.animation.setLayerWeight: expected the weight third: a number from 0 to 1` | The weight is missing, or out of `0` to `1`. |
| `engine.animation.setLayerSpeed: expected the layer's name second` | The name is not a non-empty string. |
| `engine.animation.setLayerSpeed: expected the speed third: a number` | The speed is missing, infinite or not a number (`0 / 0`). |
| `engine.animation.replaceAnimations: expected the file to replace second: its id, from engine.assets.animations` | The file the graph names is missing, or is a path: give its id. |
| `engine.animation.replaceAnimations: expected the file that replaces it third: its id, from engine.assets.animations, or nil for none` | The other file is a path: give its id. |
| `engine.animation.bone: expected the animated entity second` | The second argument is not an entity. |
| `engine.animation.bone: expected the bone's name third` | The name is not a non-empty string. |

The plugin writes these on the error output, once per animator and clip, and leaves the bones at rest:

- `[Animation] An animator plays a clip '<path>' does not have`: a misspelled clip, or one of another file (give
  `animations`).
- `[Animation] The clip '<name>' of '<path>' moves bones the skeleton lacks: <bones>`: the clip was made for another
  rig, or its bones are named differently. The bones it knows still move.
- `[Animation] The root '<name>' of '<path>' is not a bone of the skeleton: no root motion`: the graph's `root` names
  a bone the model lacks; its states move nothing.
- `[Animation] An animator exposes a bone its skeleton does not have`: a name of `exposedBones` the model lacks; that
  bone gets no entity, and `engine.animation.bone` gives `nil` for it.

The ragdoll plugin writes these, once per character:

- `[Ragdoll] <path>: a ragdoll needs a [ragdoll] section naming its bones`: `active` was set on a character whose graph
  has none (or none of whose bones exist); it stays animated.
- `[Ragdoll] <path>: the skeleton has no bone '<name>' for a ragdoll's body`: a misspelled `bone`; that body is left out.
  `the tip of the ragdoll's body` says the same of a `tip`, and the bone's first child is used.

The plugin also writes `[Animation] Animations '<path>': ...` on the error output when it reads a file it cannot use,
at the frame after you ask for it, even if no script lists its clips.

A graph file with a mistake is written on the error output as `[Animation] Animation graph '<path>': <path>:<line>:<column>:
<what>`, and the animators that use it play no graph. Some of the mistakes:

| Message | Cause |
|---|---|
| `unknown section 'stat', expected animgraph, parameter, state, layer, transition, clip or ragdoll` | A misspelled section. |
| `unknown 'colour' of a state, expected 'name', 'clip', 'animations', 'speed', 'loop', 'x', 'y', 'rootMotion', 'editorX', 'editorY'` | A key the section does not take. |
| `'clip' must be a string, in quotes` | `clip=Idle` instead of `clip="Idle"`. |
| `only a state of the base layer moves the entity (rootMotion)` | `rootMotion=true` on a state after a `[layer]`. |
| `unknown state 'run'` | A transition names a state the file does not declare. |
| `unknown parameter 'sped'` | A `when` names a parameter the file does not declare. |
| `the bool 'grounded' is tested with equals or differs` | `above`, `below`, `atLeast` or `atMost` on a bool. |
| `the trigger 'attack' takes no comparison: it is set or not` | A trigger tested with `equals` or another comparison. |
| `a condition on 'speed' takes one of 'above', 'below', 'atLeast', 'atMost', 'equals', 'differs'` | A `when` on a number with no comparison, or two. |
| `a transition needs a 'when' or an 'exit', or it would pass at once` | A transition with neither. |
| `'exit' is a part of the clip, from 0 to 1` | An `exit` below 0 or above 1. |
| `a trigger has no default: it starts unset` | A `default` on a trigger. |
| `an animation graph needs a [state]` | A file with no state. |
| `the blend state 'move' needs 'motion' lines, its clips` | A state with `x` and no `motion` line. |
| `a blend state takes its clips from its 'motion' lines, not 'clip'` | A state with both `x` and `clip` (or `animations`). |
| `a blend follows a float or int parameter, and 'jump' is not one` | `x` or `y` names a bool or a trigger. |
| `only a blend state (with an 'x' parameter) has 'motion' lines` | `motion` lines under a state with no `x`. |
| `a motion of a state with only 'x' takes no y: give the state a 'y' parameter` | A `y` on a motion of a 1D blend. |
| `a motion of a state with 'x' and 'y' needs a y` | A motion of a 2D blend without its `y`. |
| `two motions of a state are at the same place` | Two `motion` lines with the same `x` (and `y`). |
| `'at' is a part of the clip, from 0 to 1` | A marker outside its clip. |
| `'marker' needs 'at', a part of the clip from 0 to 1` | A marker with no `at` (an interval with no `from` or `to`). |
| `an interval ends after it begins: 'to' is above 'from'` | An interval backward or empty. |
| `'side' is "server", "client" or "both"` | Another side. |
| `the clip 'Walk' already has a [clip] section` | Two sections for one clip of one file. |
| `a ragdoll needs a body, as body = { bone="hips" }` | A `[ragdoll]` section with no `body` line. |
| `a graph has one [ragdoll] section` | Two of them. |
| `the bone 'hips' already has a body` | Two `body` lines for one bone. |
| `'joint' is "cone", "hinge" or "fixed"` | Another joint. |
| `'swing' is for a body whose joint is "cone"` | A key of another joint: `swing` or `twist` on a hinge, `min`, `max` or an axis on a cone. |
| `a hinge needs 'min' and 'max', its limits in degrees` | A hinge without one of them. |
| `'min' is an angle in degrees, from -180 to 0` | A limit on the wrong side of the rest pose, or too far. |
| `'radius' is above 0` | A `radius` or a `mass` of `0` or less. |
| `the base layer needs a [state] before the first [layer]` | A `[layer]` before any state. |
| `the layer 'upper' needs a [state] before the next [layer]` | A layer with no state of its own. |
| `a transition goes between two states of the same layer` | `from` and `to` in different layers. |
| `'mode' must be override or additive` | Another mode. |
| `a mask takes one 'subtree' or one 'bone', a bone's name` | A `mask` line with both, neither, or an empty name. |

While hot reload is on, a mistake in a saved file is reported the same way, and the last graph that worked is kept.

## See also

- [2D and 3D](3d.md), for the models themselves.
- [Physics](physics.md#3d-bodies), for the bodies of the hitboxes and ragdolls.
- [Editor](editor.md#animation), to play a model's clips in the Animation panel.
- [Capsules](capsules.md), to spawn an animated model on every side.
- [Hot reload](hot-reload.md), to edit graphs while the game runs.
- [Systems](systems.md), for `write` queries and reading events.
- [Setup forms](setup-forms.md) and [Engine calls](engine-calls.md).
