# The Atelier's Blender scripts

What the models and the clips of the game are made with (Blender 5). The game does not need them: they are here to change
a model or a clip without starting over.

## Models and textures

Each runs on its own, in the background, and writes the file it is named after:

```sh
blender -b --python <script>.py -- <arguments>
```

| Script | Arguments | Makes, in `game/assets/` |
|---|---|---|
| `room.py` | this folder, the `.glb` to write | `models/room.glb` |
| `props.py` | this folder, the image of `logo.py`, `models/` | `easel`, `paint_pot`, `paint_puddle` |
| `plants.py` | this folder, `models/` | `plant_*` |
| `outside.py` | this folder, a folder for its image, `models/` | `landscape`, `sunbeam` |
| `splats.py` | this folder, `models/` | `splat_*` |
| `stroke_mesh.py`, `dust.py` | the `.glb` to write | `stroke`, `dust` |
| `logo.py` | the `.png` to write | the painted A of the canvas (inside `easel.glb`) |
| `floor_tex.py`, `plaster_tex.py` | see the top of each | `textures/floor.png`, `textures/plaster.png` |
| `brush_export.py` | a brush's `.glb`, the `.glb` to write | the brushes, with a smaller texture |

`blendkit.py` holds what they share.

## The mannequin's clips

`anim.py` to `anim9.py` key the clips on the rig (24 frames a second). They are passes, made one after the other: each
needs the ones before it in the same namespace, and a later one replaces some of the clips. They only define functions; the
`build_*` ones make the clips. With `mannequin_rigged.blend` open in Blender:

```python
g = {}
for name in ["anim"] + [f"anim{i}" for i in range(2, 10)]:
    exec(open(f"{folder}/{name}.py").read(), g)
g["build_look9"]()  # for instance: the look at its hands
exec(open(f"{folder}/export.py").read(), {"OUT": models})
```

The rig is `mannequin_rigged.blend`: the mannequin, its skeleton with the IK controls these scripts key, and every clip.
The game's `.glb` only holds the bones and the baked clips. It is adapted from the same model as the `.glb`, under the same
licence: see `game/assets/models/LICENSE.txt`.

A clip's times are also in `game/scripts/shared/rules.luau` and its markers in `game/assets/models/mannequin.animgraph`
(as parts of the clip's length): change them together.
