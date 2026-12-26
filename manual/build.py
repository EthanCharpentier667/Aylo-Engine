#!/usr/bin/env python3
"""Builds the manual (manual/) and the developer documentation (docs/) with the version of the engine they describe.

Run it with the Python of Zensical, which uv downloads:

    uvx --from zensical python manual/build.py offline --version 0.3.0-alpha.1 --out manual/site
    uvx --from zensical python manual/build.py site --out build/site [--release v0.2.0-alpha.1 ...]

`offline` makes the manual of a release zip: it opens from a folder, without a server. `site` makes the whole site
published to GitHub Pages (docs/release/release-process.md): a folder per release and one for this commit (`nightly/`),
a version selector, and at the old addresses a redirection to the last release. Each release is built again from its
tag, so nothing has to be kept between two publications.

While writing, `uvx zensical serve -f manual/mkdocs.yml` is enough: it has no version.
"""

import argparse
import json
import re
import shutil
import subprocess
import sys
import tempfile
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
URL = "https://ethancharpentier667.github.io/Aylo-Engine/"
NIGHTLY = "nightly"
LATEST = "latest"
# The two sites: the folder of their sources, where they go in the published site, the name in their notices.
SITES = [("manual", "", "manual"), ("docs", "engine/", "developer documentation")]


def git(*arguments: str) -> str:
    return subprocess.run(["git", "-C", str(ROOT), *arguments], check=True, capture_output=True, text=True).stdout


def engine_version() -> str:
    """The version `xmake.lua` declares, the only place it is written."""
    found = re.search(r'^set_version\("([^"]+)"', (ROOT / "xmake.lua").read_text(encoding="utf-8"), re.MULTILINE)
    if not found:
        sys.exit("manual/build.py: xmake.lua declares no version (set_version)")
    return found.group(1)


def precedence(tag: str) -> tuple:
    """A key that sorts versions as SemVer does: a prerelease before its release, numbers as numbers."""
    core, _, prerelease = tag.removeprefix("v").partition("-")
    identifiers = [(0, int(part), "") if part.isdigit() else (1, 0, part) for part in prerelease.split(".") if part]
    return tuple(int(part) for part in core.split(".")), not prerelease, identifiers


def build(sources: Path, out: Path, settings: dict) -> None:
    """Builds the site of the folder `sources` into `out`, its mkdocs.yml completed by `settings`."""
    with tempfile.TemporaryDirectory() as name:
        # Zensical wants paths relative to its configuration: it works on a copy, and the sources stay as they are.
        folder = Path(name)
        shutil.copytree(sources, folder / "sources", ignore=shutil.ignore_patterns("site"))
        shutil.copytree(ROOT / "manual" / "overrides", folder / "overrides")
        pages = "sources/pages" if (sources / "pages").is_dir() else "sources"
        # JSON is YAML: the settings are merged over the file's, so a release from before them gets them too.
        made = {"INHERIT": "sources/mkdocs.yml", "docs_dir": pages, "site_dir": "site", "theme": {"custom_dir": "overrides"}}
        config = folder / "mkdocs.yml"
        config.write_text(json.dumps(made | settings), encoding="utf-8")
        subprocess.run([sys.executable, "-m", "zensical", "build", "-f", str(config)], check=True)
        shutil.rmtree(out, ignore_errors=True)
        shutil.copytree(folder / "site", out)


def settings_of(version: str) -> dict:
    """What every built site has: the version, at the bottom of each page."""
    return {"copyright": f"AYLO Engine {version}"}


def build_offline(version: str, out: Path) -> None:
    name = re.search(r"^site_name: (.+)$", (ROOT / "manual" / "mkdocs.yml").read_text(encoding="utf-8"), re.MULTILINE)
    settings = settings_of(version)
    settings["site_name"] = f"{name.group(1) if name else 'AYLO Engine Manual'} {version}"
    # Links to files, not to folders: a browser lists a folder instead of opening its index.html.
    settings["plugins"] = ["search", "offline"]
    build(ROOT / "manual", out, settings)


def redirect(page: Path, target: str) -> None:
    """Writes at `page` a redirection to `target`, relative to it, that keeps the anchor of the address."""
    page.parent.mkdir(parents=True, exist_ok=True)
    page.write_text(
        "<!doctype html>\n<html>\n<head>\n<meta charset=\"utf-8\">\n<title>Redirecting</title>\n"
        f'<link rel="canonical" href="{target}">\n'
        f'<script>location.replace("{target}" + location.search + location.hash)</script>\n'
        f'<meta http-equiv="refresh" content="1; url={target}">\n</head>\n'
        f'<body><a href="{target}">This page has moved.</a></body>\n</html>\n',
        encoding="utf-8",
    )


def pages_of(site: Path) -> set[Path]:
    return {page.parent.relative_to(site) for page in site.rglob("index.html")}


def build_versions(site: tuple[str, str, str], out: Path, releases: list[tuple[str, Path]], commit: str) -> None:
    """Builds one of the SITES for each of `releases` (newest first: its version and its sources) and for `commit`."""
    folder, prefix, name = site
    latest = releases[0][0] if releases else NIGHTLY
    root = out / prefix
    jobs = []
    entries = [(NIGHTLY, f"{NIGHTLY} ({commit})", ROOT), *((version, version, tree) for version, tree in releases)]
    for version, title, tree in entries:
        settings = settings_of(title)
        settings["site_url"] = f"{URL}{prefix}{version}/"
        settings["extra"] = {"version": {"provider": "mike", "default": LATEST}}
        if version != latest:
            settings["extra"] |= {
                "aylo_notice": f"This is the {name} of the engine under development, ahead of the last release."
                if version == NIGHTLY
                else f"This is the {name} of an older version of the engine, {version}.",
                "aylo_notice_link": f"{URL}{prefix}{latest}/",
                "aylo_notice_text": f"Read the one of {latest}.",
            }
        jobs.append((tree / folder, root / version, settings))
    # Each build is a process of its own, in a folder of its own: they run side by side.
    with ThreadPoolExecutor(max_workers=4) as pool:
        list(pool.map(lambda job: build(*job), jobs))
    # The selector of the theme reads the file mike writes.
    versions = [
        {"version": version, "title": title, "aliases": [LATEST] if version == latest else []}
        for version, title, _ in entries
    ]
    (root / "versions.json").write_text(json.dumps(versions, indent=2) + "\n", encoding="utf-8")
    # The addresses from before the versions, and `latest/`: links to them, the launcher's for instance, keep working.
    known = pages_of(root / latest)
    for page in known | pages_of(root / NIGHTLY):
        version = latest if page in known else NIGHTLY
        up = "../" * len(page.parts)
        path = "" if page == Path(".") else f"{page.as_posix()}/"
        redirect(root / page / "index.html", f"{up or './'}{version}/{path}")
        redirect(root / LATEST / page / "index.html", f"{up}../{version}/{path}")


def build_site(out: Path, tags: list[str]) -> None:
    shutil.rmtree(out, ignore_errors=True)
    commit = git("rev-parse", "--short=7", "HEAD").strip()
    with tempfile.TemporaryDirectory() as folder:
        releases = []
        try:
            for tag in sorted(tags, key=precedence, reverse=True):
                tree = Path(folder) / tag
                git("worktree", "add", "--detach", str(tree), tag)
                releases.append((tag.removeprefix("v"), tree))
            # The manual first: its redirections must not take the place of the documentation in engine/.
            for site in SITES:
                build_versions(site, out, releases, commit)
        finally:
            for _, tree in releases:
                git("worktree", "remove", "--force", str(tree))


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    commands = parser.add_subparsers(dest="command", required=True)
    offline = commands.add_parser("offline", help="the manual of a release zip")
    offline.add_argument("--version", default=engine_version(), help="the version it describes (default: xmake.lua's)")
    offline.add_argument("--out", type=Path, required=True)
    site = commands.add_parser("site", help="the published site, every version")
    site.add_argument("--out", type=Path, required=True)
    site.add_argument("--release", action="append", metavar="TAG", help="a release (default: every tag v*)")
    arguments = parser.parse_args()
    if arguments.command == "offline":
        build_offline(arguments.version, arguments.out)
    else:
        build_site(arguments.out, arguments.release or git("tag", "--list", "v*").split())


if __name__ == "__main__":
    main()
