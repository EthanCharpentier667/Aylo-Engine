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

### `[parameter]`

| Key | Value | Default | Meaning |
|---|---|---|---|
| `name` | string | required | Unique in the file |
| `type` | `float`, `int`, `bool`, `trigger` | required | What it holds |
| `default` | number, or `true`/`false` for a bool | 0 / `false` | Its value while no script set it. An int's is whole; a trigger has none (it starts unset) |

Every value is stored as a float: a bool or a trigger is 0 or 1.

### `[state]`

The first state is where an animator starts.

| Key | Value | Default | Meaning |
|---|---|---|---|
| `name` | string | required | Unique in the file |
| `clip` | string | none | The clip's name; none: the rest pose |
| `animations` | string | none | The file of the clip, from `assets/`; none: the animator's `skeleton` |
| `speed` | number | `1` | The animator's `speed` in this state |
| `loop` | `true`/`false` | `true` | Whether the clip loops |

### `[transition]`

| Key | Value | Default | Meaning |
|---|---|---|---|
| `from` | string | required | The state it leaves, or `"*"`: any state but `to` |
| `to` | string | required | The state it enters |
| `fade` | number, 0 or more | the graph's `fade` | Seconds of crossfade |
| `exit` | number, 0 to 1 | none | The part of the clip played before it may pass (1: its end) |

Its entries are `when = { parameter = "<name>", <comparison> = <value> }`, all of which must hold:

| Parameter type | Comparison |
|---|---|
| `trigger` | none: it holds while the trigger is set |
| `bool` | `equals` or `differs`, with `true` or `false` |
| `float`, `int` | exactly one of `above`, `below`, `equals`, `differs`, with a number |

A transition needs a `when` or an `exit`; otherwise it would pass at once. Transitions may come before the states and
parameters they name.

## Running

Each frame, before the animator advances (`stepGraph()`, `StateMachine.cpp`):

1. An animator in no state the graph has (new, or its state removed by a reload) enters the first state, with no fade.
2. An animator whose clip is not its state's (a script played another clip, then called `resume`; or a reload changed
   the state's clip) goes back to it, faded over the graph's `fade`.
3. Else the first transition, in the file's order, that leaves the current state, whose `exit` is reached and whose
   conditions all hold, passes: the triggers it tested are reset to 0 and the animator enters `to` from the clip's
   start, faded over the transition's `fade`. One transition at most a frame.

Entering a state writes the animator's `state`, `animations`, `clip`, `loop`, `speed`, `time` (0) and `playing`. An
animator whose `direct` is true (after `engine.animation.play`, `crossfade` or `stop`) is not stepped until `resume`.

## Errors

The reader throws `AnimGraphException` with `<path>:<line>:<column>: <what>`, as `hero.animgraph:12:20: unknown state
'run'`. `AnimGraphAssets` reports it once, prefixed with `Animation graph '<path>': `, and a hot reload that fails keeps
the last graph.
