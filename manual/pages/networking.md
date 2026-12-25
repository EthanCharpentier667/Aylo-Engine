# Networking

A networked game is one server and several clients, all running the same scripts. You do not write sockets or
messages: you decide **which side owns what**, and the engine replicates the rest.

## The model

- **The server is authoritative.** It runs the gameplay and owns the truth. A client never writes replicated data.
- **Clients draw and send inputs.** A client's only way to affect the game is its input actions; the server reads them
  and decides.
- **Replication copies data from the server to the clients.** A component declared with `replication = "everyChange"`
  or `"spawnOnly"` (see [Components](components.md)) appears on the clients, with its entity, and is updated. The
  server sends each client only what changed since the last update that client received, so a component that does not
  change costs nothing after its first send.
- **A state the server owns is followed by the clients.** A [state machine](states.md#states-the-server-owns) declared
  with `replicate = true` (the phase of a match) is changed by the server only, and every client goes through the same
  changes.
- **Animations follow the server.** An animated entity's `aylo.Animator` on the server is summed up in a replicated
  `aylo.AnimatorSync` that each client's animator follows: drive the animation from server scripts, see
  [Animation](animation.md#which-side).
- **Events do not cross the network.** To tell the other side something lasting, put it in a replicated component (for
  example the duel's `game.Winner`, spawned by the server when a laser hits). For a moment or a request (a kick, a
  goal, a player picking a team), send [your own messages](#your-own-messages).

## Sides

Every component says where it exists (`presence`), and every system where it runs (`side`):

| | `server` | `client` | `both` |
|---|---|---|---|
| system `side` | gameplay (default) | presentation | identical simulation on both |
| component `presence` | `serverOnly` | `clientOnly` | `both` (default) |

Both sides declare the same components, and a client that declares different ones is refused when it connects. The
rule of thumb:

- the server spawns the entities that matter and writes their gameplay components;
- an actor the server spawns from a capsule brings its look with it: its sprite, sound and client nodes are in the
  file, and every client spawns them (see [Actors the server spawns](capsules.md#actors-the-server-spawns));
- a client system reacts to replicated entities (`added = {...}` finds the new ones) for what the file cannot say: a
  sprite that follows a replicated position, a text with a player's name.

## Players and presence

The engine raises two events on the server, read like any event:

```luau
engine.ecs.system("game.SpawnPlayers", {
	phase = "Update",
	side = "server",
	query = {},
	events = { read = { "net.ClientConnected" } },
	run = function(ctx)
		for joined in ctx.events.read("net.ClientConnected") do
			ctx.commands:spawn({
				["game.Ship"] = { player = 0 },
				["net.Owner"] = { client = joined.client },
				["net.PlayerInput"] = {},
			})
		end
	end,
})
```

`net.ClientDisconnected` has the same `client` field. `net.Owner { client }` ties an entity to a client and is
replicated, so a client can find its own entities; `net.PlayerInput` receives that client's inputs on the server. A
client learns its own id with `engine.net.localClient(ctx)` (the call `aylo.replication.localClient`), which returns
`{ connected, client, status, reason }` (see [Connecting from a menu](#connecting-from-a-menu)).

## Inputs

1. Declare the actions with `engine.input.action` in a file both sides load. The actions are part of the network
   layout; the client and the server must declare the same ones.
2. On a client, the engine fills the input it sends from the actions of the same names, one input each fixed tick
   (`FixedUpdate`), as the server applies one each tick. You write no input code.
3. On the server, read a player's action with `engine.input.read(ctx, entity, action)`, in a system that queries
   entities with `net.PlayerInput`:

```luau
local move = engine.input.read(ctx, entity, "move")
-- move.held, move.pressed, move.released, move.axis, move.vector
if move.vector.x > 0 then ... end
```

The form makes the engine call `aylo.replication.readInput` (`ctx.call("aylo.replication.readInput", { entity =
entity, action = "move" })` does the same). Without an entity, `engine.input.read(ctx, "move")` reads the action on this
machine instead, as a client or a single-player game does.

`pressed` is true on the tick the action went down. Order your system after `net.applyInputs`, which stores the tick's
inputs.

`clientTime` is the client's own estimate of the server clock (see [Server time and RTT](#server-time-and-rtt)) at the
moment it sampled that input, in seconds, or `0` if it had no estimate yet. It is set for every kind of action, so read
it from the action you care about (for example `fire`). It is **untrusted**: the client wrote it, and a cheating client
can write anything. The server never rejects an input for it, but turns a value that is not a finite number `>= 0`
into `0`. See [Security](#security).

## Smooth motion

The server sends its world many times a second, but not every frame: shown as it arrives, what the server moves jumps
from one update to the next. Declare the component that moves with `interpolate = true` and the clients show it
blended between the updates instead:

```luau
engine.ecs.component("game.Ship", {
	fields = { position = "vec2", angle = "f32", player = "u32" },
	replication = "everyChange",
	interpolate = true,
})
```

A client system that copies `game.Ship` into the `aylo.Transform2D` it draws (as the [quickstart](quickstart.md#step-4-move-the-ship)
does) then draws a ship that glides. Nothing else changes in your scripts: the server writes `game.Ship` as before, and
the client reads it as before.

What the client sees:

- **A little in the past.** Each client shows the world as it was two server updates ago (about 33 ms at the
  default 60 updates a second), plus however unevenly the updates reach it: on a steady link, close to nothing more;
  on a shaky one, more, at most 0.25 s in all. That leaves an update to blend towards even when one comes late.
- **Numbers and vectors blend**: the `f32`, `f64`, `vec2`, `vec3` and `vec4` fields. Every other field (`i32`, `bool`,
  `entity`, `string`...) changes at once, when the display reaches the update that changed it.
- **No guessing ahead.** When no newer update has come (the server went quiet, the link dropped), the value holds.
- **The server's own world is not touched**: the server, a standalone run and the editor's standalone Play see the
  values as written.

Pitfalls:

- `interpolate` needs a replicated component: `interpolate = true` with `replication = "none"` is the error
  `an interpolated component must be replicated`. `interpolate = 1` is the error `'interpolate' must be true or false`.
- **An angle that wraps** (from `3.1` to `-3.1`) blends the long way round, a turn the other way. Keep a replicated
  angle continuous (let it grow past `math.pi`) and wrap it when you use it.
- **A teleport glides** across the gap during one update. To jump, despawn the entity and spawn a new one, or keep
  the teleport out of the interpolated component.
- **The player's own entity is never blended.** The entity whose `net.Owner` is this client shows each update as it
  comes, so the player sees its own actions after one round trip, not the blending delay on top. Without
  [prediction](#prediction), it moves in steps of one update (60 a second by default, smooth enough for most games);
  with it, its client shows its prediction.

## Large worlds

Each update carries what changed since the last one a client received whole, so a level that stands still costs nothing
once it is there. You have nothing to split or resend yourself, but it helps to know what an update can hold:

| What | Limit | Past it |
|---|---|---|
| The changes sent to one client in one update | about 6 KB | the client gets the whole replicated world instead |
| The whole world, in one update | about 6 KB | it comes over several updates |
| The whole world | about 250 KB | the entities spawned last are missing on the clients |
| The replicated components of one entity | a little under 1000 bytes | that entity is missing on the clients |

A client that connects, or that missed too much, gets the whole world too. While it comes over several updates:

- the client sees nothing newer until it has it all: a world of 30 KB takes about 5 updates and a round trip, a tenth
  of a second. Lost messages are sent again;
- its entities appear a few at a time, and an `entity` field that refers to one still missing is empty until all
  are there.

So one big burst (a wave of 400 enemies, every tile that falls in the same tick) arrives a little late, and nothing
else happens. A world where more than 6 KB change **in every update** is another matter: its clients get the whole of
it over and over, and see it move a few times a second only. To stay below:

- replicate what the clients cannot work out: send the seed of a pattern or the tick it started at, not the position of
  each piece at every tick;
- split a component that mixes what moves with what never does: a component is sent whole when one of its fields
  changes;
- keep what only the server uses in components with `presence = "serverOnly"`.

When an entity or the end of the world is left out, the server writes it in its log, at most every 5 seconds:
`[replication] a snapshot lists 3000 of 3200 entities: the others do not fit in 255 parts of 1000 bytes`.

## Prediction

Without prediction, the player's own ship moves only when the server's update comes back: a round trip after the key,
which feels slow in an action game. With `predict = true` on the server system that moves a player from its input, the
client runs that same system on its own player at once, and corrects it when the server answers:

```luau
-- scripts/shared/movement.luau: required from the shared entry, so that both sides load it.
local SPEED = 200

engine.ecs.system("game.MoveShips", {
	phase = "FixedUpdate",
	side = "server",
	predict = true,
	after = { "net.applyInputs" },
	query = { write = { "game.Ship" }, with = { "net.PlayerInput" } },
	calls = { "aylo.replication.readInput" },
	run = function(ctx)
		for entity, ship in ctx.query do
			local move = engine.input.read(ctx, entity, "move").vector
			local step = SPEED * ctx.time.fixedDelta
			ship.position = { x = ship.position.x + move.x * step, y = ship.position.y - move.y * step }
		end
	end,
})
```

The server runs it as any server system, for every player. Each client runs it only on **its own player** (the
entity whose `net.Owner` is its client id, which the engine gives a `net.PlayerInput` on that client), once per input
it sends. When an update of the server arrives, the client puts every replicated component of its player back to the
server's values, then runs the system again for each input the server has not applied yet. When both sides ran the
same inputs (the usual case), the result is where the player already was, and nothing shows. When the server knew
something the client did not (another ship pushed it, it was stunned, inputs were lost on the way), the player jumps to
the server's answer.

What the system must follow:

- **Load it on both sides**: declare it in a script the shared entry (`scripts.main`, see
  [Project settings](project-settings.md#scripts)) requires, not in a server-only one, or the client has nothing to
  run.
- **`phase = "FixedUpdate"`, `side = "server"`**, and a `query` that asks for `net.PlayerInput` (in `read`, `write` or
  `with`): on a client, only its own player has one. Order it `after = { "net.applyInputs" }`, which gives the tick's
  input on every side.
- **Only movement.** The client runs it again and again for the same input: it must only write the player's own
  replicated components. Firing, damage, scores, spawns, sounds, events and packets go in a separate server system
  (a muzzle flash can play at once in a client system).
- **The same result on both sides**: use `ctx.time.fixedDelta`, never `math.random` or the clock. The axes the client
  predicts with are rounded as the server receives them, so the two compute the same numbers. Every call it makes must
  exist on a client too (`aylo.replication.readInput` does): the plugins it calls must be in the client's `plugins`.

Pitfalls:

- `predict = true` in another phase is the error `is predicted ('predict = true'): its 'phase' must be "FixedUpdate"`;
  with `side = "client"` or `"both"`, `its 'side' must be "server"`; without `net.PlayerInput` in the query (or only in
  `optionalRead`, `optionalWrite` or `without`), `its 'query' must ask for 'net.PlayerInput'`. `predict = 1` is
  `'predict' must be true or false`.
- **A correction snaps**: there is no fading of the difference yet. On a steady link it does not happen; on a link that
  loses inputs, the player jumps a little now and then.
- **A long silence stops it.** The client keeps at most 64 inputs the server has not confirmed, about a second at 60
  ticks a second. Past that, it stops predicting (the player stays still), and the next update puts it back on the
  server's values and starts again.
- A server, a standalone run and the editor's Play have no delay: the system runs there once a tick, as any other.

## Server time and RTT

A game that runs to a beat (a rhythm game, a timed round) needs every machine to agree on one clock: the server's.
Each client estimates it for you; you add nothing to `project.luau`.

| Call | Where | Arguments | Result |
|---|---|---|---|
| `aylo.net.serverTime` | both | none (`{}`) | `{ synced, time }`: `time` is the server clock now, in seconds. On the server it is the clock itself and `synced` is always `true`. On a client it is the estimate, and `synced` is `false` until the server has answered once since the connection (then `time` is `0`) |
| `aylo.net.rtt` | server | `client` (number, the id as `net.Owner` and `net.ClientConnected` carry it) | `{ connected, rtt }`: `connected` is `false` for a client that is not there (then `rtt` is `0`); `rtt` is the smoothed round-trip time to that client, in seconds |

`aylo.net.serverTime` exists on both sides, so a
`side = "both"` system can use it; `aylo.net.rtt` exists on the server only, so use it in a `side = "server"` system.
The server clock counts seconds from the moment the server first needed it (about when it started). It is not
`ctx.time.elapsed`: when the server and its clients must agree on a moment, read `aylo.net.serverTime` on both
sides.

```luau
engine.ecs.system("game.ShowBeat", {
	phase = "Update",
	side = "client",
	calls = { "aylo.net.serverTime" },
	run = function(ctx)
		local clock = ctx.call("aylo.net.serverTime", {})
		if not clock.synced then
			return
		end
		local beat = math.floor(clock.time / 0.5) -- one beat every half second of the server clock
	end,
})
```

The estimate is made from a short exchange of messages with the server, repeated about every second, and a delayed
packet does not move the clock. On a loopback connection it is within 5 milliseconds of the server's clock after about
two seconds. When a client connects again it forgets the old estimate: `synced` is `false` until it has a new one.

**Judging an action at the client's time.** The server can ask when a player pressed a button. `fire.clientTime` and
`aylo.net.serverTime` are on the same clock, so the server compares them directly. Bound the claim by the measured
round trip: an honest press reaches the server about half a round trip after the player made it, so a time in the
future, or much older than one round trip, is a cheat or a lost input.

```luau
engine.ecs.system("game.JudgeFire", {
	phase = "Update",
	side = "server",
	query = { read = { "net.Owner", "net.PlayerInput" } },
	calls = { "aylo.replication.readInput", "aylo.net.rtt", "aylo.net.serverTime" },
	run = function(ctx)
		local now = ctx.call("aylo.net.serverTime", {}).time
		for entity, owner in ctx.query do
			local fire = ctx.call("aylo.replication.readInput", { entity = entity, action = "fire" })
			if fire.pressed then
				local link = ctx.call("aylo.net.rtt", { client = owner.client })
				-- The press may be up to a round trip old, plus a little slack; never in the future.
				local oldest = now - link.rtt - 0.05
				local judgedAt = fire.clientTime
				if not link.connected or judgedAt > now or judgedAt < oldest then
					judgedAt = now -- not believable: judge it when it arrived
				end
				local beat = 0.5 -- one beat every half second of the server clock
				local offBeat = math.abs(judgedAt - math.floor(judgedAt / beat + 0.5) * beat)
				-- offBeat is how far from the nearest beat the press was, in seconds: score it as you like.
			end
		end
	end,
})
```

The margin (`0.05` here) and what to do with a time that is not believable are yours to choose: the engine measures,
your game decides.

In a standalone run or the editor, `aylo.net.serverTime` returns `synced = true` and the game's own clock
(`ctx.time.elapsed`), and `aylo.net.rtt` returns `{ connected = true, rtt = 0 }` for client 1 and `connected = false`
for any other.

## Your own messages

A packet is a message your scripts declare, send and read. Use one for what is not state: a client asking for
something (join a team, buy an item), or the server telling the clients that something happened (a kick, a goal) so
they can play a sound or spawn particles.

### Declaring a packet

Declare every packet in a file both sides load, while the scripts load (not inside a system). Both sides must declare
it alike: a message whose declaration differs on the other side is dropped.

```luau
engine.net.packet("game.Join", {
	direction = "toServer",
	channel = "reliable",
	fields = { { "team", "u8" }, { "name", "string", 16 } },
})
engine.net.packet("game.Goal", {
	direction = "toClients",
	channel = "reliable",
	fields = {
		{ name = "team", type = "u8" },
		{ name = "scorer", type = "string", maxLength = 16 },
		{ name = "ownGoal", type = "bool" },
	},
})
```

| Key | Value | Default |
|---|---|---|
| name (first argument) | identifiers separated by dots, at most 64 bytes, such as `game.Join` | required |
| `direction` | `"toServer"` (a client sends it) or `"toClients"` (the server sends it) | required |
| `channel` | `"reliable"` (arrives, in order) or `"unreliable"` (may be lost; for frequent, short-lived news) | `"reliable"` |
| `fields` | a list of `{ name, type, maxLength? }`, positional or by key, in the order they travel | required |

A field's name is an identifier (letters, digits and `_`, not starting with a digit), unique in the packet, and not
`sender`. Its type is one of:

| Type | Holds |
|---|---|
| `bool` | `true` or `false` |
| `u8`, `u16`, `u32` | a whole number from 0 to 255, 65 535, 4 294 967 295 |
| `i32` | a whole number from -2 147 483 648 to 2 147 483 647 |
| `f32` | a finite number |
| `string` | text of at most `maxLength` bytes (default 64, at most 1000) |

A packet has at most 32 fields, and its largest message must fit in 1000 bytes: shorten its strings if the declaration
says it does not.

### Sending

`engine.net.sendToServer(ctx, name, values)` sends a `toServer` packet from a client system that lists
`"aylo.net.sendToServer"` under `calls`. `engine.net.sendToClients(ctx, name, values, client?)` sends a `toClients`
packet from a server system that lists `"aylo.net.sendToClients"`, to every client or only to `client` (an id from
`net.ClientConnected` or a packet's `sender`). `values` is a table with every field of the packet.

```luau
engine.ecs.system("game.PickTeam", {
	phase = "Update",
	side = "client",
	query = {},
	events = { read = { "aylo.UiClicked" } },
	calls = { "aylo.net.sendToServer" },
	run = function(ctx)
		for click in ctx.events.read("aylo.UiClicked") do
			if click.action == "menu.red" then
				engine.net.sendToServer(ctx, "game.Join", { team = 1, name = "Alice" })
			end
		end
	end,
})
```

Both return `true` when the message left, and `false` when nobody could get it: a client not connected yet, or a
server with no client ready (or not that `client`), or whose reliable queue is full. An **unreliable** packet from a client is also refused by the
server until the client's first snapshot arrived; send it again until it returns `true`. Reliable packets need no
wait.

### Receiving

`engine.net.received(ctx)` returns the packets that arrived this frame, as a list of `{ name, sender, values }`:
`values` is a table of the fields, and `sender` is the client that sent it (on the server; `0` on a client). The
system lists `events = { read = { "net.PacketReceived" } }`. A packet arrives on the side its direction names, in
`PreUpdate`, so any later phase sees it.

```luau
engine.ecs.system("game.JoinTeams", {
	phase = "Update",
	side = "server",
	query = {},
	events = { read = { "net.PacketReceived" } },
	run = function(ctx)
		for _, packet in engine.net.received(ctx) do
			if packet.name == "game.Join" then
				print(`client {packet.sender} joins team {packet.values.team} as {packet.values.name}`)
			end
		end
	end,
})
```

Each system reads the packets for itself: two systems calling `engine.net.received` both get every packet. A system
gets the packets that travel toward its `side`; in a one-world [standalone game](#standalone-and-the-editor) that matters,
and a `side = "both"` system gets all of them.

!!! warning "The server decides"
    The engine checks a packet's **shape** (the fields, their types and ranges) and drops a malformed one before any
    script sees it. Whether the request is allowed (the team is not full, the player has the gold) is your rule: check
    it on the server, using `sender`, and clean what a client wrote (a name) before you store it.

Sending a packet that is not declared, the wrong way, or with a missing or wrong field is a script error naming the
packet and the field (`'game.Join.team' must be a number`, `Packet 'game.Goal' goes to the clients: this side cannot
send it`); nothing is sent.

## Running

```sh
./aylo-runtime --server my_game/game --port 4242
./aylo-runtime my_game/game --host 127.0.0.1 --port 4242
```

Set `network.port` and `network.host` in `project.luau` from `engine.args` (see [Project settings](project-settings.md)).
Bytes from the network never crash the server: a malformed message is dropped.

## Connecting from a menu

A client connects when it starts, to `network.host` and `network.port`. A game with a menu chooses when instead: set
`engine.settings.network.autoConnect = false` on the client, and connect from a system when the player picks "Play
online", or again after the server went away.

```luau
-- project.luau
if engine.isClient then
	engine.settings.network.autoConnect = false
end
```

```luau
engine.ecs.system("game.PlayOnline", {
	phase = "Update",
	side = "client",
	events = { read = { "aylo.UiClicked" } },
	calls = { "aylo.replication.connect", "aylo.replication.localClient" },
	run = function(ctx)
		for click in ctx.events.read("aylo.UiClicked") do
			if click.action == "menu.playOnline" then
				engine.net.connect(ctx) -- or engine.net.connect(ctx, { host = "192.168.1.20", port = 4242 })
			end
		end
		local me = engine.net.localClient(ctx)
		if me.status == "disconnected" then
			print("not connected: " .. me.reason)
		end
	end,
})
```

| Form | Call | What it does |
|---|---|---|
| `engine.net.connect(ctx, { host?, port? })` | `aylo.replication.connect` | starts a new connection; without `host` or `port`, the settings' (or the last connect's). The current connection is left, and what it left goes: its replicated entities, its snapshots, its packets |
| `engine.net.disconnect(ctx)` | `aylo.replication.disconnect` | leaves the server politely: the server raises `net.ClientDisconnected` at once. The replicated entities stay until the next connect |
| `engine.net.localClient(ctx)` | `aylo.replication.localClient` | `{ connected, client, status, reason }` |

`status` is where the connection stands:

| `status` | Meaning |
|---|---|
| `"idle"` | no connection yet (`autoConnect = false`, before the first connect) |
| `"connecting"` | the handshake is under way |
| `"connected"` | the server accepted this client; `connected` becomes `true` once it gave the id |
| `"disconnected"` | the last connection ended or never came up: `reason` says why |

`reason` is `""` while no connection ended, else one of: `"timeout"` (no answer: a wrong address, a closed port, a
server that stopped), `"left"` (this client called `disconnect`, or the server closed the connection politely),
`"kicked"`, `"serverShutdown"`, `"serverFull"`, `"versionMismatch"`, `"manifestMismatch"` (the server's game is not this
one: other components or inputs), `"sessionExpired"`, `"protocolError"`, `"overflow"`.

Pitfalls:

- `engine.net.connect` with a host that does not resolve, or a port above 65535, is a script error naming the call:
  `aylo.replication.connect: 'no.such.host' does not resolve to an address`. A host name is looked up while the frame
  waits: prefer an address (`"192.168.1.20"`) when you have one.
- These calls are for client systems. In a standalone run and the editor, there is no network: `localClient` is
  `{ connected = true, client = 1, status = "connected", reason = "" }`, and `connect` and `disconnect` do nothing.

## Security

Everything the server and a client send each other after they connect is **encrypted and authenticated**: no one
between them can read your packets, the snapshots or the inputs, or change them on the way. You have nothing to do
for that.

The server also guards itself against a broken or hostile client, with nothing to set:

- A client may send at most 500 datagrams a second (bursts of 100): the rest are dropped. One address may ask to
  connect 10 times a second. A normal client stays far below both, whatever its frame rate.
- A client that sends what it must not (a datagram that does not decode, an input it cannot have, a packet your schemas
  refuse) more than 20 times in 10 seconds is disconnected: the server sees `net.ClientDisconnected`, and the client's
  `engine.net.localClient(ctx).reason` is `"protocolError"` (see [Connecting from a menu](#connecting-from-a-menu)).

What you can add is **the server's identity**, so that a client talks to your server only and not to a machine that
poses as it. The server proves an identity, a key pair it keeps in a file; a client that knows its public key refuses
any other server:

```luau
-- project.luau
if engine.isServer then
	-- Outside the game folder: this file is the server's secret. Never ship it with the game.
	engine.settings.network.identityFile = engine.args.identity or "server-identity.key"
else
	-- Replace with the 64 hexadecimal digits the server printed (step 1 below).
	engine.settings.network.serverKey = "<the server's public key>"
end
```

1. Start the server once with `network.identityFile`. If the file does not exist, the server makes a new identity,
   writes it there (readable by its owner only) and prints `[Network] A new server identity was written to '…': keep
   it secret.`. Every start then prints `[Network] Server identity: <64 hexadecimal digits> (clients pin it with
   network.serverKey)`.
2. Copy those digits into `network.serverKey` on the client side.

| | Without `serverKey` | With `serverKey` |
|---|---|---|
| Traffic encrypted | yes | yes |
| Connects to | whoever answers the handshake | only the server that holds the identity |

A server without `network.identityFile` makes a new identity each time it starts, so no client can pin it: keep the
file for a server players connect to over the Internet.

!!! warning "The identity file is a secret"
    Whoever has it can pose as your server. Keep it out of the game folder (an exported game ships that folder to
    players), out of version control, and on the server's machine only. A relative path is read from the directory
    the server is started in.

Errors, at start: `Invalid setting 'network.identityFile': '…' does not hold a seed (64 hexadecimal digits)` when the
file exists but holds something else, and `Invalid setting 'network.serverKey': '…' is not a key (64 hexadecimal
digits)`. A client whose `serverKey` does not match the server never connects: it gives up after the handshake timeout
(5 s), as if the server did not answer. Clients and servers of engines from before encryption (protocol version 1) do
not talk to these ones.

## Standalone and the editor

The editor (`./aylo-editor my_game/game`) and a single-player run (`./aylo-runtime --standalone my_game/game`) have no
server program and no network: one world runs both sides. A networked game runs there **unchanged**; the engine plays the server with one local player:

- You are **client 1**. `net.ClientConnected { client = 1 }` is raised once when the game starts, so your server
  system spawns the player's entity as it does for a real client, with `net.Owner { client = 1 }`.
- `aylo.replication.localClient` returns `{ connected = true, client = 1, status = "connected", reason = "" }` at once;
  `aylo.replication.connect` and `aylo.replication.disconnect` do nothing.
- `aylo.net.serverTime` returns the game's own clock and `aylo.net.rtt` is `0`, see
  [Server time and RTT](#server-time-and-rtt).
- Your keyboard and gamepad are the input of the entity client 1 owns: `aylo.replication.readInput` gives the same
  held, pressed and released as on a server, in the same order (after `net.applyInputs`).
- Packets loop back inside the world, one frame later, checked like network ones (a wrong field is the same script
  error). `engine.net.sendToServer` arrives with `sender = 1`. `engine.net.sendToClients` arrives with `sender = 0`; it
  returns `false` for a `client` other than 1.
- **Each system gets only the packets toward its side.** A `side = "server"` system (the default) never sees a packet
  sent to the clients, and a `side = "client"` system never sees one sent to the server. A system with `side = "both"`
  gets every packet; tell them apart with `sender` (`0` is from the server). Over the network this is already the case,
  since a process only has its own side's packets.
- The engine's system names you can order against are the same as on a server. A `Startup` server system with
  `after = { "net.start" }` (where the server opens its socket) runs in the editor too; there, `net.start` has
  nothing to open and does nothing.
- A client system and a server system that use the same data run in one world: the server's goes first, so the client
  draws what the server did this frame. There is no disconnect event: the player stays until the game stops.

## Not available yet

- **Smoothing of corrections.** A [predicted](#prediction) player that the server corrects jumps to the server's
  answer; the difference does not fade over a few frames yet.
- A player name sent at connection. Until then, send a name in a packet of your own (the Haxball example's
  `game.Join`).
