# Skeletal animation: design and plan

Goal: **a 3D character from a glTF or FBX file plays, blends and chains its animations, driven by a state machine a
game edits in the editor and feeds from Luau, the same on the server and on every client.** Milestone `0.2.0-alpha`,
except the ragdoll (`0.3.0-alpha`, it needed the physics joints).

Based on the code of 2026-12-23. A model is read by `aylo.Mesh` (`src/aylo/plugins/mesh/detail/`: cgltf for glTF,
ufbx for FBX and OBJ), flattened into one `contract::renderer::StaticMeshDesc`, and drawn by `aylo.MeshRenderer` on
one entity, client side only; the manual says "no skins or animations". The 2D `aylo.SpriteAnimator` is the model to
follow: plain reflected values, replicated, each process advancing the time itself. The snippets below are a direction,
not a specification.

## Decisions

The answers of the design review of 2026-12-23.

| # | Decision | Why |
|---|---|---|
| A1 | **Hybrid skeleton.** The pose of every bone lives in a component of the animated entity (arrays of local transforms), not in entities. A bone the game names in `exposedBones` also gets an entity, child of the model, that follows it. | A character has 30 to 100 bones: one entity each costs iteration and replication for nothing. The few bones a game touches (a hand that holds a sword, a head that looks, a hitbox) are entities, with everything an entity gets (Transform3D, colliders, scripts). |
| A2 | **glTF and FBX** give skeletons, skins and clips from the first version. OBJ has neither. | Both readers exist; FBX is what Mixamo and the asset stores ship. |
| A3 | **The server evaluates the skeleton.** Skeletons and clips load on both sides without a GPU; the pose code knows no renderer. | Bone hitboxes, root motion and animation events that deal damage are gameplay: the authoritative side computes them. |
| A4 | **One owner for the model files.** The glTF/FBX/OBJ readers move out of `aylo.Mesh` into a library both sides load (no GPU), the only module that links cgltf and ufbx. `aylo.Mesh` (client) and `aylo.Animation` (both sides) depend on it. | Rule 7 of `AGENTS.md` (a third-party library stays private to one module), and the server must read skeletons while `aylo.Mesh` is client only. |
| A5 | **Skinning in the vertex shader**, with up to 4 joints per vertex and a joint matrix buffer per drawn instance, in every pass that draws meshes (main, shadows, `#pragma mesh` materials). **raylib skins too**, with a skinning shader of its own (128 joints per draw: `docs/3d/rendering.md`). | The simplest path that covers every pass; both renderers stay equal. A compute pre-skin can come later if profiling asks for it. |
| A6 | **A state machine as data, and a direct API.** A game describes states, transitions and blends in a `.animgraph` file and feeds it parameters from scripts; `engine.animation.play()` / `crossfade()` bypass the graph for simple or scripted cases (cutscenes), until `resume()`. | A graph keeps the logic out of the scripts and visible in the editor; a one-line `play` stays possible. |
| A7 | **`.animgraph` is a text asset** in `assets/`, read by both sides, hot-reloaded, edited by the editor or by hand. Format in the style of the capsule files (`docs/CapsuleFormat.md`). | Versionable, diffable, one source of truth for the editor and the runtime. |
| A8 | **Blends of the first version:** crossfade between states (duration, curve), 1D blend trees, 2D blend spaces, layers with bone masks, override and additive. | What a third-person character needs (locomotion by speed, strafing, shooting while running). |
| A9 | **Root motion**, per state, applied **by the server** to the `Transform3D`, or through `moveAndSlide` / the body when the entity has one. Clients predict it like any other movement. | Attacks, dodges and climbing need the animation to move the character. |
| A10 | **Exposed bones are read, written and constrained.** An exposed bone follows the animation; a script may write its rotation after the animation (a head looking at a target); two built-in constraints, **look-at** and **two-bone IK** (a foot on the ground, a hand on a handle), run after the graph. | The usual procedural needs, without each game writing IK in Luau. |
| A11 | **Animation events** are markers of a clip in the `.animgraph` (an instant, or a named interval), sent as an ECS event readable from Luau, on both sides; each marker says its side (`server`, `client`, `both`). | Footsteps (client: sound), hit windows (server: damage); placed in the editor on the clip's timeline. |
| A12 | **Replication: parameters, and per layer the current state, the transition under way and the time.** Clients run the same graph locally, smooth between snapshots, and snap to the received state when they diverge. No bone pose on the network. | A handful of bytes per character; a missed trigger cannot leave a client in another state. |
| A13 | **Clips from any file, matched by bone name.** A `.animgraph` names clips from other files (one FBX per Mixamo animation); a clip drives the bones of the same name, a bone it does not know keeps the bind pose and is reported once. No retargeting between different skeletons. | The Mixamo workflow, at the cost of a name lookup at load. Retargeting is a project of its own. |
| A14 | **Bone hitboxes and ragdoll.** An exposed bone may carry a kinematic collider that follows it on the server; a hit reports the bone's entity. A ragdoll turns the bones a graph's `[ragdoll]` section names into bodies linked by joints, in a plugin of its own, `aylo.Ragdoll`. | Headshots and hit reactions; ragdoll on death. |
| A15 | **The editor:** a preview viewport (its own camera, a model swapped by dropping a model or a capsule on it), clip preview (play, pause, scrub, speed), a node graph editor for the `.animgraph`, transition preview, the events timeline, a debug view while playing. The graph widget is **written for the editor on `ImDrawList`**, no node editor library. | What Unity's Animator and Godot's AnimationTree give. A state machine has no typed pins: a small widget of our own is simpler than adapting a pin-based library to ImGui 1.92 docking. |

## What a script sees (target)

```luau
-- scripts/main.luau (both sides)
local hero = engine.assets.animgraph("characters/hero.animgraph")

engine.ecs.system("game.SpawnHero", {
	phase = "Startup",
	side = "server",
	run = function(ctx)
		ctx.commands:spawn({
			["aylo.Transform3D"] = {},
			["aylo.MeshRenderer"] = { mesh = engine.assets.mesh("characters/hero.glb") },
			["aylo.Animator"] = { graph = hero, exposedBones = { "hand_r", "head" } },
		})
	end,
})

engine.ecs.system("game.FeedHero", {
	phase = "Update",
	side = "server",
	query = { read = { "game.Hero", "aylo.Velocity3D" }, write = { "aylo.Animator" } },
	run = function(ctx)
		for entity, hero, velocity, animator in ctx.query do
			engine.animation.set(animator, "speed", vector.magnitude(velocity.linear))
			if hero.justAttacked then engine.animation.trigger(animator, "attack") end
		end
	end,
})

engine.ecs.on("aylo.AnimationMarker", function(ctx, event)
	if event.name == "hit" and event.phase == "begin" then -- the interval "hit" of the attack clip opens
		-- deal damage with the sword's collider
	end
end)
```

The graph's format is in [format.md](format.md) (ANIM-07); blend trees (ANIM-08), layers (ANIM-09), markers
(ANIM-11) and root motion (ANIM-12) extend it.

```text
# assets/characters/hero.animgraph
[parameter name="speed" type=float]
[parameter name="attack" type=trigger]

[state name="idle" clip="Idle"]
[state name="run" clip="Run"]
[state name="attack" clip="Slash" animations="characters/attack.fbx" loop=false]

[transition from="idle" to="run" fade=0.2]
when = { parameter="speed", above=0.1 }
[transition from="*" to="attack" fade=0.1]
when = { parameter="attack" }
[transition from="attack" to="idle" exit=1 fade=0.2]
```

## Modules

| Where | What |
|---|---|
| `src/aylo/model/` (new, the `model` library, no ECS, both sides) | The model readers moved from `aylo.Mesh` (A4): geometry, materials, and now skeletons, skins and clips (`Skeleton.hpp`, `Clip.hpp`, `loadAnimations`). Owns cgltf, ufbx, mikktspace. |
| `src/aylo/plugins/animation/` (new, `aylo.Animation`, both sides) | Skeleton and clip assets, the pose (sampling, blending, local to model space), `aylo.Animator`, the `.animgraph` reader and state machine, layers and masks, events, root motion, exposed bones, IK, the engine calls `engine.animation.*` and the setup form `engine.assets.animgraph`. No renderer. |
| `src/aylo/plugins/mesh/` | Skinned models: the joint matrices of an animated entity's pose go with its draw. |
| `src/aylo/contract/renderer/` | `StaticMeshVertex` gains joints and weights (or a skinned vertex stream), the draw gains its joint matrices. |
| `src/aylo/render/vulkan/`, `src/aylo/backend/raylib/` | Skinning in the vertex shaders of every mesh pass. |
| `src/aylo/plugins/physics/` | The bodies of the hitboxes and of the ragdolls, and the joints. |
| `src/aylo/plugins/ragdoll/` (new, `aylo.Ragdoll`, both sides) | The ragdoll: between the animation and the physics, which do not know each other. |
| `src/aylo/editor/` | The preview viewport, the node graph widget (`gui/`), the Animator panel, the events timeline, the debug view. |

## Tasks

Each task is one pull request. The epic is #227.

| Id | Task | Blocked by |
|---|---|---|
| ANIM-01 (#233) | The model readers leave `aylo.Mesh` for `plugin-model`, loadable on both sides; no change of behaviour | |
| ANIM-02 (#234) | Skeletons and clips read from glTF and FBX: joint hierarchy, bind pose, inverse bind matrices, skin weights, TRS channels (step, linear, cubic); `aylo.Animation` plugin and its assets | ANIM-01 |
| ANIM-03 (#235) | Pose evaluation on the CPU: sample a clip, blend poses, local to model space; clips of another file matched by bone name (A13); a benchmark of 100 characters | ANIM-02 |
| ANIM-04 (#236) | Skinned meshes in the renderer contract and in Vulkan: joints and weights per vertex, joint matrices per draw, every mesh pass and `#pragma mesh` materials | ANIM-02 |
| ANIM-05 (#237) | raylib draws skinned meshes | ANIM-04 |
| ANIM-06 (#238) | `aylo.Animator` and the direct API: `play`, `crossfade`, speed, loop, `AnimationFinished`; the model draws its pose; the server evaluates; manual page `animation.md` | ANIM-03, ANIM-04 |
| ANIM-07 (#239) | The `.animgraph` format and the state machine: parameters (float, int, bool, trigger), states, transitions (conditions, exit time, fade), `engine.assets.animgraph`, `engine.animation.set/trigger`, hot reload | ANIM-06 |
| ANIM-08 (#240) | Blend trees 1D and blend spaces 2D as states of the graph | ANIM-07 |
| ANIM-09 (#241) | Layers, bone masks, override and additive layers | ANIM-07 |
| ANIM-10 (#242) | Replication of the animator (A12) and a convergence test | ANIM-07 |
| ANIM-11 (#243) | Animation events: markers and intervals per clip, `aylo.AnimationMarker`, per side | ANIM-07 |
| ANIM-12 (#244) | Root motion, applied by the server to the transform or through `moveAndSlide` / the body | ANIM-06 |
| ANIM-13 (#245) | Exposed bones: entities following bones, attachments, scripts overriding a bone after the animation | ANIM-06 |
| ANIM-14 (#246) | Look-at and two-bone IK constraints | ANIM-13 |
| ANIM-15 (#247) | Bone hitboxes: kinematic colliders following exposed bones on the server, hits naming the bone | ANIM-13 |
| ANIM-16 (#257) | Ragdoll: bones become bodies linked by joints, and back | ANIM-15, PHY3-03 |
| ANIM-17 (#248) | Editor: the animation preview viewport (own camera, model swapped by drag and drop) and clip preview (play, pause, scrub, speed) | ANIM-06 |
| ANIM-18 (#249) | Editor: the node graph widget on `ImDrawList` (nodes, arrows, pan, zoom, selection, box select, context menus) | |
| ANIM-19 (#250) | Editor: the Animator panel edits a `.animgraph` (parameters, states, transitions, blend trees, layers, masks) with undo, redo and save; transitions and parameters previewed live | ANIM-08, ANIM-09, ANIM-17, ANIM-18 |
| ANIM-20 (#251) | Editor: the events timeline of a clip | ANIM-11, ANIM-17 |
| ANIM-21 (#252) | Editor: the debug view while playing (state, transition, parameters, layer weights, bones drawn over the model) | ANIM-19 |
| ANIM-22 (#253) | A 3D character demo game in Luau (`examples/games/`) and a manual walkthrough | ANIM-10, ANIM-11, ANIM-12, ANIM-14 |

```mermaid
flowchart LR
    A1["ANIM-01 model library"] --> A2["ANIM-02 skeletons, clips"]
    A2 --> A3["ANIM-03 pose"]
    A2 --> A4["ANIM-04 skinning Vulkan"]
    A4 --> A5["ANIM-05 skinning raylib"]
    A3 --> A6["ANIM-06 Animator, direct API"]
    A4 --> A6
    A6 --> A7["ANIM-07 .animgraph, state machine"]
    A7 --> A8["ANIM-08 blend trees"]
    A7 --> A9["ANIM-09 layers, masks"]
    A7 --> A10["ANIM-10 replication"]
    A7 --> A11["ANIM-11 events"]
    A6 --> A12["ANIM-12 root motion"]
    A6 --> A13["ANIM-13 exposed bones"]
    A13 --> A14["ANIM-14 IK"]
    A13 --> A15["ANIM-15 bone hitboxes"]
    A15 --> A16["ANIM-16 ragdoll"]
    P3["PHY3-03 joints"] --> A16
    A6 --> A17["ANIM-17 preview viewport"]
    A18["ANIM-18 node graph widget"] --> A19["ANIM-19 Animator panel"]
    A8 --> A19
    A9 --> A19
    A17 --> A19
    A11 --> A20["ANIM-20 events timeline"]
    A17 --> A20
    A19 --> A21["ANIM-21 debug view"]
    A10 --> A22["ANIM-22 demo game"]
    A11 --> A22
    A12 --> A22
    A14 --> A22
```

## The pose (ANIM-03)

`plugins/animation/Pose.hpp`, plain functions with no ECS and no renderer, which the server runs as well:

- A `Pose` is one `BoneTransform` (translation, rotation, scale) per bone, each relative to its parent. `restPoseOf()`
  gives the file's rest pose.
- `bindClip()` binds a clip to a skeleton. With a clip of another file, each track finds the bone of the same name
  (A13). A bone the target lacks is listed once in `missing`, for the animator to report.
- `sampleClip()` writes the animated bones at a time, clamped to the keys:
  - step keeps the previous key;
  - linear interpolates, and slerps rotations the shorter way;
  - cubic spline follows glTF's Hermite curve, and normalizes rotations.

  At a key's time, it gives the key's exact value.
- `blendPoses()` lerps and slerps two poses. `addPose()` adds an additive pose: its difference from a reference
  (translation difference, rotation difference, scale ratio), scaled by a weight.
- `toModelSpace()` composes parents first, then `jointMatrices()` multiplies each bone by its inverse bind matrix.
  At the bind pose, every joint matrix is the identity.

**One exporter per character.** Without retargeting, a bone's rest frame comes from the exporter. Blender's FBX export
gives its armature a -90 degree X turn and a scale of 100, with bones in centimetres. Its glTF export does neither. So
an FBX clip does not fit the same rig exported to glTF. Clips from files of the same exporter do fit: the Mixamo
workflow, a character in one FBX and each animation in another (`Pose.AClipOfAnotherFileMovesTheBonesOfTheSameNames`).

**Benchmark** (`DISABLED_PoseBenchmark` in `tests/plugins/PoseTests.cpp`):

- The load:
  - 100 characters of 60 bones in a chain;
  - one clip of 30 linear keys per track, with translation, rotation and scale on every bone;
  - each frame samples the clip, composes the pose and makes the joint matrices.
- Release build, Apple M2, one thread: about **430 us per frame**, or 4.3 us per character (debug build: 22 ms).
- To run it:

  ```sh
  xmake f -m release --Tests=y && xmake build plugins-tests
  xmake run plugins-tests --gtest_also_run_disabled_tests --gtest_filter='*PoseBenchmark*'
  ```

## The animator (ANIM-06)

`plugins/animation/Animator.hpp`:

- **`aylo.Animator`** holds only plain reflected values, as `aylo.SpriteAnimator` does:
  - `skeleton`: the model file whose skeleton moves;
  - `animations` and `clip`: the clip's file (none: the skeleton's) and `clipId()` of its name (`AssetId::fromPath`,
    the id a script's string becomes);
  - `time`, `speed`, `loop`, `playing`, of the base layer;
  - `timeScale`, which multiplies the time of everything (see [Speeds](#speeds-317));
  - the crossfade: `fromAnimations`, `fromClip`, `fromTime`, `fromSpeed`, `fromLoop`, `fade`, `fadeDuration`. The clip
    faded out keeps the speed and loop it had: `speed` and `loop` are already the entered clip's. Whatever starts a
    crossfade (`enterState()`, `play` and `crossfade`, `followSync()`) copies them before it changes those.

  Each process advances it, so the server and the clients compute the same pose from the same values. A game adds it
  on each side, or in a capsule; the server's choices reach the clients through `aylo.AnimatorSync` (ANIM-10).
- **`aylo.AnimatorPose`** has no reflected field and is not replicated. The PostUpdate system `aylo.Animation.Animate`
  (both sides) adds it once the skeleton's file is loaded, then rewrites it every frame:
  - the local pose, the model-space matrices and the joint matrices;
  - the current clip and the clip faded out, bound to the skeleton by bone name. Only these two stay bound.
- **`animate()`** is the per-entity step, with no ECS, which the tests call directly:
  - It advances the time. A looping clip wraps its time. A clip that does not loop stops at an end and reports it:
    the system sends **`aylo.AnimatorFinished`**. That name differs from the sprite's `aylo.AnimationFinished`, since
    an event name is unique.
  - It samples the clip over the rest pose and blends from the clip faded out by `fade / fadeDuration`, then forgets
    that clip at the end of the fade.
  - A clip that is missing, or a bone the skeleton lacks, is a warning, once per animator and clip.
- **The direct API is Luau**: `engine.animation.play`, `crossfade`, `stop` and `resume` (`AnimationForms.luau`) write
  the component given, a view from a `write` query or a spawn table. They need no engine call.
  - `play` on the clip already playing changes nothing but its options, so a script may call it every frame.
  - A crossfade always starts from the clip playing: one under way is cut short.
  - `resume` plays on and gives the animator back to its graph (ANIM-07).
- **Drawing.** `aylo.Mesh` now requires `aylo.Animation`. It reads the entity's `AnimatorPose` and gives its joint
  matrices with the draw. This works because the mesh's joint indices and the skeleton's bones come in the same order:
  both are read from the same file by the same `model` reader.
- **Capsules.** `AssetLoaders` now calls every loader of an extension, so a `.glb` named in a capsule (an `Animator`'s
  `skeleton`) is asked for both as a mesh and as animations.

## The animation graph (ANIM-07)

- **The file** (`AnimGraph.hpp/.cpp`): `readAnimGraph()` reads the format of [format.md](format.md) into an
  `AnimGraph` of parameters, states and transitions, indices resolved, or throws `AnimGraphException` with the file,
  line and column. Its lexer and parser follow the capsule files' rules but are the plugin's own: the capsule reader
  lives in the scripting module, which a plugin cannot link.
- **The asset** (`AnimGraphAssets.hpp/.cpp`, resource `aylo.AnimGraphAssets`, both sides): `load(path)` gives the id
  at once (`aylo.animation.loadGraph`, the setup form `engine.assets.animgraph`, or a capsule naming a `.animgraph`
  through `AssetLoaders`); the file is read on first use or by the PreUpdate system `aylo.Animation.ReadGraphs`, which
  reports a failure once. `AnimGraphReloadable` reads a changed file again when hot reload is on and keeps the last
  graph when the new one is broken. `replace(id, graph)` puts an edited graph in place without touching the file (the
  editor's Animator panel), and each entry counts its new graphs (`version`), so the editor's undo knows a graph read
  again from its file from one it edited.
- **The animator holds the graph's state**, so the server and the clients, and a reload, all start from plain values:
  `graph`, `state` (the id of its name), `direct`, and the parameters as two parallel lists, `parameterNames` (ids of
  the names) and `parameterValues` (floats). A list, not a map, because a component's reflected fields are lists at
  most; a parameter a script never set has the graph's default.
- **The state machine** (`StateMachine.hpp/.cpp`) is plain code on an `Animator` and an `AnimGraph`:
  `stepGraph()` runs inside `animate()` before the time advances, unless `direct`. It enters the first state when the
  animator is in none the graph has, goes back to its state's clip when the animator plays another (after `resume`,
  or a reload that changed it), else passes the first transition in the file's order that leaves the current state,
  whose `exit` (a part of the clip, compared with `time / duration` of the current loop) is reached and whose
  conditions hold. It resets the triggers that transition tested, and enters the new state with its fade. One
  transition a frame: a chain of transitions takes one frame each, which keeps every frame's work bounded.
- **Hot reload keeps the state** because the animator holds its id: a state still in the new graph goes on, from where
  its clip was; a removed one sends the animator to the first state.
- **From scripts** (`AnimationForms.luau`): `engine.animation.set(animator, name, value)` (a bool becomes 1 or 0),
  `trigger(animator, name)` and `get(animator, name)` rewrite the two lists of the component view or table given.
  `play`, `crossfade` and `stop` set `direct`; `resume` clears it.
- **Replication**: each side steps the graph; the server's states, times and parameters reach the clients through
  `aylo.AnimatorSync` (ANIM-10).

## Blend trees and blend spaces (ANIM-08)

- **In the file**: a state with an `x` parameter (and a `y`) blends its `motion = { clip, x, y, animations }` lines
  ([format.md](format.md#state)). The reader resolves the parameters after reading them all and triangulates a 2D
  blend once (`GraphState::triangulation`), so a frame only finds a triangle.
- **The weights** (`BlendSpace.hpp/.cpp`, plain math): `blendWeights1D()`, `triangulate()` (greedy, robust to the
  usual layouts: eight directions on a circle and a centre, cocircular points, points on a line) and
  `blendWeights2D()` (barycentric inside, the nearest edge outside).
- **In step**: the animator's `time` in a blend state is a phase, 0 to 1; each clip samples at the phase of its own
  length, and the phase runs at `speed / sum(weight * duration)`. This is what keeps the feet from sliding when the
  weights move: no clip's cycle jumps.
- **No new replicated value**: the weights come from the parameters and the graph on each side. A blend state leaves
  `clip` none; a crossfade out of one keeps its state in the new field `fromState`, and fades out the blend, still
  weighted by the current parameters. `engine.animation.play` sets `fromState` too, so a direct clip fades in from a
  blend.
- **The pose** keeps its bound clips in a `std::deque` now, so a blend binds any number of clips without moving the
  ones already bound; `AnimatorPose::motion` is the scratch pose of one clip of a blend.

## Exposed bones (ANIM-13)

- **The list**: `Animator::exposedBones` holds `boneId()` of the names (`AssetId::fromPath`, as a capsule or
  `engine.assetId` writes them). The plugin now requires `aylo.Transform`.
- **The entities** (`Bone.hpp`, PostUpdate system `aylo.Animation.ExposeBones`, both sides, after
  `aylo.Animation.Animate` and the transforms' insert and interpolation, before their propagation): each bone listed
  gets an entity with `aylo.Bone {animator, name, rotation, weight}`, a `Transform3D` (the bone's model-space matrix
  taken apart by `transformOf()`), an `ecs::Name` and the animated entity as `Parent`. The model's space is the
  entity's space (the vertices and the skeleton are both in it), so the bone's world pose is propagated like any
  child's, and what a game attaches to the bone entity follows it. Its first `Transform3D` is the bone's pose at the
  spawn, so it is never drawn at the origin.
- **Bookkeeping** in `AnimatorPose` (unreflected): `boneIds` (ids of the skeleton's names), `exposed` (name, entity,
  seen alive) and `missing` (names reported once). A name dropped from the list despawns its entity (and what hangs
  from it); an entity something else despawned is spawned again; a new skeleton keeps the entities.
- **Turning a bone**: the Animate system gathers the `aylo.Bone` values with a weight and gives them to `animate()`,
  which, after the clips and blends, sets each bone's local rotation so that its model-space rotation is slerped
  toward `rotation` by `weight`, parents first (the model space is recomputed after each one). The rotation is in the
  model's space because that is what a script can compute from the world (one inverse of the model's rotation); a
  local rotation would need the parent bones' poses.
- **From scripts**: `exposedBones` and `aylo.Bone` are plain fields; `engine.animation.bone(ctx, entity, name)` calls
  `aylo.animation.bone`, which looks the name up in the entity's `AnimatorPose`.
- **Not replicated**: each side makes its own bone entities from the same list.

## Layers and masks (ANIM-09)

- **In the file**: `[layer name mode weight]` sections with `mask = { subtree }` and `mask = { bone }` lines
  ([format.md](format.md#layer)). `AnimGraph::layers` holds the base layer first (the states before any `[layer]`),
  each with its states' indices; `GraphState::layer` says whose a state is, and a transition belongs to its states'
  layer.
- **The animator** keeps each layer above the base in plain lists, one slot per layer: `layerStates`, `layerTimes`,
  `layerFromStates`, `layerFromTimes`, `layerFades`, `layerFadeDurations` (decision A12: the per-layer state, transition
  and time are what ANIM-10 replicates), and the weights scripts set in `layerNames` and `layerWeights`, by name like
  the parameters, so a reload that reorders the layers keeps them.
- **The state machine** (`StateMachine.cpp`): `stepLayer()` runs a layer on a `LayerCursor` copied out of those lists
  and stored back; the base layer's `stepGraph()` only takes the transitions into its own layer, and consumes only
  their triggers.
- **The pose** (`applyLayer()`): after the base layer and its crossfade, each layer computes its pose over the one
  below (an empty state keeps it; an additive state adds its clips' difference from their first key, Unity's default
  reference pose), crossfades between its states, then blends bone by bone by its weight times its mask
  (`blendPoses()` with a weight per bone). The bone overrides of ANIM-13 come after every layer.
- **From scripts**: the layers' lists are plain fields; `engine.animation.setLayerWeight(animator, layer, weight)` and
  `layerWeight(animator, layer)` write and read the weights, in Luau only, as `set` and `get` do the parameters.

## Speeds (#317)

- **Why `speed` was not enough**: it is the base layer's, and a graph writes it each time that layer enters a state, so
  it can neither slow a whole character down nor keep what a script set.
- **`Animator::timeScale`** multiplies the frame's seconds at the top of `animate()`, so the times, the markers, the exit
  times, the root motion and the crossfades of every layer follow with no other change. Below 0 reads as 0: a crossfade
  cannot run backward. At 0 the state machines pass no transition (`passing()`): one with no fade would change a frozen
  pose, and its trigger would be lost. The first state is still entered.
- **`layerSpeedNames` and `layerSpeeds`** hold what multiplies the `speed` of a layer's states, by name like the
  weights, in lists of their own so a speed gives the layer no weight. `layerSpeed()` reads it, 1 when none; the base
  layer has one too, under the name `base`. It moves the clip's time, so markers and exit times follow, and not the
  crossfades, as a state's `speed`.
- **A clip that does not move passes no marker**, not even one at its start: a clip frozen there would pass it again
  each frame. It passes it when it moves.

## Replaced files (#447)

- **`Animator::replacedAnimations` and `replacementAnimations`** pair a file the graph names with the one that plays in
  its place. They are plain fields, so the animator, its sync and the inspector hold them as the rest;
  `engine.animation.replaceAnimations(animator, from, to)` writes them, in Luau only.
- **Where**: in `bindPlaying()`, the only place a clip is bound, through `playedFile()`. The state keeps the file the
  graph names, so `stepGraph()`, the root motion and a hot reload see no change, and taking a replacement away needs
  nothing. It applies once: a file that replaces another is not replaced in turn.
- **The graph's clips only**: a clip a script plays (`direct`) names its file, so it is left (`isOfState()` tells the two
  apart, for the clip faded out too).
- **A clip the other file lacks**, or a file not asked for on that side, leaves the graph's own, with the warning of a
  missing clip, once: a character that keeps moving is better than one at rest.
- **Markers**: those of the `[clip]` of the file played if the graph has some, else those of the file it replaces.

## Replication (ANIM-10)

- **What crosses**: `aylo.AnimatorSync` (`AnimatorSync.hpp`), registered `kBoth` / `kEveryChange`: the base layer's
  clip settings, each layer's state, time and remaining fade, the parameters, the layer weights and speeds,
  the time scale and the files replaced. No pose, no bone. The animator itself stays local on each side (a capsule spawns it), so a client may
  write its own and the server's bytes are only what A12 lists.
- **Server** (`aylo.Animation.Sync`, PostUpdate, server side, after the poses and the bones): `syncOf()` the animator;
  the component is written only when `sameButTimes()` says something besides the times changed, or once in
  `kResyncSeconds` (1 s). Snapshots compare encoded bytes, so between writes nothing is sent. It runs before
  `net.assignIds` and `net.snapshot`, named by string and declared as groups (`Schedules::declareGroup()`): the plugin
  does not depend on `replication`, and an App without the server's systems orders against nothing. An animator with
  `replicate = false` gets no sync, which also keeps its entity off the network.
- **Client** (`aylo.Animation.Follow`, PostUpdate, client side, before `aylo.Animation.Animate`): `followSync()` copies
  the parameters, weights, speeds and clip settings, enters the server's state of each layer when it differs (crossfaded
  over the fade the server had left, at the server's time), and, when the times are new (`AnimatorPose::followedTimes`),
  snaps a time that is more than `kSnapSeconds` (0.2 s) off, or `kSnapCycle` (0.15) of a blend's cycle, measured around
  the loop of the layer's length (`AnimatorPose::lengths`). The client runs the same graph in between, so its motion is
  smooth, and a trigger the client never saw still takes it to the server's state.
- **Standalone** (the editor, single player): the animators are the server's own, so nothing follows. The system is
  added only on a client App: beside `Sync`, it would write back the parameters of the last frame over those the scripts
  set since, and a graph driven by a script would never change state.
- **Measured**: an AnimatorSync of two layers, two parameters and a layer speed is 113 bytes on the wire
  (`AnimationReplicationTests`), sent when it changes; asset ids are 8 bytes each. Quantizing the times and the
  parameters, or per-field deltas (network v1 sends whole components), would cut it further.
- **Tests**: `AnimatorSyncTests` (plugins) and `AnimationReplicationTests` (engine: a server and two clients over the
  loopback converge on every layer's state, after a trigger they never see).

## Animation events (ANIM-11)

- **In the file**: `[clip name animations]` sections with `marker = { name, at, side }` and `interval = { name, from,
  to, side }` lines, in parts of the clip ([format.md](format.md#clip)); `AnimGraph::clips`, found by
  `findClip(file, clip)` (a section with the file wins over one for any file).
- **Passing them** (`Markers.hpp/.cpp`, plain math): `crossMarkers()` walks the frame's move in parts of the clip, around
  the loop as many times as it goes (bounded), and lists each instant and each interval's begin and end in order.
  `animate()` does it for the base layer and every other layer, before advancing their time, on the heaviest clip of a
  blend, and returns them in `AnimateResult::markers`.
- **The event**: `aylo.AnimationMarker {entity, clip, name, phase}`, `name` and `phase` as `ecs::String` so scripts
  compare them with plain strings. The Animate system sends it where the marker's side runs, from the resource
  `AnimationSides` set by the plugin from the App's run mode: a `both` marker is sent once in a standalone App, a
  `server` one only on the server, a `client` one only on clients.
- **Not replicated**: each side passes the markers of its own animators; ANIM-10 keeps their states and times close.

## Root motion (ANIM-12)

- **In the file**: `rootMotion=true` on a state of the base layer (a state after a `[layer]` is refused), and an
  optional `root="Hips"` in `[animgraph]` ([format.md](format.md#root-motion)).
- **Taking it out** (`extractRootMotion()`, `Animator.cpp`): on the pose of the state's clip alone, before the crossfade
  and the other layers are blended in, while the animator is in such a state and no script drives it (`direct`). The
  root is the graph's `root`, or the lowest bone the state's heaviest clip moves (a parentless armature node never
  moves). It works in model space, through the root's parent matrix: the move along the ground (`x`, `z`) and the turn
  about `Y` between the time before the frame's advance and the time after it, plus the end of the clip and its start
  when a loop wrapped. Both ends are sampled from the clip, nothing is kept from the frame before: a state entered, or
  a time set by a script or by the server's sync, moves nothing. The root is then pinned where the clip starts along
  the ground, its heading taken out; its height stays in the pose.
- **In a crossfade** the motion is the one of the state entered. The pose faded out is pinned too when its state has
  root motion (`pinFadedRoot()`), whatever the state entered: its move is already in the entity's transform.
- **The heading** is measured from the clip's first pose (`headingFrom()`): the twist about `Y` of the rotation between
  the two, never the direction of one of the bone's own axes. So a root bone that lies along the ground at rest, whose
  own `z` points up, turns the entity as an upright one does.
- **Where it goes**: the both-sides component `RootMotion {translation, yaw}`, in the entity's axes (the clip's axes
  turned back by the heading taken out so far), written each frame by `aylo.Animation.Animate` and added the first
  time. The PostUpdate system `aylo.Animation.ApplyRootMotion` (after Animate and the transform's Insert and
  Interpolate, before ExposeBones and Propagate) moves the `Transform3D` by it, turned by its rotation and scaled by its
  scale, unless `Animator::applyRootMotion` is `false`: a script then reads `aylo.RootMotion` and moves the entity
  itself, through `engine.physics.moveAndSlide3D` to stop at walls.
- **Not replicated**: each side extracts the same motion from the animator ANIM-10 keeps close; the server's transform
  is what clients see of the entity, as for any other move.

## Look-at and two-bone IK (ANIM-14)

- **The components** (`Constraints.hpp`), on the entity of an exposed bone, both sides, not replicated:
  `LookAt {target, axis, maxAngle, weight}` and `TwoBoneIK {target, pole, usePole, weight}`, the latter on the end
  bone of the chain (its parent and grandparent are the middle and the start). Targets are in the world, as a script
  gets them from a raycast; a bone rotation (ANIM-13) stays in the model's space.
- **The solvers** (`Constraints.cpp`, plain math on a skeleton and its pose): `solveLookAt()` turns the bone's axis
  toward the target, no further than `maxAngle` from its animated direction. `solveTwoBone()` bends the middle bone
  so that the chain spans the distance to the target (the law of cosines, about the animation's bend axis, clamped
  to the chain's length), swings the start so that the end points at the target, then, with a pole, twists the chain
  about the line to the target so that the middle bone points to the pole. The end bone keeps its animated model-space
  rotation. Each solved local rotation is slerped from the animated one by `weight`.
- **The system** `aylo.Animation.Constrain` (PostUpdate, both sides): after Animate and ApplyRootMotion, so the
  targets meet the model where it is drawn this frame; before ExposeBones and the transforms' propagation, so the
  bone entities and their children follow. It brings the targets into the model's space through the inverse of the
  animated entity's world transform (its `Transform3D` combined with its parent's last `GlobalTransform3D`), runs the
  constraints in the skeleton's order (on one bone the IK first), and rewrites the joint matrices.

## Bone hitboxes (ANIM-15)

- **The component** (`BoneHitbox.hpp`): `BoneHitbox {animator, bone}`, both sides, on an entity of its own. 3D bodies
  have no hierarchy (each is placed by its own `Transform3D`), so a hitbox is not the bone's entity nor its child, and
  the bone need not be exposed. The game gives it a `Collider3D` and a kinematic `RigidBody`: the animation plugin
  knows no physics, and the physics none of the animation.
- **The system** `aylo.Animation.PlaceHitboxes` (PostUpdate, both sides), after Constrain and ApplyRootMotion,
  before ExposeBones and Propagate: writes each hitbox's `Transform3D` from the animated entity's world transform this
  frame times the bone's model-space matrix, its scale dropped (1), so colliders are sized in world units. The physics
  moves the kinematic body there at the next fixed step, so queries in Update meet the pose drawn the frame before.
- **Naming the bone**: a hit, a ray, a shape cast or an overlap gives the hitbox's entity, whose `BoneHitbox` names
  the animated entity and the bone. The physics debug view draws hitboxes as any collider.

## Ragdoll (ANIM-16)

`aylo.Ragdoll` (`plugins/ragdoll/`, library `plugin-ragdoll`) requires `aylo.Animation` and `aylo.Physics`: the one place
that knows both. A game that has no ragdoll does not load it.

- **The description** is the `[ragdoll]` section of the graph ([format.md](format.md#ragdoll)): the rig's data, like
  the masks and the markers, so every character of a rig shares it and it is hot reloaded. `makeRagdollPlan()`
  (`RagdollPlan.hpp`, no ECS) binds it to a skeleton: one capsule per body from its bone to its tip, hung from the body of
  the nearest ancestor that has one. The bones need not be exposed.
- **The switch** is the `Ragdoll {active, blend, velocity}` component, replicated, written by the server.
- **The joints' zero is the skeleton's rest pose**, not the pose the character died in: a limit means the same angle
  whatever clip played. That is what `Joint3D::useRest` is for (`docs/physics/design.md`, Joints). A body bent past a
  limit when it starts is brought back by the solver.
- **The bodies** are entities (`RagdollPart {animator, bone}`, server only) with the usual physics components, so a
  script pushes one as any body. They start with the entity's speed, measured between fixed ticks, plus `velocity`. They
  collide with the world on the layers of the character's own collider, but not with each other nor with the
  character's hitboxes: `PhysicsWorld::setCollisionGroup()`.
- **The character's own `Collider3D`** is taken off while it is down and given back after: an invisible capsule standing
  over a corpse would stop bullets and players.
- **Systems**, all in PostUpdate, after Constrain and before PlaceHitboxes, ExposeBones and Propagate, so the hitboxes
  and attachments follow the fallen bones:
  - `aylo.Ragdoll.Follow` (server): writes `RagdollPose` from the bodies and puts the entity's `Transform3D` on the ground
    under the root. In the frame that ends it, turns the entity to where the root faces (`headingOf()`: its turn from
    rest, around the up axis alone).
  - `aylo.Ragdoll.Pose` (both sides): puts the bones on the `RagdollPose`. The bones without a body keep the pose the
    ragdoll started in. When the pose empties, blends each bone from the last fallen pose to the animation, the root in
    the world (the entity may turn under it), over `blend` seconds.
  - `aylo.Ragdoll.Switch` (server): spawns and despawns the bodies. After Pose, so a character that falls again while
    it gets up starts from what was drawn.
  - `aylo.Ragdoll.Tidy` (server): despawns the bodies whose character is gone, and puts its hitboxes in the bodies' group.
- **Why PostUpdate** and not FixedUpdate: the pose exists there, and a system ordered against the physics in FixedUpdate
  would have to be ordered against every script that writes a `Transform3D`.
- **Network.** Clients do not simulate. `RagdollPose` holds the root's position and each listed bone's rotation in the
  world (206 bytes for twelve bodies), sent while it changes: a ragdoll that sleeps costs nothing. A client draws it a
  few hundredths of a second late, smoothed between snapshots, and does not depend on where the game shows the entity.
- **Not done**: powered ragdolls (motors that hold a pose), partial ragdolls (an arm alone), self-collision, and an
  editor for the section.

## Animation preview in the editor (ANIM-17)

The editor's Animation panel shows a model file or a capsule alone and plays its clips (`docs/Editor.md`, Animation
preview): an anchor at `editor::anim::kPreviewOrigin`, the model's `MeshRenderer` and `Animator` under it (or the
capsule's first animated entity), seen from an orbit camera through the renderer's preview. The panel writes the
animator's clip, time, speed, loop and `playing`, and sets `direct` so a graph waits. Nothing new in the plugin: the
animation runs in PostUpdate, which runs while the editor is paused.

The editor holds every other animator with the resource `AnimatorHold`: `kRest` while a scene is edited (the rest pose,
`poseAtRest()`, no value of the animator moved), `kStill` in the frames of a paused game (the pose it has), `kNone` in
those that simulate. `except` is the previewed entity, which always plays. A game never changes it.

## Not in this plan

Retargeting between different skeletons, morph targets (blend shapes), animation compression, GPU or compute
skinning caches, crowds (animation textures), cloth and hair, motion matching, curves on other properties than bones
(a light's intensity, a material parameter).
