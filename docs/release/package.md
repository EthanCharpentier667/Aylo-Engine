# The release package

What a game developer downloads, how `xmake package-release` makes it and how it is checked. The plan and the decisions
are in [`plan.md`](plan.md).

## Layout

One zip per platform and architecture, named `aylo-engine-<version>-<os>-<arch>.zip` (`os` is `linux`, `macos` or
`windows`, `arch` `x86_64` or `arm64`), holding one folder of the same name:

```
aylo-engine-<version>-<os>-<arch>/
├── runtime/                 what a game ships
│   ├── aylo-runtime(.exe)
│   ├── lib/                 the shared libraries that are not plugins: `ecs`, the contracts and the C++ runtime (the
│   │                        other engine modules are static, inside aylo-runtime)
│   ├── plugins/             the plugin libraries, real files; the engine scans this folder
│   │   └── backends/        the platform, renderer and audio backends, scanned too
│   └── licenses/            THIRD_PARTY_NOTICES.md, and by-library/<file>.md: the notices of each binary
├── editor/                  aylo-editor(.exe) next to a copy of runtime/ (its own lib/, plugins/, licenses/)
├── tools/aylo-sign(.exe)   aylo-export(.exe): signs the game plugins, exports a game ([`export.md`](export.md))
├── templates/game/          a game that runs, from examples/games/template/game/
├── templates/star_catcher/  the manual's Quickstart game, from examples/games/star_catcher/game/
├── templates/atelier/       the 3D demo, from examples/games/atelier/game/
├── manual/                  the manual, built for offline reading, with the version of the zip
├── README.md  LICENSE  VERSION
└── manifest.json
```

The engine looks for `plugins/` and `plugins/backends/` next to the executable, so `runtime/` works wherever it is copied.
The build folder has the same layout (`build/<platform>/<arch>/<mode>/`), so what runs there runs in the zip. No file of
the zip is a symbolic link: every library is one real file, in the one folder that holds it. On Windows, which has no
rpath, the DLLs of `lib/` sit next to the executable instead (there is no `lib/` folder in the zip), which is where
the DLLs of `plugins/` find them. How a binary finds its libraries is in
[`self-contained.md`](self-contained.md#how-the-build-gets-there).
The editor has its own `editor/` folder, outside `runtime/`, so that shipping the runtime never ships it. It is a copy of
`runtime/` with `aylo-editor` next to `aylo-runtime`: the layout of the build folder, where the editor loads the plugins
next to itself and starts that `aylo-runtime` as the server of the game it plays, so nothing of the engine changes for
the zip. On Windows the plugins it links (graphics, capsule, particle, shader and what they need) also sit next to it, as
transform and input do next to `aylo-runtime`. Its `licenses/` lists ImGui too. The copy costs about the size of
`runtime/` again; its export (*File > Export...*) takes `../runtime/`, the one a game ships.

The notices are made, not written by hand (`xmake/modules/third_party_notices.lua`). A binary contains the packages of
its target and those of the static modules it links (`aylo-runtime` holds Luau, Asio and libsodium through `engine`,
`luau` and `network`); a library `lib/` takes from the system (the Vulkan loader and MoltenVK on macOS, the GCC runtime on
Linux) has its own entry. `licenses/by-library/<file>.md` holds the rows of one binary, and `THIRD_PARTY_NOTICES.md` all
of them. A package the table does not know stops the release, so the notices cannot fall behind the build;
`xmake check-notices` makes the same check on every shipped target without a build, and CI runs it on each pull
request. The game export keeps the files of the binaries it keeps ([`export.md`](export.md)); the smoke test checks
that every binary it may keep has one.

The names of the layout are written once per language: `src/aylo/core/layout/Layout.hpp` for the engine and its
tools, `xmake/modules/layout.lua` for the build and this task. The smoke test checks them end to end.

`manifest.json` holds the `version` (a nightly build is `<version>-nightly.<commit>`), the `commit`, the `platform` and
`arch`, the `toolchain`, the `library_abi` and the `sha256` of every other file of the zip. Its version, commit,
toolchain and ABI are read from `aylo-runtime --version`, so it cannot disagree with the binary.

A `-symbols` zip next to it holds the debug information of the binaries (`.debug` files on Linux, `.pdb` on Windows). It
is only made when the build has some: a release build is stripped at link time, so there may be none.

## The version

One place: `set_version` in the root `xmake.lua`. `aylo-runtime --version` prints it:

```
aylo-engine 0.1.0
commit: 772b71bd
toolchain: clang 21.1.0
library ABI: 1
```

A nightly build is configured with `xmake f --nightly=<commit>`, which makes the version `0.1.0-nightly.<commit>`.
`AYLO_COMMIT` gives the commit to a build made without git. The code is `xmake/modules/engine_version.lua`; the format
is `aylo::core::version::describe` (`src/aylo/core/version/`).

## Making it

```sh
xmake f -y -m release
xmake package-release            # builds aylo-runtime, aylo-sign and aylo-export first (--no-build to skip), then packages
```

The output is in `build/package/`. Options: `--no-build` packages what is already built, `--no-manual` leaves the manual
out. Without it the task needs `uvx`, from [uv](https://docs.astral.sh/uv/), and stops at once when it is not
installed: a release never misses its manual silently. The task refuses a build that is not a release build.
It then:

1. copies the runtime, `lib/` and `plugins/` as the build made them, leaving out the libraries made for the tests,
   adds the C++ runtime to `lib/` (Linux, with `patchelf`) and sets the search paths of the executable and the tool to
   the folders of the zip (`$ORIGIN/lib:$ORIGIN/plugins`, and `$ORIGIN/../runtime/lib:$ORIGIN/../runtime/plugins` for
   `tools/aylo-sign` and `tools/aylo-export`; on Windows their DLLs are copied next to them);
2. adds the licenses, the template game, the manual, the README, the version and the license of the repository (with a
   warning when the repository has none);
3. strips what is not stripped and keeps the debug information apart;
4. runs `.github/scripts/check-self-contained.sh` (`.ps1` on Windows) on `runtime/`, when it exists: a missing script is a
   warning, a failing one stops the package;
5. writes `manifest.json` and makes the zips.

## Checking it

`.github/scripts/smoke-test.sh <zip>` (`.ps1` on Windows) behaves like a user: it unzips into an empty directory and
checks the layout and the hashes of the manifest, the version the runtime reports, the dependencies of `runtime/`, a
server started on `templates/game` and a headless client connecting to it, `aylo-sign keygen`, and a game exported with
`tools/aylo-export` (its layout, only the libraries its `export.json` lists, nothing outside it, its server and client
run from its pack, [`export.md`](export.md)). Run it on a machine
with no toolchain, such as a bare container, for the answer that counts.

The server's output goes to a file, and a program's output to a file is buffered, so a player joining reaches the log
only when the server stops. The shell script runs the server under `stdbuf -oL` to see it, and so checks the connection
on Linux; on macOS (no `stdbuf`) and on Windows it only checks that the server and the client stay up, and says so. A
log line from the engine on stderr when a client connects would make the check the same everywhere.
