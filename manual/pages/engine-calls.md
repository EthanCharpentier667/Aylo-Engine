# Engine calls

Plain components cover most of a game. An engine call is for what data cannot express: loading an asset, binding an
input, playing a sound, asking the physics a question. It is a function the engine gives to scripts, with a name
`aylo.<feature>.<verb>`, called with a table of arguments.

The calls a game makes the most have a **form**, a function that makes the call for you and checks its arguments:
`engine.input.read(ctx, "jump")` for `ctx.call("aylo.input.read", { action = "jump" })`, `engine.audio.play(ctx, sound)`
for `aylo.audio.playSound`. Use the forms where they exist (see
[Forms you use in a system](setup-forms.md#forms-you-use-in-a-system)); this page is what is underneath, and the
reference of every call.

```luau
-- while the script loads (top level of a file)
local sound = engine.call("aylo.audio.loadSound", { path = "laser.mp3" })

-- in a system
engine.ecs.system("game.Pew", {
	phase = "Update",
	side = "client",
	query = {},
	run = function(ctx)
		ctx.call("aylo.audio.playSound", { sound = sound, volume = 0.9 })
	end,
})
```

- Arguments you leave out keep their defaults. An `assetId` argument accepts a path, and the engine loads that file
  ([Naming an asset by its path](assets.md#naming-an-asset-by-its-path)).
- A text argument or result is a Luau string. Short names (a sound, an action) hold 255 bytes at most and a longer
  one is cut; a call that takes or gives a long text (a prompt, a request, a reply) takes it whole, at any length,
  as its table says. A list argument is a Luau array.
- A result of one field is returned as that value, a result of several as a table, a call with no result returns
  nothing.
- A system may list the calls it makes under `calls`: an unknown name there is refused when the script loads, except
  in a system that does not run on that side (a client system may list a call that only the client has). A call it
  does not list is found the first time it is made (see [What a system uses](systems.md#what-a-system-uses)); an
  unknown one is then a Luau error, `unknown engine call 'x' (system 'y')`.
- A client system cannot make a call that writes replicated or server-only components: it is a Luau error naming the
  call and the component.
- An unknown name, a wrong argument or a failing call is a Luau error that names the call.
- A call exists only where its feature is: a server has no textures or sounds. The [setup forms](setup-forms.md) hide
  this for assets.

## The calls

### Sprites

An atlas is made with one call and filled by name with the others.

| Call | Arguments | Result |
|---|---|---|
| `aylo.sprite.loadAtlas` | `path` (an Aseprite or TexturePacker JSON) | the atlas id |
| `aylo.sprite.createAtlas` | `name`, `texture`, and for a grid `frameSize`, `count`, `spacing` | the atlas id |
| `aylo.sprite.addFrame` | `atlas`, `position`, `size` | the frame's index |
| `aylo.sprite.addAnimation` | `atlas`, `name`, `frameDuration`, `direction`, a range of frames | nothing |

Prefer the `engine.assets.atlas` form, which makes these calls from one table.

### Textures, fonts, maps

| Call | Arguments | Result |
|---|---|---|
| `aylo.backend.loadTexture` | `path` | the texture id |
| `aylo.text.loadFont` | `path` (a font atlas JSON) | the font id |
| `aylo.tilemap.load` | `path` (a Tiled `.tmj`) | the map id |
| `aylo.tilemap.spawn` | `map`, `position`, `scale`, `firstDrawLayer` | how many layers it spawned |

Texts are spawned as components:

```luau
ctx.commands:spawn({
	["aylo.Transform2D"] = { position = { x = 400, y = 12 } },
	["aylo.TextRenderer"] = { text = "Player 1", font = font, size = 22, anchor = { x = 0.5, y = 0 } },
})
```

### Audio

| Call | Arguments | Result |
|---|---|---|
| `aylo.audio.loadSound` | `path`, `stream` (decode while playing, for music) | the sound id |
| `aylo.audio.soundInfo` | `sound` (an id from `loadSound`, or its path) | `{ ok, error, sampleRate, channels, frames, seconds }`: whether the file is there and plays, and how long it is (see [below](audio.md#is-the-sound-there)) |
| `aylo.audio.playSound` | `sound`, `bus` (`"effects"` or `"music"`, default `"effects"`), `volume` (1), `pitch` (1), `position` (a 2D table `{ x, y }`, in world units), `loop` (false), `startAt` (0, seconds), `lowpass` (0, Hz) | the voice id (a number, never 0) |
| `aylo.audio.playSound3D` | `sound`, `bus`, `volume`, `pitch`, `position` (a 3D point, in metres), `minDistance` (1), `maxDistance` (50), `loop`, `startAt`, `lowpass`, the defaults of `playSound` | the voice id |
| `aylo.audio.setListener3D` | `position` (a 3D point), `rotation` (a quaternion, none by default) | nothing |
| `aylo.audio.getTime` | none | the audio clock, in seconds |
| `aylo.audio.getOutputLatency` | none | how long a sound takes from that clock to the speaker, in seconds (`0` on the `"null"` backend and on a server) |
| `aylo.audio.setVolume` | `voice`, `volume` (linear gain, 1 = unchanged) | nothing |
| `aylo.audio.setFilter` | `voice`, `lowpass` (cutoff in Hz, 0 removes the filter) | nothing |
| `aylo.audio.stopVoice` | `voice`, `fadeOut` (seconds, 0 = at once) | nothing |

All audio calls run on the client only. `playSound`'s `position` is a 2D point `{ x, y }` in world units, panned left
or right from the `aylo.AudioListener` entity's `Transform2D` (see `audio.panDistance` in
[Project settings](project-settings.md)); left out, the sound plays centred. For a 3D game, use `playSound3D` (below). An unknown `bus` raises
`Unknown bus 'x' (expected 'effects' or 'music')`. Music is started by sending the `aylo.PlayMusic` event
(`{ sound, crossfade }`), and stopped with `aylo.StopMusic`. When a voice of `playSound` or `playSound3D` ends
on its own, the `aylo.SoundFinished` event (`{ voice, sound }`) says so, see
[When a sound ends](audio.md#when-a-sound-ends).

How to check that a sound loaded, schedule sounds on the audio clock, and place them in 3D: see [Audio](audio.md).

### Input

Controls are named with text: a key without its prefix (`"W"`, `"Space"`, `"Up"`, `"LeftShift"`), `"Mouse"` plus a
button (`"MouseLeft"`), `"MouseDeltaX"`, `"MouseScrollY"`, `"Gamepad"` plus a button or axis (`"GamepadSouth"`,
`"GamepadLeftX"`). Keys are physical positions named after the US layout, so WASD lands on ZQSD on a French keyboard.

| Call | Arguments | Result |
|---|---|---|
| `aylo.input.addAction` | `name`, `type` (`"button"`, `"axis"`, `"vector2"`) | nothing |
| `aylo.input.bind` | `action`, `control`, optional `scale` | nothing |
| `aylo.input.bindAxis` | `action`, `negative`, `positive` | nothing |
| `aylo.input.bindVector` | `action`, `up`, `down`, `left`, `right` or `x`, `y` | nothing |
| `aylo.input.read` | `action` | `{ value, held, pressed, released }` |

Prefer `engine.input.action`; the whole guide, with every control name, is [Input](input.md). To read an action on
the server, see [Networking](networking.md).

To capture the cursor for a mouse-look camera (`aylo.graphics.captureCursor`), see
[Input](input.md#capture-the-cursor-mouse-look).

### Physics

See [Physics](physics.md).

### Capsules

| Call | Arguments | Result |
|---|---|---|
| `aylo.capsule.spawn` | `capsule` (a path) | the root entity |
| `aylo.capsule.load` | `capsule` (a path): switches levels | the root entity |
| `aylo.capsule.reload` | `root` | `true` if it was a capsule's root |

See [Capsules](capsules.md).

### Replication

| Call | Where | What |
|---|---|---|
| `aylo.replication.addInput` | both | declares a network input (made for you by `engine.input.action`) |
| `aylo.replication.readInput` | server | the input of a player's action (`held`, `pressed`, `released`, `axis`, `vector`, and `clientTime`, untrusted), see [Networking](networking.md) |
| `aylo.net.serverTime` | both | `{ synced, time }`: the server clock, in seconds (estimated on a client), see [Server time and RTT](networking.md#server-time-and-rtt) |
| `aylo.net.rtt` | server | `{ client }` gives `{ connected, rtt }`: the smoothed round-trip time to that client, in seconds |
| `aylo.replication.localClient` | client | `{ connected, client, status, reason }`: whether the server gave this client its id, the id (as `net.Owner` and `net.ClientConnected` carry it), where the connection stands and why the last one ended, see [Connecting from a menu](networking.md#connecting-from-a-menu) |
| `aylo.replication.connect` | client | `{ host, port }`, both optional: starts a new connection, leaving the current one; nothing in a standalone run |
| `aylo.replication.disconnect` | client | `{}`: leaves the server politely; nothing in a standalone run |

### HTTP

Server side, with `aylo.Http` added. Prefer `engine.http.request`, see [HTTP](http.md).

| Call | Arguments | Result |
|---|---|---|
| `aylo.http.request` | `url`, `method` (`"GET"`), `headers` (`Name: value` lines), `body`, `timeout` | the request's id; its response comes as `aylo.HttpResponse` |
| `aylo.http.cancel` | `request` | `true`, or `false` when it had already ended |

### States

On both sides, in every game. See [States](states.md).

| Call | Arguments | Result |
|---|---|---|
| `aylo.state.get` | `state` (a machine of `engine.ecs.state`) | its current value, `""` before its first frame |
| `aylo.state.set` | `state`, `value` | nothing; the machine changes at the next frame. On a client, an error for a machine declared with `replicate = true` |

### Models

| Call | Arguments | Result |
|---|---|---|
| `aylo.mesh.load` | `path` (a `.gltf`, `.glb`, `.fbx` or `.obj`) | the model's id; prefer the `engine.assets.mesh` form |
| `aylo.mesh.findPart` | `mesh`, `name` (the name of a part's material in the file) | the part's index from 1, for `aylo.MeshRenderer.materials`; 0 when no part has that name, or until the file is read. Client only: see [Several materials on one model](materials.md#several-materials-on-one-model) |

### Animation

On both sides, with `aylo.Animation`. See [Animation](animation.md).

| Call | Arguments | Result |
|---|---|---|
| `aylo.animation.load` | `path` (a `.gltf`, `.glb` or `.fbx`) | `animations`, the file's id; prefer the `engine.assets.animations` form |
| `aylo.animation.clips` | `animations` | `names`, the names of its clips in the file's order, and `error`, why the file could not be read (`""` when it was); prefer `engine.animation.clips` |
| `aylo.animation.loadGraph` | `path` (a `.animgraph`) | `graph`, the file's id; prefer the `engine.assets.animgraph` form |

### Shaders and particles

The shader plugin has `engine.assets.shader` and `engine.assets.material` forms, see [Setup forms](setup-forms.md),
and the call `aylo.shader.setScreenMaterials` (`materials`, client), which sets the screen effects: see
[Post-processing](post-processing.md), and its form `engine.screenEffects`.

| Call | Arguments | Result |
|---|---|---|
| `aylo.shader.setMaterialRenderState` | `material`, and any of `cull`, `blend`, `depth` (names) and `depthBias`, `depthBiasSlope` (numbers) | the material; it replaces what the material changed of its 3D shader's render state before. Prefer the `renderState` key of `engine.assets.material`: see [How a 3D material is drawn](materials.md#how-a-3d-material-is-drawn) |
| `aylo.shader.setMaterialNextPass` | `material`, `nextPass` (another material, or none to remove it) | the material; see [Passes](materials.md#passes). Prefer the `nextPass` key of `engine.assets.material` |
| `aylo.shader.setInstanceValue` | `entity`, `material` (the one it is drawn with), `name` (an `instance uniform` of its shader), `x` (a number), or `x`, `y` (`z`, `w`) with `size` 2 to 4 for a vector | nothing; the value is used from the next frame. Client only: see [One value per drawing](materials.md#one-value-per-drawing) |

Particle effects have the `engine.assets.particle` form, see [Particles](particles.md). It is made of the calls
`aylo.particle.beginEffect`, `aylo.particle.addBurst`, `aylo.particle.addColorKey`, `aylo.particle.addCurveKey` and
`aylo.particle.addEffect` (client); use the form rather than the calls.
