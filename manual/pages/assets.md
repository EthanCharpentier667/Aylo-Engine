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
| Image | `.png`, `.jpg`, `.jpeg`, `.bmp`, `.tga`, `.hdr`, [`.ktx2`](#ktx2-textures); a `.gif` (its first frame) loads with `engine.assets.texture`, not by its path | `engine.assets.texture` | `aylo.graphics` | [Drawing in 2D](drawing-2d.md) |
| Atlas | `.atlas`, or an Aseprite or TexturePacker `.json` | `engine.assets.atlas` | `aylo.Sprite` | [below](#atlases) |
| Sound | `.wav`, `.ogg` (Vorbis), `.mp3`, `.flac` | `engine.assets.sound` | `aylo.audio` | [Audio](audio.md) |
| Font | a msdf-atlas-gen `.json` next to its `.png` | `engine.assets.font` | `aylo.Text` | [Text and fonts](text.md) |
| Map | a Tiled `.tmj` | `engine.assets.tilemap` | `aylo.Tilemap` | [Tilemaps](tilemap.md) |
| Model | `.glb`, `.gltf`, `.fbx`, `.obj` | `engine.assets.mesh` | `aylo.Mesh` | [2D and 3D](3d.md) |
| Shader | `.glsl` | `engine.assets.shader` | `aylo.Shader` | [Materials](materials.md) |
| Material | `.material` | `engine.assets.material` | `aylo.Shader` | [Materials](materials.md) |
| Capsule | `.capsule`, `.actor`, `.scene` | `engine.capsule.spawn` and `load` | `aylo.Capsule` | [Capsules](capsules.md) |

Paths are relative to `assets/`, written with `/` on every system, and cannot leave the folder. Shader paths starting
with `@aylo/` are the engine's own (see [Shader libraries](shader-libraries.md)).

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

## KTX2 textures

A `.ktx2` file holds an image made for the graphics card: it stays compressed in its memory, 4 times smaller than a PNG
once loaded, it starts faster, and it carries smaller versions of itself (mip levels), so a floor seen from far does
not sparkle. Use it for the textures of a 3D world, where there are many and they are large. Keep PNG for pixel art,
icons and atlases: the compression blurs hard edges a little, and an atlas packs its images on the processor, which a
`.ktx2` is not for.

You name it like any image:

```luau
local bricks = engine.assets.texture("walls/bricks.ktx2", { linear = true, wrap = true })
```

Make one with the `ktx` command of [KTX-Software](https://github.com/KhronosGroup/KTX-Software/releases) (4.3 or
newer):

```sh
# A colour: an image you see.
ktx create --format R8G8B8A8_SRGB --generate-mipmap --encode uastc --zstd 18 bricks.png bricks.ktx2
# Data: a normal map, a roughness map, a mask.
ktx create --format R8G8B8A8_UNORM --assign-tf linear --generate-mipmap --encode uastc --zstd 18 \
    bricks_normal.png bricks_normal.ktx2
```

`--encode uastc` and `--encode basis-lz` (smaller files, lower quality) are read on every machine: the engine turns
them into what its graphics card reads, ASTC on a Mac, BC7 on the others. A file already in BC1, BC3, BC4, BC5, BC6H,
BC7
or ASTC loads as it is, on the machines whose card reads it.

| | Vulkan | raylib |
|---|---|---|
| `uastc`, `basis-lz` | compressed on the card | decompressed when loaded: 4 times the memory |
| BCn, ASTC | if the card reads it | no |
| RGB and RGBA, 8 bits a channel, half or full floats | yes | yes |
| Mip levels | yes | yes |
| Texture arrays and cubes | yes | no |

- **Transparency.** An image whose colours fade out with its alpha is decompressed when loaded, since the engine must
  multiply its colours by its alpha: it takes the memory of a PNG. An alpha channel that is opaque everywhere costs
  nothing. Do not use BC3, BC7 or ASTC files for a transparent image: its edges would be too bright.
- **Models.** A glTF file can use them (`KHR_texture_basisu`): a tool such as `gltf-transform` converts all the images
  of a `.glb` at once.
- **What it is, the file says**: sRGB for colours, linear for data. You have nothing to tell the engine.

### Arrays and cubes

A `.ktx2` can hold several images of the same size, which a [shader](materials.md) picks by number, or the six faces of
a cube, picked by direction. A cube also makes a [sky](lights.md#the-sky).

```sh
ktx create --format R8G8B8A8_SRGB --layers 3 --generate-mipmap --encode uastc --zstd 18 \
    grass.png sand.png rock.png ground.ktx2
ktx create --format R8G8B8A8_SRGB --cubemap --encode uastc --zstd 18 \
    right.png left.png top.png bottom.png front.png back.png sky.ktx2
```

Used as a plain image (a sprite, a model's texture), an array or a cube shows its first image.

### When one does not load

| Message | Cause |
|---|---|
| `the GPU or the renderer cannot read BC7 textures: encode it in Basis Universal ('--encode uastc')...` | A format this card does not read, or the raylib renderer |
| `this renderer draws no texture arrays and no cubes` | The raylib renderer: use Vulkan |
| `its format (VkFormat 9) is not supported: RGB, RGBA, BCn, ASTC or Basis Universal` | One or two channels, 16-bit integers... Convert it to `R8G8B8A8_UNORM` |
| `only 2D images, arrays of them and cubes, not a 1D or 3D texture`, `an array of cubes is not supported` | Another kind of texture |
| `its rows go from the bottom to the top...` | Made for OpenGL: add `--convert-texcoord-origin top-left` |
| `a KTX2 texture is for the GPU, its pixels cannot be read here: use a PNG` | Given to an atlas or a height field, which read the image on the processor |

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
