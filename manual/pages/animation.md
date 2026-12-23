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
    This first part reads the files and tells you the names of their clips. Playing a clip on a model, the state
    machines of `.animgraph` files, blending and the bones a script can follow come next, on this page.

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

The plugin also writes `[Animation] Animations '<path>': ...` on the error output when it reads a file it cannot use,
at the frame after you ask for it, even if no script lists its clips.

## See also

- [2D and 3D](3d.md), for the models themselves.
- [Setup forms](setup-forms.md) and [Engine calls](engine-calls.md).
