# Assets

Assets are the files your game uses: images, sounds, fonts, maps, models, shaders, materials and capsules. They live
in the `assets/` folder of your game, next to `project.luau` and `scripts/`, and your scripts and capsules name them by
their path inside it. This page says which files the engine reads, the three ways to load them, and what happens when
one is missing.

```
mygame/game/
├── project.luau
├── scripts/
└── assets/
    ├── sprites/ship.png
    ├── sounds/laser.mp3
    ├── fonts/orbitron.json    and orbitron.png
    └── scenes/arena.scene
```

## The files the engine reads

| Kind | Files | Loaded by | Needs the plugin | Page |
|---|---|---|---|---|
| Image | `.png`, `.jpg`, `.jpeg`, `.bmp`, `.tga`, `.hdr`; a `.gif` (its first frame) loads with `engine.assets.texture`, not by its path | `engine.assets.texture` | `aylo.graphics` | [Drawing in 2D](drawing-2d.md) |
| Atlas | `.atlas`, or an Aseprite or TexturePacker `.json` | `engine.assets.atlas` | `aylo.Sprite` | [below](#atlases) |
| Sound | `.wav`, `.ogg` (Vorbis), `.mp3`, `.flac` | `engine.assets.sound` | `aylo.audio` | [Audio](audio.md) |
| Font | a msdf-atlas-gen `.json` next to its `.png` | `engine.assets.font` | `aylo.Text` | [Text and fonts](text.md) |
| Map | a Tiled `.tmj` | `engine.assets.tilemap` | `aylo.Tilemap` | [Tilemaps](tilemap.md) |
| Model | `.glb`, `.gltf`, `.fbx`, `.obj` | `engine.assets.mesh` | `aylo.Mesh` | [2D and 3D](3d.md) |
| Shader | `.glsl` | `engine.assets.shader` | `aylo.Shader` | [Materials](materials.md) |
| Material | `.material` | `engine.assets.material` | `aylo.Shader` | [Materials](materials.md) |
| Capsule | `.capsule`, `.actor`, `.scene` | `engine.capsule.spawn` and `load` | `aylo.Capsule` | [Capsules](capsules.md) |

Paths are relative to `assets/`, written with `/` on every system, and cannot leave the folder. Paths starting with
`@aylo/` are the engine's own, not files of your game: its shaders (see [Shader libraries](shader-libraries.md)) and its
simple shapes, such as `@aylo/cube.mesh` (see [2D and 3D](3d.md#simple-shapes-with-no-file)).

## Three ways to load an asset

Every asset has an **id**, the same on every machine, which components and calls take. You get one in three ways:

1. **A setup form**, at the top level of a script: `local ship = engine.assets.texture("sprites/ship.png")`. The asset
   loads when the game starts. Use it for what must be there at once (the music, a big atlas, a map you spawn) and for
   an asset with options. The forms are listed in [Setup forms](setup-forms.md#engineassets).
2. **Its path where its id goes**, in a script: `texture = "sprites/ship.png"`. It loads the first time a script names
   it (see [below](#naming-an-asset-by-its-path)).
3. **Its path in a capsule file**: a [capsule](capsules.md) loads every asset it names when it is read, so an actor
   brings its own images and sounds.

The three give the same id for the same file, so you can mix them. A server has no textures or sounds: the forms there
skip the loading and still return the id, so one script serves both sides.

## Atlases

An atlas names the frames of an image and the animations over them. Make it from a `path` to an atlas file (a
`.atlas` file, or an Aseprite or TexturePacker JSON export), or from a `texture` with a `grid` or a list of `frames`.

- `grid`: `frameSize` and `count` (both needed), `spacing`, `columns`, `offset`.
- `frames`: a list of `{ position, size, name?, origin? }`. A frame's name is its index when left out; its origin is its
  centre.
- `animations`: a table of animation name to `{ frames = {0, 1, 2} }` (consecutive frame indices, counted from 0) or
  `{ first, count }`, plus `frameDuration`, `direction` (for example `"pingPong"`) and `plays` (`0`: forever).
- `grid`, `frames` and `name` make an atlas from a `texture`, not from a `path`.

### Atlas files

A `.atlas` file holds the same fields on disk, as JSON, so a [capsule](capsules.md#capsule-files) can name the atlas
without a script: `aylo.SpriteAnimator = { atlas = "ships/left.atlas", animation = "fly" }`. Write `texture` (an image)
with a `grid` or `frames`, or `path` (an Aseprite or TexturePacker export, whose animations it adds to), and optionally
`linear` and `animations`. Paths are relative to the `.atlas` file, and a vector is a list `[x, y]`. Unlike the form,
an animation's `frames` may list any frame indices, in any order.

```json
{
    "texture": "spritesheet24.gif",
    "grid": { "frameSize": [48, 48], "count": 5, "spacing": [17, 0], "offset": [9, 9] },
    "animations": { "fly": { "frames": [0, 1, 2, 3, 4], "frameDuration": 0.1 } }
}
```

`engine.assets.atlas({ path = "ships/left.atlas" })` reads it too, and gives the same id as a capsule naming it: the
file's path. A field the format does not have is an error (`Atlas 'ships/left.atlas': the atlas file: unknown field
'grdi' ...`), reported on the output; the game goes on without the atlas.

An atlas gives an entity its look through the `aylo.SpriteRenderer` component; an `aylo.SpriteAnimator` plays an
animation:

| Field | Type | Default | Meaning |
|---|---|---|---|
| `atlas` | atlas id | none | The atlas, from `engine.assets.atlas` |
| `animation` | string | none | The name of one of its animations; to switch, set it and put `time` back to `0` |
| `time` | number | `0` | Seconds since the animation started, at speed 1 |
| `speed` | number | `1` | Multiplies the time: `2` plays twice as fast, `0.5` half as fast, `0` freezes it |
| `playing` | boolean | `true` | `false`: the time stands still and the current frame stays |

```luau
ctx.commands:add(entity, "aylo.SpriteAnimator", { atlas = assets.cyclist, animation = "ride", speed = 1.5 })
```

An animation that plays a finite number of times stops on its last frame: `playing` turns `false`.

## Import files

A sound can keep its options beside it, so that every place that names it gets them: a capsule, a path in a script,
`engine.assets.sound` without options. Write them in a file named like the sound with `.import` added, as JSON:

```json
{ "stream": true }
```

saved as `assets/maint.ogg.import`. The music then streams when `arena.scene` plays it:

```
aylo.AudioSource = { sound = "maint.ogg", bus = music, loop = true }
```

| Key | Value | Default |
|---|---|---|
| `stream` | `true` decodes while playing (for music); `false` decodes once | `false` |

An option is on when the file or the script turns it on: `engine.assets.sound("maint.ogg", { stream = true })` streams
whatever the file says. A key the file does not know, or a value that is not `true` or `false`, is an error that names
the file (`Import file 'maint.ogg.import': unknown key 'loop'; a sound's import file takes 'stream'`), and the sound is
not loaded. The file is read the first time the sound is asked for, so change it before the game runs, not during.

## Naming an asset by its path

Everywhere an asset id goes, a component's field, an engine call's argument or a default of your component, you can
write the asset's path instead, as a [capsule file](capsules.md) does:

```luau
ctx.commands:add(entity, "aylo.TextRenderer", { text = "Player 1 wins!", font = "fonts/orbitron.json" })
engine.audio.play(ctx, "laser.mp3")
```

The engine loads the file the first time a script names it, at the end of that frame, as its form would with no
options: the text shows and the sound plays from the next frame. Naming it again costs nothing more. The path gives
the same id as the form, so mixing both is fine.

| What you write | What happens |
|---|---|
| A path of a kind a plugin loads (`.png`, `.ogg`, `.json`, `.atlas`...) | loaded once, at the end of the frame |
| A name, not a file (`"game.ship"`, an atlas a form made) | nothing to load: the id of that name |
| A path to a file that cannot be loaded | `[Engine] Cannot load 'x', which a script names: ...` on the error output, once; the game goes on without it |

!!! note "When a form is still worth it"
    A path loads on its first use, so the first frame that uses it can miss it, and loading a big file there can
    hitch. Load what must be there at once (the music, a big atlas) with its form at start; a path is for the rest.
    A path loads with the defaults, or with the sound's [import file](#import-files).

## Changing an asset while the game runs

With `hotReload` on (the default in a debug build, see [Project settings](project-settings.md)), saving a shader or a capsule file applies it at
once; see [Hot reload](hot-reload.md) for what is followed. Other files (images, sounds, fonts, maps) are read once:
restart the game to see a new version.

## Shipping

When you export your game, its `assets/` go into `game.pak` with the rest of the game, and the engine reads them from
there: nothing to change in your scripts. See [Shipping your game](shipping.md).

## Pitfalls

- **A missing or broken file** never stops the game: it is reported once on the error output (with the path and the
  reason), and the game goes on without it. A sprite with no texture shows nothing, a sound with no file is silent.
  `aylo.audio.soundInfo` tells you whether a sound is there (see [Audio](audio.md#is-the-sound-there)).
- **Case matters** on Linux: `Sprites/Ship.png` and `sprites/ship.png` are two files there, one file on Windows and
  macOS. Write paths exactly as the files are named, so the game runs everywhere.
- **Load big files early.** A path loads at the end of the frame that names it; a big image or atlas named first in the
  middle of the game can make that frame hitch.

## See also

- [Setup forms](setup-forms.md#engineassets): every `engine.assets` form and its options.
- [Capsules](capsules.md): actors and scenes, which name their assets.
- [Shipping your game](shipping.md): the pack your assets go into.
