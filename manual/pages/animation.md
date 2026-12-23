# Animation

The animation plugin reads the skeletons and the animation clips of your 3D models: the bones a character is rigged
with, and the moves (walk, run, attack) made for it in Blender, Maya or Mixamo. It runs on the server and on the
clients, and needs no window: the server reads the same files, as it is the one that will move the characters. Add it
in `project.luau`:

```luau
-- project.luau
engine.settings.plugins = { "aylo.Mesh", "aylo.Animation" }
```

!!! note "What is there today"
    You can play a clip on a model, crossfade to another, slow it down, stop it, and hear when it ends. The state
    machines of `.animgraph` files, blend trees, layers, and the bones a script can follow come next, on this page.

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

The plugin computes the pose on the server and on the clients, from the same values, so both get the same pose. The
`aylo.Animator` is not replicated yet: add it on each side that needs it, as above, or in a [capsule](capsules.md)
(`aylo.Animator = { skeleton = "characters/hero.glb", clip = "Idle" }`), which every side spawns. The server picking
what plays for every client comes with the replication of the animator.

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
| `time` | number | `0` | Seconds into the clip; a looping clip keeps it within the clip's length |
| `speed` | number | `1` | Multiplies the time: `2` twice as fast, `0` frozen, below `0` backward |
| `loop` | boolean | `true` | Whether the clip starts again at its end; `false` stops on its last key |
| `playing` | boolean | `true` | `false`: the time stands still and the pose stays |
| `fromAnimations`, `fromClip`, `fromTime` | asset, asset, number | none | The clip being faded out, during a crossfade |
| `fade`, `fadeDuration` | number | `0` | Seconds since the crossfade started, and how long it lasts; `0`: no crossfade |

Both sides. You rarely write the `from` and `fade` fields: `engine.animation.crossfade` does.

### Functions

| Function | Does |
|---|---|
| `engine.animation.play(animator, clip, options?)` | Plays `clip` (its name) from its start. `options`: `animations` (the clip's file), `loop`, `speed`, `fade` (seconds of crossfade, `0` by default). A clip already playing goes on |
| `engine.animation.crossfade(animator, clip, duration, options?)` | As `play`, blending from what played over `duration` seconds. `options`: `animations`, `loop`, `speed`. A crossfade under way is cut short: the new one starts from the clip that was playing |
| `engine.animation.stop(animator)` | Freezes the animator in its pose (`playing = false`) |
| `engine.animation.resume(animator)` | Plays on from where it stopped (`playing = true`) |

`animator` is an `aylo.Animator` from a query that writes it, or the table you give to `spawn`. These functions only
write its fields: they need no `calls`.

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

| Call | Arguments | Result |
|---|---|---|
| `aylo.animation.load` | `path` | `animations`, the file's id; prefer the `engine.assets.animations` form |
| `aylo.animation.clips` | `animations` | `names`, the clip names, and `error`, why the file could not be read (`""` when it was) |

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

The plugin writes these on the error output, once per animator and clip, and leaves the bones at rest:

- `[Animation] An animator plays a clip '<path>' does not have`: a misspelled clip, or one of another file (give
  `animations`).
- `[Animation] The clip '<name>' of '<path>' moves bones the skeleton lacks: <bones>`: the clip was made for another
  rig, or its bones are named differently. The bones it knows still move.

The plugin also writes `[Animation] Animations '<path>': ...` on the error output when it reads a file it cannot use,
at the frame after you ask for it, even if no script lists its clips.

## See also

- [2D and 3D](3d.md), for the models themselves.
- [Capsules](capsules.md), to spawn an animated model on every side.
- [Systems](systems.md), for `write` queries and reading events.
- [Setup forms](setup-forms.md) and [Engine calls](engine-calls.md).
