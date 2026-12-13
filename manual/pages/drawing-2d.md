# Drawing in 2D

A 2D game draws with components: give an entity a `aylo.Transform2D` (where) and a renderer (what), and the client
draws it every frame. There is no draw call to make. This page lists the camera and the renderers, with every field.

| To draw | Component | Plugin to list in `project.luau` |
|---|---|---|
| What the screen shows | `aylo.Camera2D` | `aylo.graphics` |
| A plain shape: rectangle, circle, capsule, line | `aylo.ShapeRenderer` | `aylo.Shape` |
| A text | `aylo.TextRenderer` | `aylo.Text` |
| An image, or a frame of a sprite sheet | `aylo.SpriteRenderer` | `aylo.Sprite` and `aylo.SpriteDraw` |
| An animated sprite | `aylo.SpriteAnimator`, with a `aylo.SpriteRenderer` | `aylo.Sprite` and `aylo.SpriteDraw` |

Drawing happens on the clients only. List the same plugins on the server too when your [capsule files](capsules.md)
name these components: every side reads every capsule file, and a server adds the plugins without their drawing, so
it costs it nothing.

```luau
engine.settings.plugins = { "aylo.Capsule", "aylo.graphics", "aylo.Shape", "aylo.Text" }
```

## A first picture

A camera, a blue circle and a text, from a client system (or the same nodes in a [capsule](capsules.md) with
`side=client`):

```luau
engine.ecs.system("game.DrawHello", {
	phase = "Startup",
	side = "client",
	run = function(ctx)
		ctx.commands:spawn({
			["aylo.Transform2D"] = { position = { x = 400, y = 300 } },
			["aylo.Camera2D"] = {},
		})
		ctx.commands:spawn({
			["aylo.Transform2D"] = { position = { x = 400, y = 300 } },
			["aylo.ShapeRenderer"] = { kind = "circle", radius = 40, fillColor = { x = 0.3, y = 0.7, z = 1, w = 1 } },
		})
		ctx.commands:spawn({
			["aylo.Transform2D"] = { position = { x = 400, y = 200 } },
			["aylo.TextRenderer"] = { text = "Hello", font = "fonts/orbitron.json", size = 40, anchor = { x = 0.5, y = 0.5 } },
		})
	end,
})
```

A colour is a `vec4`: `x`, `y`, `z` are red, green and blue, `w` the opacity, each from `0` to `1`. In a capsule file
it is written `(0.3, 0.7, 1, 1)`.

## Where things are: `aylo.Transform2D`

| Field | Type | Default | Meaning |
|---|---|---|---|
| `position` | `vec2` | `(0, 0)` | In world units, X to the right, **Y down**; in its parent's axes if it has a parent |
| `rotation` | `f32` | `0` | In radians, clockwise on the screen |
| `scale` | `vec2` | `(1, 1)` | `1` is the natural size; a negative value flips |

A renderer draws its entity where its transform says, turned and scaled with it. Parents, children and the 3D
transform are in [2D and 3D](3d.md).

## The camera: `aylo.Camera2D`

The camera is an entity with `aylo.Camera2D` and a `aylo.Transform2D`: the screen shows the world **centred on its
position**, turned with its rotation. A game designed for 800x600 (`vulkan.virtualResolution = { 800, 600 }` in
[Project settings](project-settings.md#window-renderer-and-audio-client)) puts its camera at `(400, 300)` to show the
world from `(0, 0)` to `(800, 600)`.

| Field | Type | Default | Meaning |
|---|---|---|---|
| `priority` | `i32` | `0` | Among several cameras, the one with the highest priority is shown; on a tie, the first one found |

Without any camera, the screen shows the world with its top-left corner at `(0, 0)`. Move the camera (write its
`position` in an `Update` system) to follow a player. The camera of a 3D world is `aylo.Camera3D`, see
[2D and 3D](3d.md#seeing-the-3d-world).

## The background colour: `aylo.ClearColor`

Each frame starts from a plain colour, dark blue by default. Choose yours in `project.luau`, as `{ r, g, b }` or
`{ r, g, b, a }`, each from 0 to 1:

```luau
if engine.isClient then
	engine.settings.graphics.clearColor = { 0.11, 0.11, 0.11 }
end
```

To change it while the game runs (a flash when the player is hit, a sky that darkens), write the `aylo.ClearColor`
resource in a client system:

| Field | Type | Default | Meaning |
|---|---|---|---|
| `value` | `vec4` | `{ x = 0.05, y = 0.05, z = 0.15, w = 1 }` | red, green, blue and alpha, each from 0 to 1 |

```luau
engine.ecs.system("game.FadeBackground", {
	phase = "Update",
	side = "client",
	resources = { write = { "aylo.ClearColor" } },
	run = function(ctx)
		local clear = ctx.resources["aylo.ClearColor"]
		clear.value = { x = math.min(clear.value.x + 0.01, 1), y = 0, z = 0, w = 1 }
	end,
})
```

The resource exists on the client only, with `aylo.graphics`. A colour outside 0 to 1, or a list that is not 3 or 4
numbers, stops the start with `Setting 'graphics.clearColor' must be { r, g, b } or { r, g, b, a }, each in [0, 1]`.

## Shapes: `aylo.ShapeRenderer`

Plain shapes need no image: walls, panels, health bars, markers, or a whole prototype.

| Field | Type | Default | Meaning |
|---|---|---|---|
| `kind` | name | `"rect"` | `"rect"`, `"circle"`, `"capsule"` or `"line"`: which of the fields below describe it |
| `size` | `vec2` | `(0, 0)` | `rect`: the full width and height |
| `radius` | `f32` | `0` | `circle`, `capsule`: the radius; `line`: half its thickness |
| `halfHeight` | `f32` | `0` | `capsule`: half the length of its straight part, along its Y axis |
| `end` | `vec2` | `(0, 0)` | `line`: where it ends, from the entity's position, in its own axes |
| `cornerRadius` | `f32` | `0` | `rect`: the radius of rounded corners; `0` for sharp ones |
| `fillColor` | `vec4` | `(1, 1, 1, 1)` | The inside; fully transparent (`w = 0`) for an outline only |
| `outlineColor` | `vec4` | `(0, 0, 0, 0)` | The outline |
| `outlineThickness` | `f32` | `0` | Drawn inside the shape; `0` for no outline |
| `layer` | `i32` | `0` | The order among the shapes: a higher layer is drawn on top |
| `blend` | name | `"alpha"` | `"alpha"` or `"additive"` |

A rectangle, a circle and a capsule are centred on the entity's position. Sizes are in world units, times the
entity's scale.

```
# A frame around an 800x600 screen: an outline, nothing inside.
[node path="Frame" side=client]
aylo.Transform2D = { position = (400, 300) }
aylo.ShapeRenderer = { size = (796, 596), fillColor = (0, 0, 0, 0), outlineColor = (0.4, 0.45, 0.6, 1), outlineThickness = 2 }
```

!!! warning "Shapes are drawn over sprites and texts"
    Every shape is drawn after every sprite and text, whatever their layers: `layer` only orders the shapes among
    themselves. Keep texts where no shape covers them, or draw the background as a sprite.

## Texts: `aylo.TextRenderer`

| Field | Type | Default | Meaning |
|---|---|---|---|
| `text` | `string` | `""` | The text, UTF-8; `\n` starts a new line |
| `font` | asset | none | The font: its path (`"fonts/orbitron.json"`) or an id from `engine.assets.font`. **Without one, nothing is drawn** |
| `size` | `f32` | `32` | The font size, in world units, before the entity's scale |
| `color` | `vec4` | `(1, 1, 1, 1)` | The colour and opacity of the letters |
| `align` | name | `"left"` | `"left"`, `"center"` or `"right"`: how the lines of a text of several lines line up |
| `anchor` | `vec2` | `(0, 0)` | Which point of the text sits on the entity's position: `(0, 0)` its top-left corner, `(0.5, 0.5)` its centre, `(1, 1)` its bottom-right corner. It is also the pivot of the rotation |
| `layer` | `i32` | `0` | The order among sprites and texts: a higher layer is drawn on top |
| `material` | asset | none | A [material](materials.md) to draw it with |

A font is an atlas made with [msdf-atlas-gen](https://github.com/Chlumsky/msdf-atlas-gen): a `.json` next to its
`.png`, both under `assets/` (see [Setup forms](setup-forms.md#engineassets)). Change what a text says by writing
`text` from a client system:

```luau
engine.ecs.system("game.ShowScore", {
	phase = "Update",
	side = "client",
	query = { write = { "aylo.TextRenderer" }, with = { "game.ScoreText" } },
	run = function(ctx)
		for _, text in ctx.query do
			text.text = `Score: {score}`
		end
	end,
})
```

For menus and HUDs laid out on the screen rather than in the world (buttons, panels that keep their place when the
camera moves), use the [User interface](ui.md) instead.

## Images: `aylo.SpriteRenderer`

| Field | Type | Default | Meaning |
|---|---|---|---|
| `texture` | asset | none | The image: its path (`"sprites/ship.png"`) or an id from `engine.assets.texture` |
| `source` | `vec4` | `(0, 0, 0, 0)` | The part of the image to show, in pixels: `x`, `y` its top-left corner, `z`, `w` its width and height. **Required**: the default shows nothing |
| `color` | `vec4` | `(1, 1, 1, 1)` | Multiplies the image: a tint, and the opacity in `w` |
| `origin` | `vec2` | `(0, 0)` | The pivot, in pixels from the top-left corner of `source`: the point that sits on the entity's position and that it turns around |
| `layer` | `i32` | `0` | The order among sprites and texts: a higher layer is drawn on top |
| `blend` | name | `"alpha"` | `"alpha"`, `"additive"` (light: fire, lasers) or `"cutout"` (pixels fully in or out) |
| `material` | asset | none | A [material](materials.md) to draw it with |

```
# A 48x48 image, centred on its position.
[node path="Ship"]
aylo.Transform2D = { position = (200, 300) }
aylo.SpriteRenderer = { texture = "sprites/ship.png", source = (0, 0, 48, 48), origin = (24, 24) }
```

A sprite is drawn at its image's size in pixels, one world unit per pixel, times the entity's scale. The order in
which overlapping sprites and texts are drawn is in [Draw order](components.md#draw-order).

### Animations: `aylo.SpriteAnimator`

An animator plays an animation of an [atlas](assets.md#atlases): each frame, it writes the frame's `texture`,
`source` and `origin` into the entity's `aylo.SpriteRenderer`, so you leave those out.

| Field | Type | Default | Meaning |
|---|---|---|---|
| `atlas` | asset | none | The atlas: an [atlas file](assets.md#atlas-files) (`"atlases/ship.atlas"`) or the `name` given to `engine.assets.atlas` |
| `animation` | asset | none | The animation's name in the atlas (`"fly"`) |
| `time` | `f32` | `0` | Seconds since the animation started, at speed 1 |
| `speed` | `f32` | `1` | Multiplies the time: `2` plays twice as fast, `0` freezes it |
| `playing` | `bool` | `true` | `false` stops the time: the current frame stays |

```
[node path="."]
aylo.Transform2D = {}
aylo.SpriteRenderer = { layer = 1 }
aylo.SpriteAnimator = { atlas = "atlases/ship_left.atlas", animation = "fly" }
```

## Pitfalls

- **Nothing shows?** Check, in order: the plugin is listed; the entity has a `aylo.Transform2D`; the camera looks at it;
  a sprite has a `source`, a text a `font`; the colour's `w` is not `0`.
- **The server draws nothing.** A system that only draws says `side = "client"`, and a capsule node that only draws
  says `side=client`, so the server spends nothing on it.
- **A replicated entity moves on the server only.** A client gets the renderer of an actor from its file, not its
  position: copy the position the server replicates into `aylo.Transform2D` in a client system, see
  [Actors the server spawns](capsules.md#actors-the-server-spawns).
- **Two systems that write the transform** in the same phase (one follows the server, a [Behaviour](behaviours.md)
  turns it) must be ordered with `after` or `before`, or the game refuses to start, see
  [Two systems on the same data](systems.md#two-systems-on-the-same-data).

## See also

- [Quickstart](quickstart.md): a whole game drawn with shapes and texts.
- [Components](components.md#draw-order): the draw order of sprites and texts.
- [Setup forms](setup-forms.md): loading textures, fonts and atlases with options.
- [Particles](particles.md), [Materials](materials.md), [Post-processing](post-processing.md): effects.
- [2D and 3D](3d.md): parents and children, and the 3D world.
- [User interface](ui.md): menus and HUDs.
