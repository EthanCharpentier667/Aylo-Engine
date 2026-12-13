# Audio

Audio plays your game's sounds and music: a shot, a footstep that follows its entity, a track that crossfades into the
next, a sound placed in a 3D world. You load sounds once, then play them by sending an event, attaching a component or
making a call. Everything audio runs on the client; a server skips it and still gives your scripts the sound ids.

Turn it on by listing `aylo.audio` in `project.luau`, on the client:

```luau
if engine.isClient then
	engine.settings.plugins = { "aylo.graphics", "aylo.Sprite", "aylo.SpriteDraw", "aylo.audio" }
end
```

## A first sound

```luau
local laser = engine.assets.sound("sounds/laser.mp3")

engine.ecs.system("game.Pew", {
	phase = "Update",
	side = "client",
	run = function(ctx)
		if engine.input.read(ctx, "shoot").pressed then
			engine.audio.play(ctx, laser, { volume = 0.8, pitch = 1 + math.random() * 0.1 })
		end
	end,
})
```

`engine.audio.play(ctx, sound, options)` plays a sound once and returns its **voice id**, to change or stop that sound
later. You can also write the sound's path where its id goes (`engine.audio.play(ctx, "sounds/laser.mp3")`): the engine
loads it the first time (see [Assets](assets.md#naming-an-asset-by-its-path)).

The engine plays WAV, OGG Vorbis, MP3 and FLAC files. Load music with `{ stream = true }` (or an
[import file](assets.md#import-files)), so it is decoded while it plays instead of all at once.

## Three ways to play

| Way | For | How |
|---|---|---|
| `engine.audio.play(ctx, sound, options)` | a one-shot you may want to change or stop: a shot, a jingle, a scheduled beat | the form of the call `aylo.audio.playSound`; returns the voice id |
| The `aylo.AudioSource` component | a sound that belongs to an entity: an engine hum, a fire crackling, a capsule's music | plays while the component is there, stops when it or the entity goes |
| The `aylo.PlayMusic` event | the game's music | crossfades from the current track, loops on the music bus |

`engine.audio.play` takes `bus` (`"effects"`, the default, or `"music"`), `volume` (1), `pitch` (1, the playback
speed), `position` (a 2D point, panned from the listener), `loop` (false), `startAt` (0, seconds of the audio clock) and
`lowpass` (0, a cutoff in Hz). The voice id goes to `aylo.audio.setVolume`, `aylo.audio.setFilter` and
`aylo.audio.stopVoice` (see the [calls](engine-calls.md#audio)).

### `aylo.AudioSource`

| Field | Type | Default | Meaning |
|---|---|---|---|
| `sound` | asset | none | The sound: its path or an id from `engine.assets.sound` |
| `bus` | name | `"effects"` | `"effects"` or `"music"`; read when the sound starts |
| `volume` | `f32` | `1` | Linear gain, applied at once when you change it |
| `pitch` | `f32` | `1` | Playback speed, applied at once |
| `loop` | `bool` | `false` | Plays until the component goes; read when the sound starts |
| `spatial` | `bool` | `true` | Panned from the entity's `aylo.Transform2D` relative to the listener; `false` plays it centred |

The sound starts once it is loaded. A new `sound` restarts it; a source that does not loop plays once and does not
start again while the component stays. A capsule can hold it, with the sound named by path:

```
aylo.AudioSource = { sound = "music/arena.ogg", bus = music, loop = true }
```

### Music

Send `aylo.PlayMusic` to change the track, and `aylo.StopMusic` to end it:

| Event | Fields |
|---|---|
| `aylo.PlayMusic` | `sound`, `crossfade` (seconds, default `1`) |
| `aylo.StopMusic` | `fadeOut` (seconds, default `1`) |

```luau
local theme = engine.assets.sound("music/theme.ogg", { stream = true })
local started = false

engine.ecs.system("game.Music", {
	phase = "Update",
	side = "client",
	events = { send = { "aylo.PlayMusic" } },
	run = function(ctx)
		if not started then
			started = true
			ctx.events.send("aylo.PlayMusic", { sound = theme, crossfade = 2 })
		end
	end,
})
```

Every `aylo.PlayMusic` starts its track again, even the one already playing: send it once, when the music should
change (on entering a [state](states.md), for example), not every frame. A track not loaded yet starts as soon as it
is; a later `PlayMusic` or `StopMusic` replaces one still waiting.

## The listener

Sounds are heard from the entity that has an `aylo.AudioListener` (no fields), usually the camera. In 2D, a sound with a
position is panned left or right from the listener's `aylo.Transform2D`: fully to one side at `audio.panDistance`
world units (400 by default). Without a listener, nothing is panned. In 3D, the listener is its `aylo.Transform3D`
(see [Sound in 3D](#sound-in-3d)).

```luau
ctx.commands:spawn({
	["aylo.Transform2D"] = {},
	["aylo.Camera2D"] = {},
	["aylo.AudioListener"] = {},
})
```

## Volumes

The `aylo.AudioVolumes` resource holds the volumes of the whole game, linear gains where `1` is unchanged:

| Field | Default | Applies to |
|---|---|---|
| `master` | `1` | everything, on top of the bus volumes |
| `music` | `1` | the `"music"` bus |
| `effects` | `1` | the `"effects"` bus |

They start from `audio.volume.master`, `.music` and `.effects` in [Project settings](project-settings.md). A settings
menu writes the resource from a client system (`resources = { write = { "aylo.AudioVolumes" } }`), and the change is
heard in the same frame. Save the player's choice with [Persistence](persistence.md).

## Is the sound there?

`loadSound` always returns an id, even for a file that is missing: the sound is then silent, and nothing else tells
you. `aylo.audio.soundInfo` tells you. It reads the file's header (it does not wait for the sound to load, and does not
need a sound card), so you can call it right after `loadSound`, at the top level of a file:

```luau
local kick = engine.call("aylo.audio.loadSound", { path = "music/kick_loop.wav" })
local info = engine.call("aylo.audio.soundInfo", { sound = kick })
if not info.ok then
	print(`[music] kick_loop cannot play: {info.error}`)
elseif info.sampleRate ~= 44100 or info.frames ~= 705600 then
	print(`[music] kick_loop is {info.frames} frames at {info.sampleRate} Hz, not 705600 at 44100 Hz`)
end
```

| Field | Type | What it is |
|---|---|---|
| `ok` | boolean | `true` if the file is there and is a sound the engine plays |
| `error` | string | why not, when `ok` is `false`; `""` otherwise |
| `sampleRate` | number | the file's frames per second (44100, 48000...) |
| `channels` | number | 1 for mono, 2 for stereo |
| `frames` | number | the file's length in frames (samples per channel): the exact count, to compare with one you stored |
| `seconds` | number | `frames / sampleRate` |

When `ok` is `false`, the four numbers are `0`. The `error` is one of:

- `file not found: music/kick_loop.wav` for a missing file;
- the file's path and what is wrong with it, for a file the engine cannot play, such as
  `notes.txt: not a sound file the engine decodes (WAV, OGG Vorbis, MP3, FLAC)` or
  `music/theme.ogg: an Ogg Opus file, which the engine does not decode (use Ogg Vorbis)`;
- the audio device's own reason, once it tried to load the sound and failed;
- `unknown sound: load it with aylo.audio.loadSound first` for a sound never loaded.

The numbers are the file's own, before the sound card converts it: a 44100 Hz file says 44100 even on a 48000 Hz
output. They are the length the engine plays: for an MP3, the silence the encoder adds at the start and the end is not
counted when the file says how long it is (a LAME tag, which most encoders write). Where every sample counts (music
cut in loops), prefer WAV, OGG Vorbis or FLAC, whose length is exact. A file cut short (a broken download) gives a
length that may be a little off. The answer is read once, then kept: a file changed on disk later is not read again.

## Scheduled playback

`playSound` returns a voice id. Keep it to change or stop that one sound later. `startAt` is a time on the clock
`aylo.audio.getTime` reads, so you schedule a sound relative to "now":

```luau
local kick = engine.call("aylo.audio.loadSound", { path = "kick.wav" })
local voice = 0

engine.ecs.system("game.Beat", {
	phase = "Update",
	side = "client",
	query = {},
	calls = { "aylo.audio.getTime", "aylo.audio.playSound", "aylo.audio.setVolume", "aylo.audio.setFilter" },
	run = function(ctx)
		if voice == 0 then
			local now = ctx.call("aylo.audio.getTime", {})
			voice = ctx.call("aylo.audio.playSound", { sound = kick, startAt = now + 0.5, loop = true })
		else
			ctx.call("aylo.audio.setVolume", { voice = voice, volume = 0.4 })
			ctx.call("aylo.audio.setFilter", { voice = voice, lowpass = 800 })
		end
	end,
})
```

To stop it, call `aylo.audio.stopVoice` with `{ voice = voice, fadeOut = 0.25 }`.

- Voices given the same `startAt` start on the same audio sample, so stems stay locked together.
- A `startAt` of 0, or a time already past, starts the voice at once.
- `loop = true` plays until you call `stopVoice`.
- The clock is the local audio device's, in seconds. It is 0 before the first frame. It is not the server's clock:
  mapping the two is up to the game.
- A sound scheduled at a time on that clock is **heard a little later**: the audio device fills a buffer before the
  speaker plays it, often 10 to 40 ms depending on the system. `aylo.audio.getOutputLatency` gives that delay, in
  seconds. To have a sound heard at a moment you know on another clock (a beat on the screen, the server's time),
  schedule it that much earlier:

  ```luau
  local music = engine.call("aylo.audio.loadSound", { path = "music/track.ogg", stream = true })
  local started = false

  engine.ecs.system("game.StartMusic", {
  	phase = "Update",
  	side = "client",
  	query = {},
  	calls = { "aylo.audio.getTime", "aylo.audio.getOutputLatency", "aylo.audio.playSound" },
  	run = function(ctx)
  		if started then
  			return
  		end
  		started = true
  		local due = 2 -- heard 2 seconds from now
  		local now = ctx.call("aylo.audio.getTime", {})
  		local latency = ctx.call("aylo.audio.getOutputLatency", {})
  		ctx.call("aylo.audio.playSound", { sound = music, bus = "music", startAt = now + due - latency })
  	end,
  })
  ```

  It is an estimate of the device's buffer, not exact to the sample: a constant offset is what it corrects. It can
  change when the system switches to another output (headphones plugged in), so read it each time you schedule,
  not once at start. It is `0` where nothing is heard (the `"null"` backend, a server).
- `setVolume`, `setFilter` and `stopVoice` on a voice that ended, was stopped, or whose sound was not loaded do
  nothing and raise no error.
- A sound starts at the end of the frame, so call `loadSound` early (at the top level of a file), not just before
  `playSound`.

## When a sound ends

The `aylo.SoundFinished` event tells you that a voice you started has ended: a splash screen that waits for its jingle,
a dialogue line before the next one, a countdown beep before the race starts. Read it in a client system and compare
its `voice` with the id `playSound` gave you:

```luau
local jingle = engine.call("aylo.audio.loadSound", { path = "jingle.wav" })
local voice = nil

engine.ecs.system("game.Splash", {
	phase = "Update",
	side = "client",
	events = { read = { "aylo.SoundFinished" } },
	calls = { "aylo.audio.playSound" },
	run = function(ctx)
		if voice == nil then
			voice = ctx.call("aylo.audio.playSound", { sound = jingle })
		end
		for finished in ctx.events.read("aylo.SoundFinished") do
			if finished.voice == voice then
				print("the jingle is over: show the menu")
			end
		end
	end,
})
```

| Field | Type | Meaning |
|---|---|---|
| `voice` | `u32` | the id `aylo.audio.playSound` or `playSound3D` gave |
| `sound` | `assetId` | the sound it played |

- It is sent **once** per voice, on the client, at the end of the frame the voice ended in, so your system reads it in
  the next frame.
- It is sent for a voice that played to its end, and also for one that **could not play** (its sound was not loaded,
  or no voice was free) or whose sound was unloaded. A script that waits for the end never waits forever.
- It is **not** sent for a voice you stopped with `aylo.audio.stopVoice`: you already know it ended. A voice with
  `loop = true` never ends on its own.
- Only the voices of `playSound` and `playSound3D` have it. Music (`aylo.PlayMusic`) and `aylo.AudioSource` voices do
  not.

## Sound in 3D

In a 3D game, a sound plays from a place in the world: `aylo.audio.playSound3D` takes a 3D `position` (a Luau `vector`
or a table `{ x, y, z }`, in metres, Y up). The player hears it from the **3D listener**: on the left or the right, and
quieter the further it is.

The 3D listener is your camera. Give the camera entity an `aylo.AudioListener` next to its `aylo.Transform3D`, and it
hears from where it is and where it faces, with nothing else to do:

```luau
ctx.commands:spawn({
	["aylo.Transform3D"] = { position = vector.create(0, 1.7, 0) },
	["aylo.Camera3D"] = {},
	["aylo.AudioListener"] = {},
})
```

Or set it yourself, every frame, with `aylo.audio.setListener3D`. Once called, it wins over the entity: use one or the
other.

```luau
local hit = engine.call("aylo.audio.loadSound", { path = "sounds/hit.wav" })

engine.ecs.system("game.Ears", {
	phase = "Update",
	side = "client",
	query = { read = { "aylo.Transform3D" }, with = { "aylo.Camera3D" } },
	calls = { "aylo.audio.setListener3D", "aylo.audio.playSound3D" },
	run = function(ctx)
		for _, eye in ctx.query do
			ctx.call("aylo.audio.setListener3D", { position = eye.position, rotation = eye.rotation })
		end
		-- a hit 4 m to the right of the world's origin, heard from the camera
		ctx.call("aylo.audio.playSound3D", {
			sound = hit, position = vector.create(4, 0, 0), minDistance = 2, maxDistance = 40,
		})
	end,
})
```

- **Pan.** A sound on the listener's right plays in the right ear, on its left in the left ear, in front of or behind
  it in both. The listener looks along -Z with +X on its right, as a camera.
- **Distance.** Closer than `minDistance`, the sound plays at its `volume`. Further, its volume is divided by the
  distance: twice `minDistance` away, it is at half; four times, a quarter. It stops getting quieter at `maxDistance`.
  With `minDistance = 2` and `maxDistance = 40`, a sound 40 m away (or more) plays at 5% of its volume.
- **It follows the listener.** While the sound plays, its pan and volume are worked out again every frame, so it stays
  at its place in the world when the player turns or walks. The sound itself does not move.
- **Without a 3D listener** (no call, and no `aylo.AudioListener` with a `Transform3D`), a 3D sound plays centred at its
  full volume. A 2D `aylo.AudioListener` (with a `Transform2D`) only hears `playSound`.
- `setVolume`, `setFilter` and `stopVoice` work on its voice id as on `playSound`'s; `setVolume` sets its volume before
  the distance.
- `playSound3D` raises `aylo.audio.playSound3D: the distances must be 0 < minDistance <= maxDistance` for distances that
  cannot be.

## Settings

| Key | Default | Meaning |
|---|---|---|
| `audio.backend` | `"miniaudio"` | `"miniaudio"`, or `"null"`: silent, for tests and machines with no sound card |
| `audio.required` | `false` | if the device cannot open: `false` falls back to `"null"`, `true` stops the start with an error |
| `audio.maxVoices` | `64` | sounds playing at once; beyond that the oldest effect is stolen |
| `audio.volume.master`, `.music`, `.effects` | `1` | the starting [volumes](#volumes) |
| `audio.panDistance` | `400` | world units from the listener at which a 2D sound is fully left or right |

## Pitfalls

- **Load early.** A sound loads at the end of the frame that asks for it. Load it at the top level of a file with
  `engine.assets.sound`. A one-shot played before its sound is loaded is dropped, not delayed (a late shot is worse
  than none): a sound named by path for the first time in a system is only heard the next time you play it.
- **A missing file is silent.** Check it with `aylo.audio.soundInfo` (see [Is the sound there?](#is-the-sound-there)).
- **Client only.** A server system cannot play a sound. To play one for an event the server decides (a hit, a goal),
  replicate the fact and play the sound in a client system, or put an `aylo.AudioSource` in the capsule the server
  spawns.
- **An unknown bus** is an error: `Unknown bus 'x' (expected 'effects' or 'music')`.
- **Waiting for the end of a sound?** Read `aylo.SoundFinished` (see [When a sound ends](#when-a-sound-ends)); do not
  guess with a timer from `soundInfo`'s `seconds`, which a `pitch` changes.

## See also

- [Engine calls](engine-calls.md#audio): every `aylo.audio.*` call and its arguments.
- [Assets](assets.md): loading by path and import files.
- [Capsules](capsules.md): sounds in actors and scenes.
- [2D and 3D](3d.md): cameras and the 3D world.
