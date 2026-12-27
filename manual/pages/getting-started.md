# Running a game

This page is about the command line: making a new game, running it, its flags, which scripts run where, and stopping it. To make your
first game step by step, follow the [Quickstart](quickstart.md).

## Make a new game

`aylo-init` makes the folder of a new game from a template and gives it its name. It is in the `tools/` folder of the
[engine zip](shipping.md#download-the-engine):

```sh
aylo-engine/tools/aylo-init "Space Miner"
```

You get a folder `Space Miner`, an empty game that runs: its window is titled "Space Miner", and its
`scenes/main.scene` holds a camera, a sun and a sky. Open it in the [editor](editor.md) and fill it:

```sh
aylo-engine/editor/aylo-editor "Space Miner"
```

| Option | Default | What it does |
|---|---|---|
| `--template <name>` | `game` | the game yours starts as, one of the zip's `templates/`: `game` (empty), `star_catcher` (the [Quickstart](quickstart.md)'s) or `atelier` (the [3D demo](atelier-walkthrough.md)) |
| `--output <folder>` | the game's name, in the current directory | the folder to make; it must not exist |
| `--templates <folder>` | the zip's `templates/` | where to look for templates, a game folder each: yours, for example |

The name can hold quotes and accents: the folder is named without the characters a system refuses (`Bob's "best" game`
makes `Bob's best game`). Put `--` before a name that starts with two dashes. To change it later, edit `engine.settings.window.title` in `project.luau`. When it cannot
make the game, `aylo-init` says why, leaves nothing behind and returns the exit code `84`.

The [launcher](https://github.com/EthanCharpentier667/aylo-launcher) does the same with its **New project** button.

## Run a game

The engine builds one generic program, `aylo-runtime`, and copies it to the repository root. It runs a game folder:
`game/` in the current directory, or the folder you give as first argument. It runs the client by default and the server
(no window, no graphics) with `--server`. To play alone, `--standalone` runs both in one program.

```sh
xmake build -y
./aylo-runtime --server examples/games/aylo_duel/game
./aylo-runtime examples/games/aylo_duel/game      # one per player
```

### Playing alone

Every game has a server side, which decides what happens, and a client side, which draws it and reads the keyboard. A
single-player game has both too, but it needs neither two programs nor a network:

```sh
./aylo-runtime --standalone examples/games/star_catcher/game
```

One window opens and the game runs its two sides inside it, with no port and no connection, as Play does in the
editor. You write nothing special for it: the same scripts run alone or online, and you are client 1. See
[Standalone and the editor](networking.md#standalone-and-the-editor) for what changes in the details.

| You want to | Run |
|---|---|
| play alone, or make a single-player game | `aylo-runtime --standalone <game>` |
| play with others | `aylo-runtime --server <game>` once, then `aylo-runtime <game>` for each player |

`--standalone` and `--server` cannot be given together. To ship a game that always starts this way, see
[A single-player game](shipping.md#a-single-player-game).

### What the folder needs

The folder must contain a `project.luau`. A client also needs the `assets/` folder and refuses to start without it; a
server can run with `project.luau` and `scripts/` alone. A relative path is resolved against the working
directory when the program starts.

The first argument can also be a `.pak` file: the one file an exported game ships its project, scripts and assets in
(see [Shipping your game](shipping.md)). Given no game, and with no `game/` folder where it starts, the program runs the
`game.pak` next to itself. A game run from a pack never reloads its files.

## The command line is yours

`aylo-runtime --version` prints the version of the engine, the commit it was built from and the library version, and
stops: quote it in a bug report. The runtime keeps `--server` and `--standalone` (they select the sides it runs), `--ticks` (see below) and `--version`, and the
engine keeps the game folder, which must come first. Every other `--name value` (or `--name=value`, or a bare
`--name`) is given to `project.luau` as `engine.args`, so your game decides its own options, and the runtime's own flags are not among them:

```luau
engine.settings.network.port = engine.args.port or 4242
if engine.isClient then
	engine.settings.network.host = engine.args.host or "127.0.0.1"
end
```

```sh
./aylo-runtime --server my_game/game --port 4243
./aylo-runtime my_game/game --host 10.0.0.2 --port 4243
```

Values are typed: `true` and `false` are booleans, a decimal number is a number, anything else is a string. A flag given
twice keeps its last value. Any other argument is an error.

## What runs where

In `project.luau`, three flags tell you where the file is running: `engine.isClient`, `engine.isServer` and
`engine.isDebug`. They are also available to your scripts. With `--standalone`, `isClient` and `isServer` are both true.

A process runs the scripts of its own side only: the server runs the `server` entry, a client the `client` entry, and
both run the shared `main` entry first (see [Your scripts](#your-scripts)). So a server file never needs a test of
`engine.isServer`: the client does not load it.

## The smallest game

The [Quickstart](quickstart.md) builds a whole game step by step. The smallest one is two files. Create
`hello/game/project.luau`:

```luau
engine.settings.network.port = engine.args.port or 4242
if engine.isClient then
	engine.settings.platform = "glfw"
	engine.settings.renderer = "vulkan"
	engine.settings.window.title = "Hello"
end
```

and `hello/game/scripts/main.luau`:

```luau
engine.ecs.component("game.Counter", { fields = { value = "u32" } })

engine.ecs.system("game.Count", {
	phase = "FixedUpdate",
	query = { write = { "game.Counter" } },
	run = function(ctx)
		for entity, counter in ctx.query do
			counter.value += 1
		end
	end,
})
```

Run `./aylo-runtime --server hello/game`. Read on to learn what every part of it means.

## Your scripts

Nothing under `scripts/` runs by itself, except the [Behaviours](behaviours.md) of `scripts/behaviours/`. The game
starts from **entry points**, files you name in `project.luau`, and everything else runs because an entry (or a file an
entry requires) calls `require` on it. A file nobody requires is never run.

```
my_game/game/
  project.luau
  scripts/
    shared/main.luau       components and input actions both sides declare
    server/main.luau       the server's gameplay
    client/main.luau       what the client shows and plays
```

```luau
-- project.luau
engine.settings.scripts.main = "shared/main"
engine.settings.scripts.server = "server/main"
engine.settings.scripts.client = "client/main"
```

A process requires `main`, then `server` if it is a server, then `client` if it is a client. A standalone process is
both, so it runs all three, and a module that two of them require runs once. A game with a single side, or a first
game like the one above, sets nothing: the entry is `scripts/main.luau`. See
[Project settings](project-settings.md#scripts) for the rules and [Modules and `require`](modules.md) for how files
share data.

When your game is ready, [Shipping your game](shipping.md) explains what to give your players.

## Stopping the game and running a test

To know that the player closed the window, read the event `aylo.Closed` in a system with `ctx.events.read("aylo.Closed")`. The engine does not stop the game by itself: send `aylo.AppExit` in answer, after saving for example.

A script stops the process with the event `aylo.AppExit`. The game finishes the frame it was sent in, and `aylo-runtime`
returns `code` as its exit code (`0` is success; send another number to fail):

```luau
engine.ecs.system("game.Quit", {
	phase = "Update",
	query = {},
	events = { send = { "aylo.AppExit" } },
	run = function(ctx)
		ctx.events.send("aylo.AppExit", { code = 1 })
	end,
})
```

If several are sent, the first one read gives the code. `--ticks <n>` runs at most `n` frames and then exits with `0`,
unless an `aylo.AppExit` came first: with it a test game checks its rules in a system and sends `AppExit` with a
non-zero code when one fails, so a CI job just checks the exit status:

```sh
./aylo-runtime --server --ticks 600 my_game/tests
```

The limit counts frames, not `FixedUpdate` steps: a frame runs `FixedUpdate` zero, one or several times depending on how
long it took, so `--ticks 600` does not mean 600 fixed steps. To check something after a given amount of simulated time,
count it in your own system (for example from the time the fixed step gives you) and send `AppExit` then.

`--ticks` takes a whole number and may be given only once; a missing, negative, non-numeric or too large value, or a
second `--ticks`, stops the program with the exit code `84` before the game starts. With hot reload on, a rebuild that
fails during a `--ticks` run also ends it with `84`, instead of waiting for you to fix the files as a normal run does.
