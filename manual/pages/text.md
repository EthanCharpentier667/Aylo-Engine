# Text and fonts

Text draws words in the world: a score, a name over a ship, a "Game over" in the middle of the screen. The engine
draws it from a **font atlas**, one small image per font that stays sharp at any size, turned or scaled. This page says
how to get a font, load it and show text. The fields of `aylo.TextRenderer` are in [Drawing in 2D](drawing-2d.md#texts-aylotextrenderer).

Text comes with the `aylo.Text` plugin, on the client:

```luau
if engine.isClient then
	engine.settings.plugins = { "aylo.graphics", "aylo.Text" }
end
```

For menus and HUDs laid out on the screen (buttons, panels that keep their place when the camera moves), use the
[user interface](ui.md), whose `aylo.UiText` takes the same fonts.

## A first text

```luau
local font = engine.assets.font("fonts/orbitron.json")

engine.ecs.system("game.Title", {
	phase = "Startup",
	side = "client",
	run = function(ctx)
		ctx.commands:spawn({
			["aylo.Transform2D"] = { position = { x = 400, y = 300 } },
			["aylo.TextRenderer"] = { text = "Player 1 wins!", font = font, size = 48, anchor = { x = 0.5, y = 0.5 } },
		})
	end,
})
```

`engine.assets.font(path)` loads a font and returns its id. You can also write the path where the id goes
(`font = "fonts/orbitron.json"`), in a script or a [capsule](capsules.md): the engine loads it the first time. Without a
font, a `TextRenderer` draws nothing.

To change what a text says, write its `text` field from a client system (see
[Drawing in 2D](drawing-2d.md#texts-aylotextrenderer)).

## Making a font

A font is a pair of files under `assets/`: a `.png` atlas and a `.json` of the same name next to it, made from any
`.ttf` or `.otf` file with the free tool [msdf-atlas-gen](https://github.com/Chlumsky/msdf-atlas-gen)
(`brew install msdf-atlas-gen` on macOS, or a release binary on Linux and Windows):

```sh
cd mygame/game/assets/fonts
msdf-atlas-gen -font Orbitron.ttf -charset charset.txt -type msdf -format png -imageout orbitron.png \
    -json orbitron.json -size 48 -pxrange 4 -yorigin top -pots
```

| Option | Why |
|---|---|
| `-type msdf` (or `mtsdf`) | the kind of atlas the engine draws; the other types are refused |
| `-imageout <name>.png -json <name>.json` | the same name: the engine finds the image from the `.json`'s path |
| `-charset charset.txt` | the characters to put in the atlas, as ranges of code points, for example `[0x20, 0x7E], [0xA0, 0xFF]` for ASCII and Latin-1 |
| `-size 48 -pxrange 4` | sharp corners at any size; bigger texts need no bigger atlas |
| `-yorigin top` | optional: a file written the other way is flipped |

The engine's examples ship one, `orbitron.json` and `orbitron.png`, made from the Orbitron font (SIL Open Font
License); the [quickstart](quickstart.md)'s game, Star Catcher, uses it. Check the license of a font before you ship it
with your game.

## What the engine does with your text

- The text is UTF-8: accents and symbols work if the font's atlas has them. `\n` starts a new line.
- A character the atlas does not have is drawn as `?`, or skipped if the font has no `?` either. Add it to the
  charset and make the atlas again.
- The font's kerning is used when its `.json` has it (msdf-atlas-gen writes it when the font file has a kerning table).
- `size` is in world units, before the entity's scale: with a `Camera2D` at the default zoom, `size = 32` is 32 pixels
  tall.
- Texts sort with the sprites by `layer`: a higher layer is drawn on top.

## Pitfalls

- **Nothing shows.** The font is missing or failed to load: the error output says
  `Cannot load 'fonts/x.json', which a script names: ...` for a path, or the reason for a form. A `.json` that is not
  a font atlas (another kind of JSON file) fails the same way.
- **Blurry or broken letters**: the atlas was made with another `-type` than `msdf` or `mtsdf`.
- **Measuring a text** (to size a box around it) is not available to scripts yet: use the [user interface](ui.md),
  which sizes its boxes to their text.

## See also

- [Drawing in 2D](drawing-2d.md#texts-aylotextrenderer): the fields of `aylo.TextRenderer`.
- [User interface](ui.md): texts in menus and HUDs.
- [Assets](assets.md): where files go and how they load.
