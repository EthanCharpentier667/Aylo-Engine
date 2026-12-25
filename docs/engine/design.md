# Engine

`aylo::engine::Engine` (`src/aylo/engine/`) runs a game. It reads the game's project settings, builds an `ecs::App`
with the plugins they name, runs it, and can build it again when the project changes. The `Engine` names no backend, and
an executable links none: it loads what `project.luau` names from their libraries ([`../Plugins.md`](../Plugins.md#loading)).

```cpp
aylo::engine::Engine engine{{
    .mode = aylo::ecs::RunMode::kClient,
    .args = {args.begin() + 1, args.end()},
}};
return engine.run();
```

## A game is a directory

```
game/
├── project.luau    settings: window, renderer, audio, network...   (required)
└── scripts/        the Luau files of ScriptingPlugin: the entry points (`scripts.main/server/client`, default `main`) and what they `require` (optional)
```

The directory is `EngineConfig::game` (`game` by default), or the first argument of the command line when it is not a flag (`<directory> --port 4243`). A relative path
is resolved against the working directory, then made absolute once, at construction, so a later change of directory
does not move the game. If the directory has no `project.luau`, the constructor throws `exceptions::RuntimeError`.

### Or a pack

An exported game is one pack (`core::vfs::PackSource`, [`../release/export.md`](../release/export.md)) holding the same
files. The engine runs one when the first argument is a `.pak` file, or, given no game, when the default directory has
no `project.luau` and `game.pak` (`Engine::kPackFile`) is next to the program. Then:

- `gameFiles()` is the pack, and `isPacked()` is true; `project.luau` is read from it
  (`scripting::loadProjectSettings(name, text, ...)`), the scripts through a `SubSource` on `scripts/`
  (`ScriptingPlugin::Config::source`, `ScriptResolver` on a source, with the same case rules), the assets through one on
  `assets/` (`AssetDirectory::source`, no `path`). A script may be precompiled (`luau::Runtime::precompile()`).
- `gameDirectory()` is the folder named after the pack next to it (`game/` for `game.pak`): only the game's native
  plugins are there, in `plugins/`, as a library must be a file to be loaded.
- Hot reload is off: a pack has no files to follow. A `hotReload = true` setting is logged and ignored.
- A file that is not a pack, a damaged one or one with no `project.luau` is an `exceptions::RuntimeError` naming it.

## The command line

`CommandLine` reads flags only: `--name value`, `--name=value`, or a bare `--name` (`true`). A flag given twice keeps
its last value. Any other argument is an error. The engine itself reads only the game directory, which must come first (a flag takes the argument after it as its value), and, on a server in a debug run, `--admin-port` and `--admin-token` (below). **Every** flag is also given to
`project.luau` as `engine.args`, so the game decides its own command line:

```lua
engine.settings.network.port = engine.args.port or 4242
if engine.isClient then
	engine.settings.network.host = engine.args.host or "127.0.0.1"
end
```

`project.luau` has the pure standard libraries (`table`, `string`, `math`, `tonumber`...; no `os`/`debug`), and `engine.args` holds typed values (`CommandLine::toValue()`):
`true` and `false` are booleans, a decimal number (`4242`, `-3`, `0.5`, `1e3`) is a number, anything else is a string.

### The admin flags

A server started with `--admin-port <port> --admin-token <secret>` opens the admin channel, a UDP socket bound to
`127.0.0.1` that a tool (the editor) uses to read the server and kick clients (`../network/design.md`, Admin channel).
The two go together; the port is a whole number from 1 to 65535 and the token is not empty. They are read in
`makeNetworkPlugin()` (`Engine.cpp`) into `network::admin::AdminSettings`, given to `ServerPlugin::setAdmin()`. Outside a debug run
(`EngineConfig::debug`, or a debug build) the engine refuses them with a `RuntimeError`, so a shipped server never opens
the channel. They are still flags of the game too (`engine.args`). A flag on the command line shows in the process list:
the token protects against other users' programs reaching the port, not against local users who can list processes.

## Executables

| Executable | Mode | Registers | Game code |
|------------|------|-----------|-----------|
| `aylo-runtime --server` (`src/aylo/runtime/`) | `kServer` | nothing (headless) | `game/` only |
| `aylo-runtime` (`src/aylo/runtime/`) | `kClient` | the backends `project.luau` names (`platform`, `renderer`, `audio.backend`) | `game/` only |
| `aylo-editor` (`src/aylo/editor/app/`) | `kStandalone`, `EngineConfig::debug` true | as the client, plus `aylo.Editor` (`EngineConfig::addPlugins`) | `game/` only, both sides in one world, with a local client 1 (`docs/Editor.md`) |
| `aylo-export` (`src/aylo/tools/export/`) | none: it runs no game | nothing: it loads the libraries to read what they bring (`exporting::selectLibraries()`) | copies `game/` into an export (`exporting::exportGame()`, `../release/export.md`) |
| `aylo_duel` (example) | `server` or `client`, the first argument | as the client, on the client side | its `game/` only (Luau) |

A game written entirely in Luau (SCR-10 in `../scripting/plan.md`) needs no `main` of its own: the generic
runtime runs it (`./aylo-runtime --server examples/games/aylo_duel/game`). `aylo_duel` is one: its `main` only picks
the side from its first argument, to show that one binary can run both sides, and registers the client's backends.
A game whose gameplay is still C++ would give it to the `Engine` as `EngineConfig::setup`, the step before a
Luau game; no example does any more.

The runtime takes `--server` and `--standalone` for itself (`takeRunMode()`: neither is in `engine.args`, and giving
both is an error); every other flag goes to the game. `--standalone` is `RunMode::kStandalone`, both sides in one world
with no socket, as the editor runs a game (`../network/design.md`, "Standalone"), without the debug run. With neither
flag it runs `defaultRunMode()`: a client, or both sides when `standalone.txt` is next to the program, which
`aylo-export --standalone` writes ([`../release/export.md`](../release/export.md)). The build copies
`aylo-runtime` to the repository root (rule `aylo.copy_to_root` in the root `xmake.lua`). The copy finds the project's shared libraries in the build folder through a relative rpath on Linux and
macOS. On Windows, the rule copies the build folder's DLLs next to them.

## What a build adds, in order

| # | What | When | Why here |
|---|------|------|----------|
| 1 | `project.luau`, read with `isClient`, `isServer`, `isDebug` and `args` | always | everything below reads the settings |
| 2 | the network settings, checked (`network.host`, `network.port`) | always | a wrong address fails before a window opens |
| 3 | `MinimalPlugins`, `aylo.Transform` (from its library, an error naming the folders when none provides it) | always | time, the schedule and the positions, which every game has |
| 4 | `EngineConfig::addPlugins` | if given | plugins a program adds in code rather than through its libraries; a client adds its window and what it draws |
| 5 | `ReplicationPlugin` | network modes (`kClient`, `kServer`) | registers `Owner`, `PlayerInput`, the connection events and `InputLayout`, so the setup can declare its inputs |
| 6 | the plugins named under `plugins`, then `EngineConfig::extraPlugins` (those not already listed), from their libraries | if listed | the setup and the scripts can use their components and calls |
| 7 | `EngineConfig::setup` | if given | the game's native components, resources, systems and plugins |
| 8 | `ScriptingPlugin`, on `<game>/scripts` | always | the scripts can use what the setup registered |
| 9 | `ServerPlugin` or `ClientPlugin` | network modes | **last**: it reads every replicated component when it is built, the game's and the scripts' |
| 10 | `aylo.engine.networkInput` (`addNetworkInput()`) | `kClient` | fills the `PlayerInput` sent to the server from the `Input` actions named like the `InputLayout` ones, read through the `aylo.input.read` engine call (no system when the input plugin is not loaded), so a game needs no input code of its own |

The network reads the `network` section of the settings and refuses unknown keys:

| Key | Side | Default | Check |
|-----|------|---------|-------|
| `network.port` | both | 4242 | a whole number from 1 to 65535; 0 also on a server (the system picks a free port) |
| `network.host` | client | `"127.0.0.1"` | must resolve to an address |

`readSettings()` also names the game: when `project.luau` sets no `name`, it sets `name` to `core::layout::gameName()` of
the game folder (`MyGame` for `MyGame/game`; for a pack, its export's folder), if that is a valid file name. A `name`
the project sets must be one (`core::layout::isFileName()`), or the build fails with `Invalid setting 'name'`. The
persistence plugin's library reads it as the default `persistence.folder`.

The `scripts` section is read when the `ScriptingPlugin` is added (step 8) but checked before anything is built, with the
network: `checkKeys({"main", "server", "client", "aliases", "native", "timeout", "memoryLimit"}, "scripts")`; `scripts.native` (a boolean, `true` by default) becomes `ScriptHost::Options::nativeCode`; `scripts.timeout` (seconds, 5 by default, 0 to 3600) becomes `Options::callBudget` and `scripts.memoryLimit` (megabytes, 1024 by default, 0 for no limit) `Options::memoryLimit`, both checked here (`readScriptLimit`) and passed to the runtime (`docs/luau/error-handling.md`, Budgets). The runtime of `project.luau` has fixed limits of its own (5 s, 256 MB, `SettingsLoader`), so a loop there fails the start instead of freezing it. The entries (`scripts.main`, `scripts.server`, `scripts.client`, strings) go to `ScriptingPlugin::Config`; the plugin requires `main`, then `server` if the mode runs the server side, then `client` if it runs the client side (`runsServer`/`runsClient` of the run mode, so standalone runs all three). With none set, `main` defaults to `"main"` and a missing file only warns; a missing explicit entry fails the build naming `scripts.<key>`. `scripts.aliases` is an
open-ended table, so `readScriptAliases` lists it with `Settings::keys()`. Each value must be a string, and each alias is
tried alone on a `scripting::modules::ScriptResolver`, so the error is a `RuntimeError` naming
`scripts.aliases.<name>` with the resolver's reason (bad name, `scripts`/`self` reserved, target outside `scripts/`). The
map goes to `ScriptingPlugin::Config::aliases`. The game mirrors the aliases in its `.luaurc` for luau-lsp; the engine
does not read that file.

`addPlugins` runs again on every build, so it creates what the plugins own, such as their registries, each time.

### Plugins

`project.luau` names a game's plugins, so two games differ by data, not by an executable. The `Engine` loads the plugin
libraries (`plugin::PluginLoader`), lets them register, then adds the plugins named under `plugins`, by their real name:

```lua
engine.settings.plugins = { "aylo.Physics", "aylo.PhysicsDebug" }
engine.settings.physics.gravity = { 0, 0 }
engine.settings.physicsDebug.drawAll = true
```

A plugin reads its section when it is built, so a section is only checked if its plugin is listed; an unknown key is then
an error, as in `network`. A server and a client list what they need (`engine.isClient` separates them). See
[`../Plugins.md`](../Plugins.md#loading) for the folders, the entry points and the signatures.

### What a game needs

`exporting::selectLibraries()` (`engine/exporting/LibrarySelection`) answers which plugin and backend libraries a game
needs, for an export that ships only those ([`../release/export.md`](../release/export.md)). It reads `project.luau`
for the server side, then for the client side, with `scripting::loadProjectSettings()` as `build()` does, and loads the
libraries of each side as `registerLibraries()` does. It registers them one at a time
(`PluginLoader::registerInto(registrar, registered)`) and compares the plugin names and the backend names
(`LibraryRegistrar::listNames()`) before and after each one, so it knows which library brings what. It keeps:

- the libraries of the plugins a side names, of `aylo.Transform`, and of what they require (each plugin is created from
  its factory to read `getDependencies()`, never built);
- on a client, the libraries of the backends the settings of `Engine::kBackendSettings` name;
- every library of `<game>/plugins/`, checked with `plugin::gamePluginVerifier()` as the `Engine` checks them;
- then what those link, from their `.links` files ([`../Plugins.md`](../Plugins.md#what-a-library-links)).

Each library comes with its reasons (`named in plugins (client)`, `required by aylo.Shader`, `backend 'glfw'
(platform)`, `linked by libaylo-plugin-sprite.dylib`). A name no library brings is an error naming it and those that
exist.

## Assets

Everything a game loads is in `<game>/assets/`, and every path starts there: `engine.assets.texture("ship.png")` reads
`<game>/assets/ship.png`, and the same goes for sounds, fonts, tilemaps, atlases, particle effects and shaders. An asset
is named by this path, the same on every side.

- **The directory is required on a client**, which refuses to start without it, before a window opens. A server can run
  with `project.luau` and `scripts/` alone.
- **A game cannot leave it.** `core::asset::resolveAssetPath()` refuses an absolute path, a path that goes above the
  directory once normalized, and a link that points out of it. The asset is then recorded as failed, like a missing
  file. A `../` that stays inside is fine: a Tiled map in `levels/` names `../backgrounds/a.png`.
- **How the plugins know it.** The `Engine` inserts the `AssetDirectory` resource before it builds them, and each one
  hands its source (`plugins::assetSourceOf()`) to its asset resource. A program without an `Engine` has none: its
  paths are relative to the working directory and nothing is checked.
- **Read through a source.** Every reader (the asset stores, `TextureAssets`, `ShaderAssets`, `AudioAssets`, the atlas
  packer, `CapsuleFiles`) reads through a `core::vfs::FileSource`: `read()`, `exists()`, `list()`, and `directory()`,
  the folder on disk when there is one. In development it is a `core::vfs::DirectorySource` on `<game>/assets/`, with
  the checks above; an exported game will read its pack instead ([`../release/export.md`](../release/export.md),
  EXP-06 and EXP-07). What needs a file on disk asks `directory()`: hot reload follows only a folder, and a sound is
  opened by its path when it has one (a streamed music keeps reading it), from its bytes otherwise.
- **Named by a script.** A path a script writes where an asset id goes (a field, a call's argument, a default) is
  loaded as a capsule's is: the bridge records it (`scripting::asset::NamedAssets`), and after every frame, and once
  after the build, `Engine::loadNamedAssets()` hands the new paths to the `AssetLoaders` resource
  (`plugins/AssetLoaders.hpp`, filled by the asset plugins). Between two frames, a loader may change any resource; a
  path no plugin loads (a name such as `game.ship`) is skipped, and one that fails is reported once on `std::cerr`.

## Reloading

Two ways of changing a running game: a full rebuild of the `App`, and an in-place swap of what a script file declares.
Both are driven by the `HotReloader` of `core` (`core/reload/`), which the `Engine` owns.

While it follows the files, the `Engine` also writes the luau-lsp types of the game, `<game>/types/aylo.d.luau`
(`ScriptHost::generateTypes()`), at the end of each build and after a reload that changed something, when the text
differs; a file it cannot write is a warning.

### The reloader

A `core::reload::Reloadable` names the files it follows (`watched()`) and applies the changed ones (`reload()`), which
returns a `ReloadOutcome`: `kApplied`, `kFailed` (the old version is kept) or `kNeedsRebuild`. The `HotReloader` polls
each reloadable's `FileWatcher` every 250 ms, by modification time and size, and reports a file only after it has the
same stamp on two looks in a row, so a half-written save is not read. A removal is reported at once. It times each
reload, catches an exception as a failure and logs one line:
`[HotReload] scripts: applied in 3.2 ms (modified scripts/ship.luau): system ship.move, component Ship`.
A new hot-reloaded feature is a new `Reloadable` added to the reloader, nothing else.

### Who watches what

- `ProjectReloadable` follows `project.luau`. It runs the file again to check it loads: if not, the reload fails and the
  game keeps its settings; if so, it asks for a rebuild.
- `ScriptsReloadable` follows `scripts/**/*.luau` and makes one `ScriptHost::reloadModules(changed, removed)` call per
  change set (a batch). A script is known by its chunk name, `scripts/<key>` (the path in the game folder; also the
  owner of what it declares and the name in errors). The scripts are modules of a `luau::ModuleLoader`, and a batch is
  one staging area and one loader transaction:
  - The loaded modules among the changed and removed files are the seeds; `loader.dependents(seeds)` adds everything
    that requires them, directly or not, dependencies first. A changed file no module loaded is ignored, unless the
    host adopts new files (`setAdoptsNewFiles`; the plugin sets false, so with entry points the file is ignored until a module requires it).
  - The affected modules are invalidated and required again in that order; one that an earlier module required is
    already cached and is skipped. The new source of a changed file is given to the resolver as a one-shot override.
  - The host keeps the roots, the modules required from outside (`ScriptHost::require`). After the run, the modules no
    root reaches (`reachableFrom`) are unloaded; what they declared goes away like what a deleted file declared (a
    component means a rebuild). A deleted file stops being a root; a module that still requires it fails with "not
    found".
  - Any failure (a script error, a cycle, a missing file) rolls the loader back and keeps the old systems, plugins and
    cache: the old code keeps running. `reloadScript` and `removeScript` are batches of one file.
  Every script of the batch runs in the staging area, committed only if all of them ran; their systems replace the previous ones of
  the same name through `Schedules::replaceSystems` (a system that moved from one script of the batch to another is
  a replacement, not a removal), which restores the old schedule if the new one has a cycle. A change
  that cannot be patched asks for a rebuild: a changed component layout, a new replicated component, a removed component,
  a system that changes phase or whose name another script owns, a deleted file.
- Plugins add their own through the `HotReload` resource (`plugins/HotReload.hpp`, like `AssetDirectory`): the
  `ShaderPlugin` adds a `ShaderReloadable`, the `CapsulePlugin` a `CapsuleReloadable`. The reloader is cleared on each build and the plugins add theirs again.

### In the loop

`run()` calls `App::runFrame()`, reads `App::takeExit()` (an exit wins over a reload), loads the assets the scripts
named during the frame ([Assets](#assets)), polls the reloader, then rebuilds
if a reload asked for it or `requestReload()` was called (an atomic flag, safe from another thread). Reloads therefore
run between two frames, on the main thread, which is the renderer's.

- **On/off.** `engine.settings.hotReload`, true by default in a debug build. Off: no `HotReload` resource, no polling.
- **Full rebuild.** Everything in the world is lost: entities, resources, the server's clients and the client's
  connection. The old `App` is destroyed before the new one is built, so the window and the socket are released. The
  plugin libraries stay loaded. The engine logs why.
- **Changing the mode.** `requestReload(mode, args)` is `requestReload()` with a new run mode and command line for the
  next build (the game directory stays). It is for a tool that switches a running game between sides: the editor, from
  standalone to a client of its server and back. The command line is checked when it is requested (`RuntimeError`).
  If the build with the new setup fails, the engine logs why and builds again with the setup it had, so the program
  keeps a game whatever the new mode needs (assets, a resolvable host).
- **Errors.** With hot reload on, a failing rebuild is logged and the engine waits, with no `App`, for the next change of
  the game files to try again. With it off, `run()` throws. A run with a frame limit (`run(maxFrames)`,
  `aylo-runtime --ticks`; it counts frames, not fixed ticks) never waits: a failed rebuild ends it with
  `Engine::kBuildFailedCode`.
- **Client and server.** Each process watches the same folder and reloads itself. A layout change makes both rebuild; a
  side that differs from the other is refused by the manifest check.

## Dependencies

`engine` is a static library (`aylo-engine`), linked into the executable: no plugin links it, so its state, and that
of `luau`, `scripting`, `replication` and `network` below it, lives in the executable once (`AYLO_ENGINE_STATIC`
makes `AYLO_ENGINE_API` expand to nothing; the build refuses a shared library that links one of them). It links
`core`, `ecs` and `plugins` publicly, because `Engine.hpp` and `EngineConfig.hpp` expose the `App`, the `Settings` and
the registries. It links `luau`, `scripting` and `replication` privately. It names no backend: the executables register them, so `engine` never depends
on a `platform-*`, `render-*` or `audio-*` target.
