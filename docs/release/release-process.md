# Releasing the engine

How the zips of [`plan.md`](plan.md) are made and published by `.github/workflows/release.yml`. The workflow makes three
things:

| Trigger | Result | Published by |
|---|---|---|
| a tag `vMAJOR.MINOR.PATCH[-prerelease]` | a **draft** GitHub Release: one zip per platform, `SHA256SUMS`, generated notes | a human, in the GitHub interface |
| a push to `main` (not only `docs/`, `manual/` or `.md` files) | the rolling `nightly` prerelease | the workflow |
| a manual run (`workflow_dispatch`) | the zips as workflow artifacts, kept 7 days | nobody: nothing is published |

The workflow never publishes a stable release.

## What each platform job does

On Linux (Ubuntu 22.04, the oldest glibc the zip runs on), macOS (arm64) and Windows:

1. Build in release mode with the tests (`xmake f -y -m release --Tests=y`, `xmake build -y`).
2. `xmake test -v -y`. A failing test stops the platform, and so the release. A tag skips this step when the nightly of
   its commit passed (below).
3. `xmake package-release -y`: the zip `aylo-engine-<version>-<os>-<arch>.zip` and the `-symbols` zip, in
   `build/package/`. It builds the offline manual with `uvx`, which the job installs just before; without it, or without
   `manual/index.html` in the zip (step 5), the job fails.
4. On macOS, check that every binary of the zip has a valid signature ([`signing.md`](signing.md)).
5. The smoke test of the zip (`.github/scripts/smoke-test.sh`, `.ps1` on Windows) in an empty directory.
6. A provenance attestation of each zip (`actions/attest-build-provenance`).

The `publish` job then downloads the three zips, writes `SHA256SUMS` and creates or replaces the release. It is the only
job allowed to write to the repository (`contents: write`).

The build and its tests run again in this workflow rather than being taken from the CI of the same commit: the zip must
come from the tests of the release build, and one path serves the tag, the nightly and the manual run.

A tag does not repeat the tests of its nightly, which are the same: same commit, same release build, same runners. The
`prepare` job looks for a run of this workflow on that commit, from a push to `main`, that succeeded. When it finds one,
the platforms skip the tests, and the run shows a notice with the link to that nightly. In every other case the tests
run: no nightly (a push that changes only docs starts none), one that failed, was cancelled or is still running, or a
lookup that fails. The zips are always built, packaged and smoke tested again: those of the nightly carry its version.

### The compiler

On Linux the build uses clang from apt.llvm.org, plus `g++-13` from the toolchain PPA because Ubuntu 22.04 ships
libstdc++ 12, too old for C++23. The CI (`ci.yml`, the build and the lint jobs) installs the same clang through the same
composite action, `.github/actions/setup-clang`: the version is the default of its `version` input, the only place the
number is written, so what the CI checks is what ships. macOS (Apple Clang) and Windows (MSVC) use the compiler of the
`macos-latest` and `windows-latest` images, in both workflows.

`g++-13` brings libstdc++ 13, older than the one of `ubuntu-latest`: it has no `<print>`, `<generator>` or
`std::ranges::to`, for instance. The CI therefore builds and tests on `ubuntu-22.04` too, so code that needs a newer
library fails on the pull request and not on the tag.

## Cut a version

1. On a branch, raise the version in `xmake.lua` (`set_version`). Until the script API settles the version is `0.x`;
   after that a breaking change to what a script sees raises the major version. Merge it by pull request.
2. Once the commit is on `main` and the CI of `main` is green, tag it and push the tag:

   ```sh
   git switch main && git pull
   git tag -a v0.2.0 -m "v0.2.0"
   git push origin v0.2.0
   ```

   The workflow refuses a tag that is not a version, that is not on `main`, or that differs from the version in
   `xmake.lua`.
   Wait for the nightly of the commit to pass before you tag, and the tag skips the tests, most of its wait.
3. Wait for the workflow. It ends with a **draft** release, `v0.2.0`, holding the three zips and `SHA256SUMS`. A tag with
   a `-` (`v0.2.0-rc.1`) makes a prerelease.
4. Review the draft: the notes (pull requests grouped by label, see `.github/release.yml`; edit them freely), and the
   zips: download one, check it against `SHA256SUMS` and `gh attestation verify <zip> --repo EthanCharpentier667/Aylo-Engine`.
5. Publish the release. This is the only manual step, and it is a human decision. Its manual is then published, and
   becomes the one readers land on ([below](#the-manual-of-each-version)).

To redo a failed release: delete the draft and the tag (`git push --delete origin v0.2.0`), fix, tag again.

## The nightly

After every push to `main` that changes more than docs, the workflow builds, tests, packages and smoke tests the commit,
then replaces the content of the `nightly` prerelease:

- The tag `nightly` moves to the commit (force-pushed with the workflow token, which starts no workflow), the old assets
  are deleted and the new zips and `SHA256SUMS` are uploaded. The URL `releases/tag/nightly` never changes.
- The version is `<version>-nightly.<short sha>`: `aylo-runtime --version` and `manifest.json` say which commit a bug
  report ran.
- It is a prerelease and is not marked latest, so the latest release stays the last version. Its notes say it is
  untested and not for shipping.
- A burst of pushes (merged stacked pull requests) builds only the last: a newer push cancels the build of an older one,
  and a publication that finds `main` already moved on does nothing.
- If a repository rule protects tags, the `nightly` tag must be allowed to move for the workflow.

## The manual of each version

`.github/workflows/manual.yml` publishes the manual and the developer documentation to GitHub Pages, one folder per
version, with `manual/build.py`:

| Address | What |
|---|---|
| `/<version>/`, `/engine/<version>/` | a published release (`0.2.0-alpha.1`), built from its tag |
| `/nightly/`, `/engine/nightly/` | `main`, its commit in the version selector, with a notice that it is ahead of the last release |
| `/latest/<page>/`, `/<page>/`, and the same under `/engine/` | a redirection to that page of the last release, or of the nightly when the release does not have it yet |

- **It runs** after a push to `main` that changes `manual/` or `docs/`, and when a release is published, unpublished or
  deleted. GitHub Pages is only deployed from `main`, so a release starts the workflow again there.
- **Nothing is kept between two runs**: every published release is built again from its tag, with the theme, notices
  and selector of `main`. A draft has no manual yet. A page removed from a release's manual cannot come back.
- **The addresses without a version are a contract**: the launcher links to `getting-started/`, `quickstart/`,
  `engine-calls/` and `editor/` at the root. They are redirections, so they always lead to the last release.
- **The last release** is the highest version in SemVer order, prereleases included while there is nothing else.
- **In a zip**, `xmake package-release` builds the manual of that commit with `manual/build.py offline`: the version of
  the zip is in the title of the site and at the bottom of each page, and the links open files, so it reads without a
  server.

To see the whole site locally, build it, then serve its parent folder under the same name:

```sh
uvx --from zensical python manual/build.py site --out build/www/Aylo-Engine
python3 -m http.server -d build/www      # http://localhost:8000/Aylo-Engine/
```

## The contract with the package task

The workflow assumes the package task (REL-04) behaves as follows; change both sides together.

- `xmake package-release` writes `build/package/aylo-engine-<version>-<os>-<arch>.zip` and, next to it, a zip whose name
  ends in `-symbols.zip`.
- `AYLO_VERSION_SUFFIX`, when not empty, is appended to the version with a `-` (`0.2.0` becomes
  `0.2.0-nightly.1a2b3c4`), in the file names, `--version` and `manifest.json`. A release leaves it empty.
- On macOS, `AYLO_CODESIGN_SCRIPT` names a script the task runs on `runtime/` after stripping and before it writes
  `manifest.json` and the zip (`.github/scripts/codesign-macos.sh <runtime folder>`).
- `.github/scripts/smoke-test.sh <zip>` (`smoke-test.ps1` on Windows) is REL-05's script.

## Not done by the workflow

- Publishing a release, and marking it latest.
- Notarizing the macOS binaries, or signing with a paid certificate ([`signing.md`](signing.md)).
- Running it for a pull request: the CI workflow checks those.
