# Quickstart: your first game

In this page you build **Star Catcher**, a small multiplayer game, one step at a time. Each player steers a ship around
the screen and catches the stars the server scatters; every star is a point. At each step you run the game and see
what changed, and a **Going further** box points to the pages that tell the whole story.

![Star Catcher: a blue ship, spinning yellow stars, the title and the score](images/star-catcher.png)

You need the engine (see [Download the engine](shipping.md#download-the-engine)), a text editor, and a little Luau:
variables, tables, functions, `for` loops. You never write C++.

The finished game is in the engine zip, in `templates/star_catcher/` (and in the engine's repository, in
`examples/games/star_catcher/game/`). Copy its files when a step asks for one, and compare with it if you are stuck.

!!! note "The commands on this page"
    `aylo-engine/` stands for the folder you unzipped (`aylo-engine-0.3.0-linux-x86_64/` for example), and the
    commands run from the folder that holds it. On Windows, the programs end in `.exe`
    (`aylo-engine\runtime\aylo-runtime.exe`).

## How a game is made

Before you write anything, four ideas you will meet at every step:

- **A game is a folder**: `project.luau` (the settings), `scripts/` (your Luau) and `assets/` (images, sounds,
  fonts, and the scene files).
- **Entities, components and systems.** Everything in the game is an *entity*. An entity holds *components*, named bags
  of data (a position, a score). *Systems* are functions that run every frame on the entities that have certain
  components.
- **A server and clients.** The server runs the rules and owns the truth; each player's program, the client, draws the
  game and sends the keys the player presses. The same scripts load on both, and each system says on which side it
  runs. A game made this way is multiplayer from the first line, and the editor still runs it alone, in one window.
- **Capsules** are files that describe entities: a scene (a camera, the texts on the screen) or an *actor* the game
  spawns as often as it wants (a ship, a star).

## Step 1: Create the project

Make these folders next to `aylo-engine/`:

```
star_catcher/game/
  project.luau
  scripts/
    shared/main.luau      what both sides declare alike
    server/main.luau      the rules: only the server runs it
    client/main.luau      what a player sees and hears: only the clients run it
  assets/
```

`project.luau` chooses everything about the engine: the scripts to run, the network port, the plugins (the engine's
features) and, on a client, the window.

```luau
-- star_catcher/game/project.luau
engine.settings.scripts.main = "shared/main"
engine.settings.scripts.server = "server/main"
engine.settings.scripts.client = "client/main"

engine.settings.network.port = engine.args.port or 4242

-- The same plugins on both sides: the capsule files name their components, and every side reads every capsule file.
engine.settings.plugins = { "aylo.Capsule", "aylo.Input", "aylo.graphics", "aylo.Shape", "aylo.Text", "aylo.audio" }

if engine.isClient then
	engine.settings.network.host = engine.args.host or "127.0.0.1"

	engine.settings.platform = "glfw"
	engine.settings.renderer = "vulkan"
	engine.settings.window.title = "Star Catcher"
	engine.settings.window.size = { 800, 600 }
	engine.settings.vulkan.virtualResolution = { 800, 600 }

	engine.settings.audio.backend = "miniaudio"
end
```

The three entries run in order: `shared/main` on every side, then `server/main` on the server, `client/main` on a
client. Put one line in each, to see them run:

```luau
-- scripts/shared/main.luau
print("shared: loaded")
```

```luau
-- scripts/server/main.luau
print("server: loaded")
```

```luau
-- scripts/client/main.luau
print("client: loaded")
```

Now start the server, then a player, each in its own terminal:

```sh
aylo-engine/runtime/aylo-runtime --server star_catcher/game
aylo-engine/runtime/aylo-runtime star_catcher/game
```

The server prints `shared: loaded` and `server: loaded`; the player's window opens, empty, and its terminal prints
`shared: loaded` and `client: loaded`. Close the window and stop the server with Ctrl+C after each step, then start
both again.

!!! note "Going further"
    - [Project settings](project-settings.md): every key of `project.luau`, the plugins and what each one adds.
    - [Running a game](getting-started.md): the command line, `engine.args`, and how to stop a game.
    - [Modules and `require`](modules.md): how the entries load your other files.

## Step 2: Put something on the screen

The game draws with fonts it finds in `assets/`. Copy the font of the finished game, `fonts/orbitron.json` and
`fonts/orbitron.png` (with its licence, `fonts/OFL.txt`), into `star_catcher/game/assets/fonts/`.

The screen is a **scene**: a capsule file with a camera, a frame around the screen, the title and the score. Each
`[node]` is an entity, and the lines under it are its components. `side=client` keeps a node on the players'
machines: the server has nothing to draw.

```
# assets/scenes/main.scene
[capsule format=1]

# The screen: a camera, a frame, the title and the score. Only the players see them (side=client).
[node path="."]
aylo.Transform2D = {}

[node path="Camera" side=client]
aylo.Transform2D = { position = (400, 300) }
aylo.Camera2D = {}
aylo.AudioListener = {}

[node path="Frame" side=client]
aylo.Transform2D = { position = (400, 300) }
aylo.ShapeRenderer = { size = (796, 596), fillColor = (0, 0, 0, 0), outlineColor = (0.4, 0.45, 0.6, 1), outlineThickness = 2 }

[node path="Title" side=client]
aylo.Transform2D = { position = (400, 16) }
aylo.TextRenderer = { text = "Star Catcher", font = "fonts/orbitron.json", size = 28, anchor = (0.5, 0) }

[node path="Score" side=client]
game.ScoreText = {}
aylo.Transform2D = { position = (16, 16) }
aylo.TextRenderer = { text = "Stars: 0", font = "fonts/orbitron.json", size = 22, color = (1, 0.85, 0.3, 1) }
```

The camera sits in the middle of the 800x600 screen, Y goes down, and colours are `(red, green, blue, opacity)` from
`0` to `1`. The score node carries `game.ScoreText`, a component of your own: a *tag* (no fields) that lets a system
find that text later. Every component a capsule names must be declared, so declare it, and load the scene when the
game starts. Replace `scripts/shared/main.luau` with:

```luau
-- scripts/shared/main.luau: what both sides declare alike.

-- The text that shows this player's score (a node of scenes/main.scene).
engine.ecs.component("game.ScoreText", { fields = {}, presence = "clientOnly" })

-- Startup, on both sides: the scene (assets/scenes/main.scene).
engine.ecs.system("game.LoadScene", {
	phase = "Startup",
	side = "both",
	run = function(ctx)
		engine.capsule.load(ctx, "scenes/main.scene")
	end,
})
```

A system is a name and a table: its `phase` says when it runs (`Startup` once, before the first frame), its `side`
where (`"server"` when you leave it out), and `run` what it does. `ctx` is what the engine gives it to work with.

Run the server and a player: the window shows the frame, the title and `Stars: 0`.

!!! note "Going further"
    - [Capsules](capsules.md) and the [Capsule file format](capsule-format.md): scenes, actors and every way to write a field.
    - [Drawing in 2D](drawing-2d.md): the camera, shapes, texts and sprites, with all their fields.
    - [Systems](systems.md): phases, sides and `ctx`.
    - [Components](components.md): declaring your own, the field types, `presence`.

## Step 3: A ship for each player

A player's ship needs data that the server owns and every client must see: where it is, and how many stars it caught.
Declare it in `scripts/shared/main.luau`, above the system:

```luau
-- A player's ship: where it is and how many stars it caught. The server writes it, every client gets it.
engine.ecs.component("game.Player", {
	fields = { position = "vec2", score = "u32" },
	replication = "everyChange",
})
```

`replication = "everyChange"` makes the server send the component to the clients each time it changes. A client never
writes it: the server decides.

The ship itself is an **actor**, a capsule file the server spawns: its look (a blue circle) is in the file, so every
client draws it without a script.

```
# assets/actors/ship.actor
[capsule format=1]

# A player's ship. The server spawns it and moves it; every client draws it.
[node path="."]
game.Player = {}
aylo.Transform2D = {}
aylo.ShapeRenderer = { kind = "circle", radius = 16, fillColor = (0.3, 0.7, 1, 1), outlineColor = (1, 1, 1, 1), outlineThickness = 2 }
```

On the server, spawn a ship when a player connects, and remove it when they leave. The engine tells the server with
the events `net.ClientConnected` and `net.ClientDisconnected`. Replace `scripts/server/main.luau` with:

```luau
-- scripts/server/main.luau: the server's gameplay.

local SCREEN = { x = 800, y = 600 }

-- A ship for each player who connects, in the middle of the screen.
engine.ecs.system("game.SpawnPlayers", {
	phase = "Update",
	query = {},
	run = function(ctx)
		for joined in ctx.events.read("net.ClientConnected") do
			local ship = engine.capsule.spawn(ctx, "actors/ship.actor", {
				["game.Player"] = { position = { x = SCREEN.x / 2, y = SCREEN.y / 2 } },
			})
			ctx.commands:add(ship, "net.Owner", { client = joined.client })
			ctx.commands:add(ship, "net.PlayerInput", {})
			print(`player {joined.client} joined`)
		end
	end,
})

-- The ship of a player who leaves goes with them.
engine.ecs.system("game.RemovePlayers", {
	phase = "Update",
	query = { read = { "net.Owner" }, with = { "game.Player" } },
	run = function(ctx)
		local left = {}
		for gone in ctx.events.read("net.ClientDisconnected") do
			left[gone.client] = true
		end
		for ship, owner in ctx.query do
			if left[owner.client] then
				ctx.commands:despawn(ship)
			end
		end
	end,
})
```

- `engine.capsule.spawn` spawns the actor and returns its entity; the table after the path changes some of its
  fields.
- `net.Owner` says which player the ship belongs to, and `net.PlayerInput` makes the server receive that player's keys
  on it.
- `query` picks the entities a system visits: `read` gives a read-only view of a component, `with` only requires it.
  `for ship, owner in ctx.query` gets each entity and one view per `read`.
- `ctx.commands` changes the world: the changes happen at the end of the phase.

Run the server and a player: a blue circle appears in the middle, and the server prints `player 1 joined`.

!!! note "Going further"
    - [Networking](networking.md#players-and-presence): players, `net.Owner`, what replication sends.
    - [Actors the server spawns](capsules.md#actors-the-server-spawns): what a client gets from the file, and what from the server.
    - [Systems](systems.md#queries): every kind of query, and [commands](systems.md#commands).

## Step 4: Move the ship

First, the keys. An **input action** is a name your game reads instead of a key: here `move`, a direction made of
WASD or the arrows. Clients send it and the server reads it, so both declare it: add it to
`scripts/shared/main.luau`.

```luau
-- The keys a client sends and the server reads.
engine.input.action("move", "vector2", {
	bind = {
		{ up = "W", down = "S", left = "A", right = "D" },
		{ up = "Up", down = "Down", left = "Left", right = "Right" },
	},
})
```

The server moves each ship from its player's input, at a fixed rate (`FixedUpdate`). Add to
`scripts/server/main.luau`, under `SCREEN`, the speed and the size of a ship:

```luau
local SHIP_SPEED = 250 -- world units per second
local SHIP_RADIUS = 16
```

and, at the end of the file:

```luau
-- The ships of this tick, for game.CatchStars (step 5).
local ships = {}

-- Each ship moves where its player steers it, and stays on the screen.
engine.ecs.system("game.MovePlayers", {
	phase = "FixedUpdate",
	query = { write = { "game.Player" }, with = { "net.PlayerInput" } },
	after = { "net.applyInputs" },
	run = function(ctx)
		table.clear(ships)
		for ship, player in ctx.query do
			local move = engine.input.read(ctx, ship, "move").vector
			local step = SHIP_SPEED * ctx.time.fixedDelta
			player.position = {
				-- Up is +1 in the input, and Y goes down on the screen.
				x = math.clamp(player.position.x + move.x * step, SHIP_RADIUS, SCREEN.x - SHIP_RADIUS),
				y = math.clamp(player.position.y - move.y * step, SHIP_RADIUS, SCREEN.y - SHIP_RADIUS),
			}
			table.insert(ships, ship)
		end
	end,
})
```

`engine.input.read(ctx, ship, "move")` reads the action as the ship's player sent it, and `after = { "net.applyInputs" }`
runs the system once the inputs of the tick have arrived. `ctx.time.fixedDelta` is the length of a tick, in seconds.

The server now changes `game.Player.position`, and every client receives it. But a client draws the ship where its
`aylo.Transform2D` is, and that came from the actor's file, once: the client copies the position into it every frame.
Replace `scripts/client/main.luau` with:

```luau
-- scripts/client/main.luau: what a player sees and hears.

-- The ships follow the positions the server sends.
engine.ecs.system("game.FollowPlayers", {
	phase = "Update",
	side = "client",
	query = { read = { "game.Player" }, write = { "aylo.Transform2D" } },
	run = function(ctx)
		for _, player, transform in ctx.query do
			transform.position = player.position
		end
	end,
})
```

Run the server and **two** players: each one moves their own ship with WASD or the arrows, and sees the other move too.
That is a networked game.

!!! note "Going further"
    - [Setup forms](setup-forms.md#engineinput): every kind of action and binding; the names of the keys are in [Input](input.md#control-names).
    - [Networking](networking.md#inputs): how inputs travel, and what the server can trust.
    - [Systems](systems.md#ctx): `ctx.time`, and [Smooth movement](systems.md#smooth-movement) between ticks.

## Step 5: Stars to catch

A star is replicated too, but it never moves: `replication = "spawnOnly"` sends it once, when it appears. Add it to
`scripts/shared/main.luau`:

```luau
-- A star to catch. It never moves, so it is sent once, when it appears.
engine.ecs.component("game.Star", {
	fields = { position = "vec2" },
	replication = "spawnOnly",
})
```

Its actor is a small yellow square:

```
# assets/actors/star.actor
[capsule format=1]

# A star to catch. The server spawns it; every client draws it.
[node path="."]
game.Star = {}
aylo.Transform2D = {}
aylo.ShapeRenderer = { size = (16, 16), fillColor = (1, 0.85, 0.3, 1) }
```

On the server, two systems: one scatters a star every second and a half (at most five at a time), the other checks
every ship against every star. Add the constants under the others in `scripts/server/main.luau`:

```luau
local STAR_RADIUS = 10
local MAX_STARS = 5
local STAR_DELAY = 1.5 -- seconds between two stars
```

and the systems at the end of the file:

```luau
local untilNextStar = STAR_DELAY

-- A new star every STAR_DELAY seconds, somewhere on the screen, while there are fewer than MAX_STARS.
engine.ecs.system("game.SpawnStars", {
	phase = "FixedUpdate",
	query = { with = { "game.Star" } },
	run = function(ctx)
		untilNextStar -= ctx.time.fixedDelta
		if untilNextStar > 0 then
			return
		end
		untilNextStar = STAR_DELAY
		local count = 0
		for _ in ctx.query do
			count += 1
		end
		if count < MAX_STARS then
			local position = { x = math.random(40, SCREEN.x - 40), y = math.random(80, SCREEN.y - 40) }
			engine.capsule.spawn(ctx, "actors/star.actor", { ["game.Star"] = { position = position } })
		end
	end,
})

-- A ship that touches a star catches it: the star goes, and its player scores a point.
engine.ecs.system("game.CatchStars", {
	phase = "FixedUpdate",
	query = { read = { "game.Star" } },
	after = { "game.MovePlayers" },
	run = function(ctx)
		for star, starData in ctx.query do
			for _, ship in ships do
				local player = ctx:get(ship, "game.Player")
				local dx = player.position.x - starData.position.x
				local dy = player.position.y - starData.position.y
				if dx * dx + dy * dy < (SHIP_RADIUS + STAR_RADIUS) ^ 2 then
					player.score += 1
					ctx.commands:despawn(star)
					break -- one ship per star
				end
			end
		end
	end,
})
```

A system has one query, so `game.CatchStars` visits the stars and finds the ships in the list `game.MovePlayers`
filled. `ctx:get(ship, "game.Player")` reads a component of an entity the query did not give, and writing its
`score` sends it to the clients. `after = { "game.MovePlayers" }` makes the catch use this tick's positions.

On the client, the stars follow their position like the ships. Add to `scripts/client/main.luau`:

```luau
-- So do the stars.
engine.ecs.system("game.FollowStars", {
	phase = "Update",
	side = "client",
	query = { read = { "game.Star" }, write = { "aylo.Transform2D" } },
	after = { "game.FollowPlayers" }, -- both write transforms: say which goes first
	run = function(ctx)
		for _, star, transform in ctx.query do
			transform.position = star.position
		end
	end,
})
```

!!! warning "Two systems that write the same component must be ordered"
    Without `after = { "game.FollowPlayers" }`, the client refuses to start:
    `Systems of phase Update touch the same data with no order between them ... 'game.FollowPlayers' and
    'game.FollowStars' both use component 'aylo.Transform2D', one of them writing it`. Their result would depend on
    which runs first, so the engine asks you to say it.

Run it: stars appear one by one, and vanish when your ship touches them. Nothing shows the score yet: that is the next
step.

!!! note "Going further"
    - [Components](components.md#the-declaration): `everyChange`, `spawnOnly`, and where each component lives.
    - [Other entities](systems.md#other-entities): `ctx:get`, `ctx:has`, and the entity hierarchy.
    - [Two systems on the same data](systems.md#two-systems-on-the-same-data): the ordering rules.
    - [Physics](physics.md): real colliders and contact events, when distances are not enough.

## Step 6: The score, and a sound

The server already counts the stars in `game.Player.score`. Each client finds **its own** ship (the one whose
`net.Owner` is this client), writes the score in the text of the scene, and plays a sound when it goes up.

Copy a short sound into `assets/sounds/pickup.mp3` (the finished game has one). Then add to the top of
`scripts/client/main.luau`:

```luau
local pickup = engine.assets.sound("sounds/pickup.mp3")
```

and at its end:

```luau
-- This player's score, read by game.ShowScore.
local myScore = 0

-- Finds this player's ship, and plays the sound when its score goes up.
engine.ecs.system("game.TrackScore", {
	phase = "Update",
	side = "client",
	query = { read = { "game.Player", "net.Owner" } },
	run = function(ctx)
		local me = engine.net.localClient(ctx)
		for _, player, owner in ctx.query do
			if me.connected and owner.client == me.client then
				if player.score > myScore then
					engine.audio.play(ctx, pickup)
				end
				myScore = player.score
			end
		end
	end,
})

-- Writes the score in the corner of the screen.
engine.ecs.system("game.ShowScore", {
	phase = "Update",
	side = "client",
	query = { write = { "aylo.TextRenderer" }, with = { "game.ScoreText" } },
	after = { "game.TrackScore" },
	run = function(ctx)
		for _, text in ctx.query do
			text.text = `Stars: {myScore}`
		end
	end,
})
```

- `engine.assets.sound` loads the sound when the script loads and returns its id.
- `engine.net.localClient(ctx)` says which client this program is.
- `engine.audio.play(ctx, pickup)` plays it once.
- `game.ShowScore` finds the score text by its tag, `game.ScoreText`, and runs after `game.TrackScore`, which it
  reads from.

Run it and catch a star: the counter goes up, with a sound. With two players, each sees their own score.

!!! note "Going further"
    - [Audio](audio.md): playing sounds and music, volumes, sounds placed in the world.
    - [Setup forms](setup-forms.md#engineassets): loading textures, fonts and sounds with options.
    - [User interface](ui.md): menus and HUDs with buttons and layouts.
    - [States](states.md): rounds, a menu, a game over screen.

## Step 7: Make the stars spin with a Behaviour

A **Behaviour** is a script you attach to entities, with its own fields and hooks such as `onUpdate`, run for each
entity that has it. A file in `scripts/behaviours/` runs by itself, with no `require`. Create
`scripts/behaviours/Spin.luau`:

```luau
-- Turns its entity on itself: the stars spin (assets/actors/star.actor). Only for the show, so only on the clients.

local Spin = engine.behaviour("game.Spin", {
	fields = { speed = "f32" },
	defaults = { speed = 3 }, -- radians per second
	side = "client",
})

function Spin:onUpdate(dt)
	local transform = self:getComponent("aylo.Transform2D")
	transform.rotation += self.speed * dt
end

return Spin
```

Give it to the star, in `assets/actors/star.actor`, under `game.Star = {}`:

```
game.Spin = {}
```

The Behaviour writes the star's `aylo.Transform2D`, like `game.FollowStars`: order them. Its hook is the system
`game.Spin.onUpdate`, so add this line to `game.FollowStars`, under its `after`:

```luau
	before = { "game.Spin.onUpdate" }, -- the Behaviour turns the stars: it writes their transform too
```

Run it: the stars turn. Try `game.Spin = { speed = 8 }` in the actor.

!!! note "Going further"
    - [Behaviours](behaviours.md): every hook, `self`, and what a Behaviour is made of.
    - [The Behaviours folder](modules.md#the-behaviours-folder): how its files run.

## Step 8: Open it in the editor

The editor shows your game in a window of panels: your scenes to edit, and the game to play, both sides in one
process, with you as its only player. Tell it which scene to open, in `project.luau`:

```luau
engine.settings.editor.scene = "scenes/main.scene"
```

and start it:

```sh
aylo-engine/editor/aylo-editor star_catcher/game
```

- **Edit.** Click `Title` in the Hierarchy, change its colour or its text in the Inspector, and save with Ctrl+S: the
  file `scenes/main.scene` is written.
- **Play.** Press **Play**, click in the Game panel, and play with the keys. **Stop** puts the scene back as it was.
- **Change the code while it runs.** The editor reloads your files when you save them. While it plays, change
  `SHIP_SPEED` in `scripts/server/main.luau` and save: the ship goes faster at once, and the stars and the score stay.
  Change a colour in `actors/star.actor` and save: every star takes it.

!!! note "Going further"
    - [Editor](editor.md): every panel, editing actors alone, the console, exporting from the editor.
    - [Hot reload](hot-reload.md): what reloads in place, and what restarts the game.
    - [Reading and writing capsule files](capsule-files.md): what the editor writes when you save.

## Step 9: Ship it

`aylo-export` makes the folder your players download: your game in one file, `game.pak`, and only the parts of the
engine it uses.

```sh
aylo-engine/tools/aylo-export star_catcher/game exports
```

It prints `Exported to exports/star_catcher (...)` and the libraries it kept. Zip `exports/star_catcher/` and publish
it: a player runs `play.sh` (`play.bat` on Windows), and you run the server with `./play.sh --server`. A player on
another machine joins with `./play.sh --host <the server's address>`, since your `project.luau` reads
`engine.args.host`.

!!! note "Going further"
    - [Shipping your game](shipping.md): the export, what your players need, signing native plugins.
    - [Networking](networking.md#security): pinning your server's identity before you put it on the Internet.
    - [Accessibility](accessibility.md): making your game playable by everyone.

## Where to go next

You have used most of what a game is made of. Make Star Catcher yours, then pick what your next game needs:

| You want | Read |
|---|---|
| Images and animations instead of shapes | [Drawing in 2D](drawing-2d.md), [Setup forms](assets.md#atlases) |
| Walls, bodies that push and bounce, ray casts | [Physics](physics.md) |
| A menu, rounds, a game over screen | [User interface](ui.md), [States](states.md) |
| Your own messages between server and clients | [Networking](networking.md#your-own-messages) |
| Sparks, smoke, glow | [Particles](particles.md), [Post-processing](post-processing.md) |
| A 3D world, models and lights | [2D and 3D](3d.md), [Lights](lights.md), [Materials](materials.md) |
| Saving high scores, an online leaderboard | [Persistence](persistence.md), [HTTP](http.md) |
| Your scripts split into many files | [Modules and `require`](modules.md) |
| A complete game to read | [The AYLO Duel walkthrough](duel-walkthrough.md), in 3D [the Atelier walkthrough](atelier-walkthrough.md) and [the Workshop walkthrough](workshop-walkthrough.md) |
