# The `.animgraph` format

An animation graph is a text file in a game's `assets/` folder, read on both sides by `aylo.Animation`
(`plugins/animation/AnimGraph.cpp`) and hot reloaded. It holds the parameters a game feeds, the states, each one clip,
and the transitions between them. Design: decisions A6 and A7 of [design.md](design.md). The game developer's
description is in `manual/pages/animation.md`.

## Example

```text
# assets/characters/hero.animgraph
[animgraph format=1 fade=0.2]

[parameter name="speed" type=float]
[parameter name="grounded" type=bool default=true]
[parameter name="attack" type=trigger]

[state name="idle" clip="Idle"]
[state name="walk" clip="Walk"]
[state name="run" clip="Run" speed=1.2]
[state name="attack" clip="Slash" animations="characters/attacks.glb" loop=false]

[transition from="idle" to="walk" fade=0.15]
when = { parameter="speed", above=0.1 }

[transition from="walk" to="run"]
when = { parameter="speed", above=4 }
when = { parameter="grounded", equals=true }

[transition from="*" to="attack" fade=0.05]
when = { parameter="attack" }

[transition from="attack" to="idle" exit=1]
```

## Lexical rules

Those of the capsule files (`docs/CapsuleFormat.md`):

- UTF-8 text; `#` starts a comment to the end of the line; blank lines and spaces are free.
- Punctuation: `[ ] { } = ,`.
- A **name** is letters, digits, `_` and `.`, not starting with a digit (`float`, `true`).
- A **string** is in double quotes, on one line, with the escapes `\"`, `\\`, `\n`, `\t`.
- A **number** is a decimal, with an optional sign, fraction and exponent (`0.1`, `-3`, `1e2`).

## Grammar

```text
file    = { section }
section = "[" NAME { NAME "=" value } "]" { entry }
entry   = NAME "=" "{" [ NAME "=" value { "," NAME "=" value } ] "}"
value   = NAME | STRING | NUMBER
```

A key is given once per section or entry. A key a section does not take is an error that lists the ones it takes.

## Sections

### `[animgraph]`

Optional. If written, it comes first, once.

| Key | Value | Default | Meaning |
|---|---|---|---|
| `format` | number | `1` | The version of the format; this engine reads 1 |
| `fade` | number, 0 or more | `0.2` | Seconds of crossfade of a transition that gives none, and of going back to the state's clip after `resume` |
| `root` | string | none | The bone whose motion moves the entity in a `rootMotion` state; none: the lowest bone the clip moves |
| `editorX`, `editorY` | number | none | Where the editor's Animator panel draws the "Any state" of the base layer (`GraphLayer::anyPlace`), as for a state |

### `[parameter]`

| Key | Value | Default | Meaning |
|---|---|---|---|
| `name` | string | required | Unique in the file |
| `type` | `float`, `int`, `bool`, `trigger` | required | What it holds |
| `default` | number, or `true`/`false` for a bool | 0 / `false` | Its value while no script set it. An int's is whole; a trigger has none (it starts unset) |

Every value is stored as a float: a bool or a trigger is 0 or 1.

### `[state]`

The first state is where an animator starts. A state plays one clip, or blends several (a **blend state**, when it
has an `x` parameter).

| Key | Value | Default | Meaning |
|---|---|---|---|
| `name` | string | required | Unique in the file |
| `clip` | string | none | The clip's name; none: the rest pose. Not in a blend state |
| `animations` | string | none | The file of the clip, from `assets/`; none: the animator's `skeleton`. Not in a blend state |
| `speed` | number | `1` | The animator's `speed` in this state; in a layer above the base, how fast its clip plays |
| `loop` | `true`/`false` | `true` | Whether the clip (a blend's cycle) loops |
| `x` | string | none | A `float` or `int` parameter: the state blends its `motion` lines along it (a 1D blend tree) |
| `y` | string | none | With `x`, a second parameter: the motions are points on a plane (a 2D blend space) |
| `rootMotion` | `true`/`false` | `false` | The root bone's move along the ground and turn about the up axis move the entity, not the model. Base layer only |
| `editorX`, `editorY` | number | none | Where the editor's Animator panel draws the state (`GraphState::place`); the game ignores them. One alone counts the other as 0 |

A blend state has one entry per clip, at least one:

```text
[state name="move" x="speed"]
motion = { clip="Idle", x=0 }
motion = { clip="Walk", x=1.5 }
motion = { clip="Run", x=5, animations="characters/run.fbx" }

[state name="strafe" x="moveX" y="moveY"]
motion = { clip="Idle", x=0, y=0 }
motion = { clip="Forward", x=0, y=1 }
motion = { clip="Right", x=1, y=0 }
```

| Key | Value | Default | Meaning |
|---|---|---|---|
| `clip` | string | required | The clip's name |
| `animations` | string | the `skeleton`'s file | Its file, from `assets/` |
| `x` | number | required | Where the clip plays alone, on the `x` parameter |
| `y` | number | required in a 2D blend, refused in a 1D one | Where it plays alone, on the `y` parameter |

Two motions of a state are never at the same place.

### `[layer]`

The states before the first `[layer]` are the **base** layer. A `[layer]` section starts another: the states after
it, up to the next `[layer]`, are its own, and it has at least one. Each layer runs its own state machine on the
graph's parameters, and puts its pose over the layers before it, on the bones of its mask, by its weight.

| Key | Value | Default | Meaning |
|---|---|---|---|
| `name` | string | required | Unique in the file; `base` is taken |
| `mode` | `override`, `additive` | `override` | Its pose replaces the one below, or what its clips do over their first key is added to it |
| `weight` | number, 0 to 1 | `1` | Its weight while no script set one (`Animator::layerNames`, `layerWeights`) |
| `editorX`, `editorY` | number | none | Where the editor's Animator panel draws the layer's "Any state" (`GraphLayer::anyPlace`) |

Its entries are its mask, any number; with none, every bone:

```text
[layer name="upper" weight=1]
mask = { subtree="Spine" }   # Spine and every bone under it
mask = { bone="Head" }       # Head alone
```

Each entry takes exactly one of `subtree` and `bone`, a non-empty bone name. A name the skeleton lacks masks nothing.

### `[clip]`

The markers of one clip, sent as `aylo.AnimationMarker` events (decision A11).

| Key | Value | Default | Meaning |
|---|---|---|---|
| `name` | string | required | The clip's name |
| `animations` | string | none | Its file; none: the clip of that name in any file (a section naming the file wins) |

Its entries, any number, in parts of the clip (0 its start, 1 its end):

```text
[clip name="Walk"]
marker = { name="footstep", at=0.25, side="client" }
interval = { name="hit", from=0.3, to=0.55, side="server" }
```

| Entry | Keys | Meaning |
|---|---|---|
| `marker` | `name`, `at`, `side` | An instant |
| `interval` | `name`, `from`, `to` (above `from`), `side` | A window: `begin` when entered, `end` when left |

`side` is `"server"`, `"client"` or `"both"` (the default). One `[clip]` section per clip and file.

### `[ragdoll]`

The bodies the bones become when an `aylo.Ragdoll` is active (`aylo.Ragdoll` plugin, [design.md](design.md#ragdoll-anim-16)).
At most one section, with no key of its own and at least one entry, `body`:

```text
[ragdoll]
body = { bone="hips", tip="spine", radius=0.12, mass=12 }
body = { bone="head", radius=0.1, mass=5, swing=40, twist=40 }
body = { bone="calf_l", joint="hinge", min=0, max=130 }
```

| Key | Value | Default | Meaning |
|---|---|---|---|
| `bone` | string | required | The bone the body moves, once in the section |
| `tip` | string | the bone's first child | The bone its capsule reaches |
| `radius` | number above 0 | `0.06` | The capsule's, in metres at the model's size |
| `mass` | number above 0 | `3` | In kilograms |
| `joint` | `"cone"`, `"hinge"` or `"fixed"` | `"cone"` | How it hangs from the body of its nearest ancestor in the list |
| `swing`, `twist` | degrees, 0 to 180 | `45`, `20` | `"cone"` only: how far it leans, and turns on itself each way |
| `min`, `max` | degrees, -180 to 0 and 0 to 180 | required | `"hinge"` only: its limits, by the right-hand rule around the axis |
| `axisX`, `axisY`, `axisZ` | numbers, not all 0 | `1`, `0`, `0` | `"hinge"` only: the axis, in the bone's own axes; one given, the others are 0 |

Angles are measured from the skeleton's rest pose. The body closest to the skeleton's root is the root of the ragdoll:
it hangs from nothing, and its joint is not used. A bone the skeleton lacks is reported and left out. The format has no
vector values, hence the three keys of the axis.

### `[transition]`

| Key | Value | Default | Meaning |
|---|---|---|---|
| `from` | string | required | The state it leaves, or `"*"`: any state of `to`'s layer but `to` |
| `to` | string | required | The state it enters |
| `fade` | number, 0 or more | the graph's `fade` | Seconds of crossfade |
| `exit` | number, 0 to 1 | none | The part of the clip played before it may pass (1: its end) |

Its entries are `when = { parameter = "<name>", <comparison> = <value> }`, all of which must hold:

| Parameter type | Comparison |
|---|---|
| `trigger` | none: it holds while the trigger is set |
| `bool` | `equals` or `differs`, with `true` or `false` |
| `float`, `int` | exactly one of `above`, `below`, `atLeast` (the number or more), `atMost` (the number or less), `equals`, `differs`, with a number |

A transition needs a `when` or an `exit`; otherwise it would pass at once. `from` and `to` are in the same layer, and a
transition belongs to that layer wherever it is written. Transitions may come before the states and
parameters they name.

## Running

Each frame, before the animator advances (`stepGraph()`, `StateMachine.cpp`):

1. An animator in no state the graph has (new, or its state removed by a reload) enters the first state, with no fade.
2. An animator whose clip is not its state's (a script played another clip, then called `resume`; or a reload changed
   the state's clip) goes back to it, faded over the graph's `fade`.
3. Else the first transition, in the file's order, that leaves the current state, whose `exit` is reached and whose
   conditions all hold, passes: the triggers it tested are reset to 0 and the animator enters `to` from the clip's
   start, faded over the transition's `fade`. One transition at most a frame, and none while the animator's `timeScale`
   is 0: its triggers wait.

Entering a state writes the animator's `state`, `animations`, `clip`, `loop`, `speed`, `time` (0) and `playing`. A
blend state plays no clip of its own: `clip` and `animations` are none. The crossfade out of a blend state keeps the
state in `fromState`, so the blend goes on under the fade.

### Other layers

After the base layer's pose is computed, each other layer, in the file's order (`applyLayer()`, `Animator.cpp`):

1. Steps its own state machine (`stepLayer()`): a layer in no state of its own enters its first, with no fade; else
   its first passing transition enters `to`, faded over the transition's `fade`. A layer has no `direct` mode and no
   resume step: it runs even while a script drives the base layer.
2. Advances its time by its state's `speed`, times what a script set for the layer (`layerSpeed()`), and its `loop`.
3. Computes its pose over the pose below: a state with no clip gives the pose below unchanged (an empty state, to fade
   the layer in and out); an `override` state samples its clips; an `additive` one adds to the pose below what its
   clips do at that time over their first key (`addPose()`). A crossfade blends the pose of the state faded out with
   the current one.
4. Blends the pose below toward its pose, bone by bone, by its weight on the bones of its mask, 0 elsewhere.

Its state lives in the animator's `layerStates`, `layerTimes`, `layerFromStates`, `layerFromTimes`, `layerFades` and
`layerFadeDurations`, one slot per layer above the base, in the file's order. A layer's state the file no longer has
(a reload) enters its layer's first state.

### Markers

Each layer passes the markers of what it plays (`passMarkers()`, `Animator.cpp`; `crossMarkers()`, `Markers.cpp`):
from its time before the frame, by the time the frame moves it (`delta * speed`, in parts of the clip), in order; none
when it does not move. A looping clip wraps, up to `kMaxLoops` times a frame, each marker each time; one that does not
loop stops at its end. A marker exactly where the frame starts was passed by the frame before, except at time 0 (a clip
that has just started). Backward, an interval is entered at its end. In a blend state, the markers of the heaviest clip,
in parts of the cycle. The clip faded out passes none. The plugin sends each on the sides its marker names and its App
runs (`AnimationSides`, from the run mode), so a `both` marker is sent once even in a standalone App.

### Root motion

In a state with `rootMotion=true`, after the base layer's pose and its crossfade are blended, the root (the graph's
`root`, or the lowest bone the state's heaviest clip moves) is measured in model space: its move along the ground and its
turn about `Y` (counted from the clip's first pose, whichever way the bone points at rest) since the last frame, plus
the clip's end and start when a loop wrapped. They go to the entity's
`RootMotion`, in the entity's axes, and the root is pinned where the clip starts, its heading taken out; its height
stays. A `root` the skeleton lacks is reported once and moves nothing. A script driving the animator (`direct`) gives no
root motion.

## Blending

The weights of a blend state's motions come from its parameters, every frame (`BlendSpace.cpp`):

- **1D**: the two motions around the value share it linearly; below the first or past the last, that motion alone.
- **2D**: the motions' points are triangulated once, when the file is read (greedy: shortest edges first, none
  crossing another or passing through a point). Inside a triangle, the weights are barycentric; outside them all,
  linear along the nearest edge, or the nearest point. Points all on a line have no triangle, only their edges.

**Cycles in step.** In a blend state the animator's `time` is the part of the cycle played, 0 to 1, and each motion
is sampled at that part of its own clip. The cycle lasts the weighted mean of the clips' durations, so each clip plays
at about its own pace and the feet of a walk and a run land together: a change of the weights never moves the
cycle. A clip not loaded yet, or missing, gives its weight to the others. An `exit` in a blend state compares with
that part. An
animator whose `direct` is true (after `engine.animation.play`, `crossfade` or `stop`) is not stepped until `resume`.

## Writing

`writeAnimGraph()` writes a graph back as text that `readAnimGraph()` reads to the same graph: the editor's Animator
panel saves with it. The sections come in a fixed order: `[animgraph]` (always written, with `format` and `fade`), the
parameters, the base layer's states, each `[layer]` followed by its states, the transitions in their order (their
priority), the `[clip]` sections, then `[ragdoll]`. A value equal to its default is left out, and a transition's `fade` is written
only when it differs from the graph's. Comments, blank lines and the order of a file written by hand are not kept.

## Errors

The reader throws `AnimGraphException` with `<path>:<line>:<column>: <what>`, as `hero.animgraph:12:20: unknown state
'run'`. `AnimGraphAssets` reports it once, prefixed with `Animation graph '<path>': `, and a hot reload that fails keeps
the last graph.
