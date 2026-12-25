# AYLO Engine Manual

!!! tip "New here?"
    Follow the [Quickstart](quickstart.md): in nine steps you make a small multiplayer game, and learn where each
    part of the engine is explained.

The AYLO Engine runs games written entirely in Luau, of every kind: it is not made for one genre. You do not need to
know anything about the engine's C++ code to make one.

Each version of the engine has its own manual. Online, the version is next to the title: pick the one you have
(`aylo-runtime --version` prints it), because a call or a component of a later version does not exist in yours. The
manual in the zip of a release is always the right one, and names its version at the bottom of each page.

## A game is a folder

```
my_game/game/
  project.luau    the settings: window, renderer, audio, network, plugins, physics   (required)
  scripts/        your Luau files: the entry points in project.luau and what they require (optional)
  assets/         everything your game loads: images, sounds, fonts, maps             (required on a client)
```

The same generic program, `aylo-runtime`, runs every game: as the client by default, and as the server (no window, no
graphics) with `--server`. You point it at your folder as the first argument. Nothing in the engine knows about your game, and
your game never needs a program of its own.

## What you write

- **`project.luau`** chooses what the engine does: which plugins, which window, which network port.
  See [Project settings](project-settings.md).
- **Entry points and modules**: the scripts you name in `project.luau` run, and every other file runs when one
  `require`s it. Each file has its own variables. See [Modules and `require`](modules.md).
- **Components** are the data of your game. See [Components](components.md); an entity is 2D or 3D by its
  components, see [2D and 3D](3d.md), and draws by them too, see [Drawing in 2D](drawing-2d.md).
- **Systems** are the rules that run on that data every tick or frame. See [Systems](systems.md), and
  [States](states.md) for the phases of a game (menu, match, game over).
- **Behaviours** attach a script to entities, Unity style: fields, `onStart`, `onUpdate`. They are written as
  components and systems underneath. See [Behaviours](behaviours.md).
- **Assets** are the files your game loads, named by their path under `assets/`. See [Assets](assets.md).
- **Input** comes as actions your game names (`move`, `jump`), bound to keys, the mouse and a gamepad. See
  [Input](input.md).
- **Animation** plays the clips of your 3D characters, with crossfades, on the server and the clients. See
  [Animation](animation.md).
- **Sound and music** play from a call, a component or an event, in 2D and in 3D. See [Audio](audio.md).
- **Text** draws from font atlases, sharp at any size. See [Text and fonts](text.md); levels and backgrounds made in
  Tiled are in [Tilemaps and parallax](tilemap.md).
- **Engine calls** let scripts use what plain data cannot express: loading an asset, playing a sound, asking the
  physics. See [Engine calls](engine-calls.md) and [Setup forms](setup-forms.md).
- **Capsules** are entity trees (an enemy, a boss and its turrets, a level) described in files under `assets/` and
  spawned from systems. See [Capsules](capsules.md), the [Capsule file format](capsule-format.md) and
  [Reading and writing capsule files](capsule-files.md).
- **The user interface** is built from tables: menus, HUDs, buttons, sliders. See [User interface](ui.md).
- **The editor** shows the game in a window of panels, with its entities and their components to look at and change. See [Editor](editor.md).
- **Web APIs** (an AI model, a leaderboard) are reached from the server with HTTPS requests. See [HTTP](http.md).
- **Particle effects** (sparks, smoke, trails) are tables too. See [Particles](particles.md).
- **Screen effects** change the whole picture with shaders of your own, and the engine's bloom and tonemap. See
  [Post-processing](post-processing.md).
- **Lights** shine on the 3D world: the sun, lamps, torches, windows. See [Lights](lights.md).

## Client and server

A multiplayer game runs as one server and several clients. The server owns the gameplay (it is authoritative) and the
clients draw it and send their inputs. The same scripts load on both sides, and each system says where it runs. See
[Networking](networking.md).

## Where to start

1. **[Quickstart](quickstart.md)**: build a small multiplayer game step by step, with links to the pages that go
   further at each step. Start here.
2. [Running a game](getting-started.md): the command line, the entries of your scripts, stopping a game and running a
   test.
3. [The AYLO Duel walkthrough](duel-walkthrough.md) reads a complete two-player game, file by file, and
   [the Atelier walkthrough](atelier-walkthrough.md) an animated 3D character. [The Workshop
   walkthrough](workshop-walkthrough.md) is a room full of 3D physics, made to copy from.
4. The reference pages, grouped in the menu, answer "what can I write here": the basics (components, systems,
   behaviours), scenes and the editor, graphics, gameplay and multiplayer, data and web.
5. [Shipping your game](shipping.md) explains how to download the engine and what to hand to your players.
6. [Accessibility](accessibility.md) shows how to make your game playable by everyone.

!!! note "Not there yet"
    Parts of the engine are still being built. Pages say what does not exist yet: do not rely on it. In a networked
    game, a correction of the predicted player snaps instead of fading (see [Networking](networking.md#prediction)).
