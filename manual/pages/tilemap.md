# Tilemaps and parallax

A tilemap draws a level or a background made in [Tiled](https://www.mapeditor.org/), the free map editor: layers of
tiles cut from tilesets, image layers that repeat to fill the screen, each at its own parallax speed. The engine draws
only the tiles the camera shows, so a level of any length costs what is on screen. The same plugin gives any entity a
**parallax**: a background that moves slower than the camera, a foreground that moves faster, a sky that scrolls on its
own.

Tilemaps come with the `aylo.Tilemap` plugin, on the client:

```luau
if engine.isClient then
	engine.settings.plugins = { "aylo.graphics", "aylo.Sprite", "aylo.SpriteDraw", "aylo.Tilemap" }
end
```

## A first map

Load the map with its form when the game starts, then spawn it from a client system:

```luau
local level = engine.assets.tilemap("levels/space.tmj")

engine.ecs.system("game.SpawnLevel", {
	phase = "Startup",
	side = "client",
	calls = { "aylo.tilemap.spawn" },
	run = function(ctx)
		ctx.call("aylo.tilemap.spawn", {
			map = level,
			position = { x = 0, y = 0 },
			scale = { x = 2, y = 2 },
			firstDrawLayer = -100,
		})
	end,
})
```

`aylo.tilemap.spawn` spawns one entity per layer of the map, the bottom layer first, and returns how many it spawned
(`0` if the map is unknown or failed to load). Load the map with `engine.assets.tilemap` at the top level of a file, not
by its path in the system: it is spawned from its loaded data, which a path loads only at the end of the frame.

| Argument | Default | Meaning |
|---|---|---|
| `map` | none | the map, from `engine.assets.tilemap` |
| `position` | `{ x = 0, y = 0 }` | the world point of the map's top-left corner |
| `scale` | `{ x = 1, y = 1 }` | world units per map pixel |
| `firstDrawLayer` | `0` | the draw layer of the bottom layer; each layer above adds one. `-100` puts the map under every sprite of layer 0 |

## Making a map in Tiled

Save the map as JSON (**File > Save As**, `.tmj`) under `assets/`. The engine reads an **orthogonal** map, finite or
infinite:

| In Tiled | What the engine does |
|---|---|
| Tilesets, embedded or saved apart (`.tsj`) | one image cut into tiles: tile size, columns, spacing, margin and tile offset. A tileset made of separate images is refused |
| Tile layers | drawn with their flips (horizontal, vertical, diagonal). The layer format must be **CSV** (Map > Map Properties > Tile Layer Format): Base64 is refused |
| Image layers | one image, repeated along X and Y if you tick *Repeat X* / *Repeat Y*, to fill the view |
| Group layers | flattened: offsets added, parallax factors, opacities and tints multiplied |
| Every layer | its offset, parallax factor, opacity, tint colour and visibility |
| The map | its tile size and its parallax origin |
| Custom `float` properties `scrollx`, `scrolly` on a layer | the layer scrolls on its own, that many map pixels per second |

Object layers are skipped. Image and tileset paths are relative to the file that names them, and must stay inside
`assets/`.

A map is for drawing: it adds no colliders. Give walls and floors their [physics](physics.md) with entities of their
own, from a script or a [capsule](capsules.md).

## Parallax: `aylo.Parallax`

`aylo.Parallax` moves an entity relative to the camera. A map's layers get it from their Tiled parallax factor and
scroll properties; give it to any sprite for a background of your own.

| Field | Type | Default | Meaning |
|---|---|---|---|
| `factor` | `vec2` | `(1, 1)` | `0`: stays on the screen with the camera; `1`: moves with the world; between: further away; above `1`: a foreground |
| `scroll` | `vec2` | `(0, 0)` | world units per second it moves on its own |
| `origin` | `vec2` | `(0, 0)` | where the camera sees the entity at its `Transform2D`, in world units |
| `scrolled` | `vec2` | `(0, 0)` | how far it has scrolled so far; the engine adds `scroll` to it each frame |

```luau
-- A far sky: moves at a tenth of the camera's speed, and drifts left on its own.
ctx.commands:spawn({
	["aylo.Transform2D"] = {},
	["aylo.SpriteRenderer"] = { texture = "backgrounds/sky.png", source = { x = 0, y = 0, z = 800, w = 600 }, layer = -100 },
	["aylo.Parallax"] = { factor = { x = 0.1, y = 0.1 }, scroll = { x = -8, y = 0 } },
})
```

The camera is the `aylo.Camera2D` with the highest priority. Parallax is a visual effect, on the client: physics,
audio and your systems see the entity at its `Transform2D`.

## A layer: `aylo.TilemapLayer`

Each entity `aylo.tilemap.spawn` makes has an `aylo.TilemapLayer`:

| Field | Type | Meaning |
|---|---|---|
| `map` | asset | the map |
| `layer` | `u32` | the layer's index in the map, counted from 0, the bottom first |
| `drawLayer` | `i32` | its draw order among sprites and texts, as `aylo.SpriteRenderer`'s `layer` |

Its `aylo.Transform2D` places the layer (the map's position plus the layer's offset) and scales it; a layer is not
turned. Move, hide ([`aylo.Disabled`](systems.md#switching-an-entity-off)) or despawn these entities as any other.

## Pitfalls

- **A map that cannot be read** does not stop the game: the reason is printed on the error output, and `spawn` returns
  `0`. The usual causes: a Base64 layer, a tileset of separate images, a path leaving `assets/`.
- **Client only.** The map is drawn on clients; a server system cannot spawn it.
- **Big tiles** sit on the bottom-left corner of their cell, as in Tiled.

## See also

- [Drawing in 2D](drawing-2d.md): sprites, layers and the camera.
- [Assets](assets.md): where files go and how they load.
- [Engine calls](engine-calls.md#textures-fonts-maps): `aylo.tilemap.load` and `aylo.tilemap.spawn`.
