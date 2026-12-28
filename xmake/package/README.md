# Aylo engine @VERSION@

A game engine you drive with Luau. This folder is everything you need to make a game and to ship it: nothing else has
to be installed, apart from the graphics driver of the machine (Vulkan) for a game with a window.

## What is in here

| Folder or file | What it is |
|---|---|
| `runtime/` | The engine: `aylo-runtime`, `lib/` (its libraries), `plugins/` (its plugins). **This is the folder you ship with your game.** |
| `editor/` | The editor, `aylo-editor`, with its own copy of the engine. **Never ship it.** |
| `tools/aylo-sign` | Makes the keys and signatures of the native plugins of a game |
| `tools/aylo-init` | Makes a new game from one of the templates, with its name |
| `tools/aylo-export` | Exports your game, as your players get it |
| `templates/game/` | An empty game, with a scene to fill in the editor: copy it to start yours |
| `templates/star_catcher/` | The game the manual's Quickstart builds, finished, with the font and the sound it uses |
| `templates/atelier/` | The 3D demo: a wooden mannequin you walk around a painter's studio, painting it with two brushes |
| `manual/` | The manual, to read offline: open `manual/index.html` |
| `manifest.json` | The version of this package, and the hash of every file in it |
| `VERSION`, `LICENSE` | |

## Run a game

From this folder:

```sh
runtime/aylo-runtime --server templates/game     # the server, no window
runtime/aylo-runtime templates/game              # a client, in a window
runtime/aylo-runtime --standalone templates/game # both in one window, no network
runtime/aylo-runtime --version                          # which engine this is
editor/aylo-editor templates/game                # the game in the editor, both sides in one window
```

(`runtime\aylo-runtime.exe` and `editor\aylo-editor.exe` on Windows.) On macOS, a zip downloaded with a browser is
quarantined: run `xattr -dr com.apple.quarantine .` in this folder once.

## Make a game

A game is a folder with `project.luau`, `scripts/` and `assets/`, written in Luau only. Make yours and open it:

```sh
tools/aylo-init "My game"        # an empty game, in the folder `My game`
editor/aylo-editor "My game"
```

The manual explains the rest: start with its Quickstart,
which builds `templates/star_catcher/` step by step.

## Ship it

Copy `runtime/` and your `game/` folder together, and give players the way to start it. Keep `runtime/` as it is: the
engine finds its plugins next to the executable.
