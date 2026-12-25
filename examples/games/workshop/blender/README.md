# The Workshop's Blender scripts

What the models of the game are made with (Blender 5). The game does not need them: they are here to change a model
without starting over. Each runs on its own, in the background, and writes to the folder it is given:

```sh
blender -b --python level.py -- ../game/assets/models
blender -b --python props.py -- ../game/assets/models
blender -b --python jump.py -- ../game/assets/models
```

| Script | Makes, in `game/assets/models/` |
|---|---|
| `level.py` | `level.glb`, what is drawn, and `level_solid.glb`, what is touched: both from the same measures |
| `props.py` | `crate`, `stool`, `domino`, `plank`, `gate`, `lift`, `lamp`, `ball`, `plate`: each around the centre of its body |
| `jump.py` | `mannequin_rigged.glb`: the Atelier's mannequin and clips, and three more, `JumpUp`, `Fall` and `JumpLand` |

`kit.py` holds what they share, on top of the Atelier's `../../atelier/blender/blendkit.py`. The other models (the
plants, the easel, the pots, the splats, the landscape) are the Atelier's: see
[its scripts](../../atelier/blender/README.md).

The places and sizes are also in the colliders of `game/assets/props/` and in `game/assets/scenes/workshop.scene`: change
them together.
