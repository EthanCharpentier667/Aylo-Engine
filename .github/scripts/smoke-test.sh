#!/bin/sh
# Smoke test of a release zip: checks it the way a user would, by unzipping it into an empty directory and running it.
#
#   .github/scripts/smoke-test.sh <aylo-engine-...zip>
#
# Checks the layout, the hashes of the manifest, the version the runtime reports, the dependencies of runtime/ (with
# check-self-contained.sh), a server started on templates/game with a headless client connecting to it, aylo-sign, aylo-init
# (a game made from each template), an exported game, and the editor (its layout and its version).
# Run it on a machine with no toolchain (a bare container) for the answer that counts. Exits 1 if a check fails.

if [ $# -ne 1 ] || [ ! -f "$1" ]; then
    echo "usage: $0 <release zip>" >&2
    exit 2
fi

here=$(cd "$(dirname "$0")" && pwd)
zip="$(cd "$(dirname "$1")" && pwd)/$(basename "$1")"
work=$(mktemp -d)
server_pid=""
client_pid=""
failures=0

cleanup() {
    [ -n "$client_pid" ] && kill "$client_pid" 2>/dev/null
    [ -n "$server_pid" ] && kill "$server_pid" 2>/dev/null
    rm -rf "$work"
}
trap cleanup EXIT INT TERM

ok() { echo "ok:   $*"; }
warn() { echo "warn: $*"; }
fail() {
    echo "FAIL: $*" >&2
    failures=$((failures + 1))
}

# --- Unzip into an empty directory ------------------------------------------------------------------------------------
mkdir "$work/unzipped" || exit 2
if ! unzip -q "$zip" -d "$work/unzipped"; then
    echo "FAIL: $zip does not unzip" >&2
    exit 1
fi
count=$(find "$work/unzipped" -mindepth 1 -maxdepth 1 | wc -l | tr -d ' ')
root=$(find "$work/unzipped" -mindepth 1 -maxdepth 1 -type d | head -n 1)
if [ "$count" -ne 1 ] || [ -z "$root" ]; then
    echo "FAIL: the zip must hold exactly one folder, it holds $count entries" >&2
    exit 1
fi
ok "unzipped to one folder: $(basename "$root")"

# --- Layout -----------------------------------------------------------------------------------------------------------
runtime="$root/runtime/aylo-runtime"
for file in manifest.json README.md VERSION templates/game/project.luau runtime/licenses/THIRD_PARTY_NOTICES.md \
            editor/licenses/THIRD_PARTY_NOTICES.md; do
    if [ -f "$root/$file" ]; then ok "has $file"; else fail "missing $file"; fi
done
for file in runtime/aylo-runtime tools/aylo-sign tools/aylo-init editor/aylo-editor editor/aylo-runtime; do
    if [ -x "$root/$file" ]; then ok "$file is executable"; else fail "$file is missing or not executable"; fi
done
for folder in runtime/lib runtime/plugins runtime/plugins/backends editor/lib editor/plugins editor/plugins/backends templates/game/scripts templates/game/assets; do
    if [ -d "$root/$folder" ]; then ok "has $folder/"; else fail "missing $folder/"; fi
done
# Every library is a real file, once: a link would be another copy to a tool that flattens them, and loaded twice.
links=$(find "$root" -type l | wc -l | tr -d ' ')
if [ "$links" -eq 0 ]; then ok "no symbolic link"; else fail "$links symbolic links: every library must be a real file"; fi
# lib/ holds what is not a plugin, plugins/ nothing else (the Engine refuses a library that is not one there) but the
# `.links` file of each library (docs/Plugins.md#what-a-library-links).
if ls "$root/runtime/lib" | grep -q 'plugin'; then fail "a plugin is in runtime/lib/"; else ok "runtime/lib/ holds no plugin"; fi
loose=$(find "$root/runtime/plugins" -type f ! -name '*.so' ! -name '*.dylib' ! -name '*.luau' ! -name '*.links' | wc -l | tr -d ' ')
if [ "$loose" -eq 0 ]; then ok "runtime/plugins/ holds plugin libraries only"; else fail "runtime/plugins/ holds $loose files that are not libraries"; fi
# The game export keeps the notices of the binaries it keeps: each binary it may keep has its own.
unnoticed=0
for file in "$runtime" $(find "$root/runtime/plugins" -type f \( -name '*.so' -o -name '*.dylib' \)); do
    if [ ! -f "$root/runtime/licenses/by-library/$(basename "$file").md" ]; then
        unnoticed=$((unnoticed + 1))
        echo "  no notices for $(basename "$file")" >&2
    fi
done
if [ "$unnoticed" -eq 0 ]; then ok "every binary has its notices in runtime/licenses/by-library/"; else fail "$unnoticed binaries have no notices"; fi
# The editor is not in runtime/: a game never ships it. Its folder has the notices of its own binaries, ImGui included.
if [ -f "$root/editor/licenses/by-library/aylo-editor.md" ]; then ok "the editor has its notices"; else fail "editor/licenses/by-library/aylo-editor.md is missing"; fi
if find "$root/runtime" -name 'aylo-editor*' | grep -q .; then fail "the editor is in runtime/, which a game ships"; else ok "runtime/ holds no editor"; fi
if [ -x "$runtime" ]; then
    # --- Version ------------------------------------------------------------------------------------------------------
    reported=$("$runtime" --version | sed -n 1p)
    expected="aylo-engine $(cat "$root/VERSION")"
    if [ "$reported" = "$expected" ]; then ok "--version says '$reported'"; else fail "--version says '$reported', VERSION says '$expected'"; fi
fi
if [ -x "$root/editor/aylo-editor" ]; then
    reported=$("$root/editor/aylo-editor" --version | sed -n 1p)
    expected="aylo-engine $(cat "$root/VERSION")"
    if [ "$reported" = "$expected" ]; then ok "the editor's --version says '$reported'"; else fail "the editor's --version says '$reported', VERSION says '$expected'"; fi
fi

# --- Manifest: the hash of every file ----------------------------------------------------------------------------------
if command -v jq >/dev/null 2>&1; then
    if command -v sha256sum >/dev/null 2>&1; then hasher="sha256sum"; else hasher="shasum -a 256"; fi
    bad=0
    listed=0
    for entry in $(jq -r '.files[] | .path + "|" + .sha256' "$root/manifest.json"); do
        file=${entry%%|*}
        want=${entry##*|}
        listed=$((listed + 1))
        have=$($hasher "$root/$file" 2>/dev/null | cut -d ' ' -f 1)
        if [ "$have" != "$want" ]; then
            fail "manifest: $file has hash '$have', the manifest says '$want'"
            bad=$((bad + 1))
        fi
    done
    present=$(find "$root" \( -type f -o -type l \) ! -name manifest.json | wc -l | tr -d ' ')
    [ "$listed" -eq "$present" ] || fail "manifest lists $listed files, the zip holds $present"
    [ "$bad" -eq 0 ] && [ "$listed" -eq "$present" ] && ok "manifest: $listed files match their hash"
    contract=$(jq -r '.launcher_contract // empty' "$root/manifest.json")
    case $contract in
        ''|*[!0-9]*) fail "the manifest has no launcher_contract (a number): '$contract'" ;;
        *) ok "the manifest says launcher contract $contract" ;;
    esac
else
    warn "jq is not installed: the hashes of the manifest are not checked"
fi

# --- Nothing outside the zip ------------------------------------------------------------------------------------------
check="$here/check-self-contained.sh"
if [ -f "$check" ]; then
    # The whole folder: the tools find their libraries in runtime/, which holds the libraries of the zip.
    if bash "$check" "$root"; then
        ok "the runtime and the tools depend on nothing outside the zip"
    else
        fail "something resolves outside the zip (listed above)"
    fi
else
    warn "$check does not exist: the dependencies of the runtime are not checked"
fi

# --- A server and a headless client -----------------------------------------------------------------------------------
port=$((20000 + $$ % 20000))
game="$root/templates/game"
if [ -x "$runtime" ]; then
    # The server's output is a file, so its stdio is buffered: without line buffering a player joining is not seen
    # until the server stops.
    if command -v stdbuf >/dev/null 2>&1; then
        stdbuf -oL "$runtime" --server "$game" --port "$port" > "$work/server.log" 2>&1 &
        watch_connection=1
    else
        "$runtime" --server "$game" --port "$port" > "$work/server.log" 2>&1 &
        watch_connection=0
        warn "no stdbuf: the server's output is buffered, so the client connecting is not checked, only that both stay up"
    fi
    server_pid=$!
    sleep 2
    if kill -0 "$server_pid" 2>/dev/null; then
        ok "the server on templates/game is running"
    else
        fail "the server exited: $(cat "$work/server.log")"
        server_pid=""
    fi

    if [ -n "$server_pid" ]; then
        "$runtime" "$game" --port "$port" --headless > "$work/client.log" 2>&1 &
        client_pid=$!
        connected=0
        waited=0
        while [ "$waited" -lt 10 ]; do
            sleep 1
            waited=$((waited + 1))
            if ! kill -0 "$client_pid" 2>/dev/null; then
                break
            fi
            if [ "$watch_connection" -eq 1 ] && grep -q "client connected" "$work/server.log"; then
                connected=1
                break
            fi
            if [ "$watch_connection" -eq 0 ] && [ "$waited" -ge 4 ]; then
                break
            fi
        done
        if ! kill -0 "$client_pid" 2>/dev/null; then
            fail "the headless client exited: $(cat "$work/client.log")"
            client_pid=""
        elif [ "$watch_connection" -eq 1 ]; then
            if [ "$connected" -eq 1 ]; then ok "the server saw the client connect"; else fail "the server never saw the client: $(cat "$work/server.log")"; fi
        else
            ok "the headless client is running"
        fi
        if kill -0 "$server_pid" 2>/dev/null; then ok "the server is still running"; else fail "the server stopped: $(cat "$work/server.log")"; fi
    fi
fi

# --- aylo-sign ---------------------------------------------------------------------------------------------------------
mkdir "$work/keys"
if (cd "$work/keys" && "$root/tools/aylo-sign" keygen smoke >/dev/null 2>&1) && [ -s "$work/keys/smoke.pub" ] && [ -s "$work/keys/smoke.key" ]; then
    ok "aylo-sign keygen makes a key pair"
else
    fail "aylo-sign keygen did not make smoke.pub and smoke.key"
fi

# --- New games (tools/aylo-init) --------------------------------------------------------------------------------------
# One per template, with a name that needs escaping, then a server started on the default one.
mkdir "$work/new"
for template in $(ls "$root/templates"); do
    if (cd "$work/new" && "$root/tools/aylo-init" "The \"$template\"" --template "$template" --output "$template" > "$work/init.log" 2>&1) &&
        grep -qF "window.title = \"The \\\"$template\\\"\"" "$work/new/$template/project.luau"; then
        ok "aylo-init makes a game from templates/$template"
    else
        fail "aylo-init made no game from templates/$template: $(cat "$work/init.log")"
    fi
done
if (cd "$work/new" && "$root/tools/aylo-init" "Again" --output game >/dev/null 2>&1); then
    fail "aylo-init wrote over a folder that exists"
else
    ok "aylo-init refuses a folder that exists"
fi
if "$runtime" --server --ticks 30 "$work/new/game" --port 0 > "$work/new.log" 2>&1; then
    ok "the new game starts"
else
    fail "the new game does not start: $(cat "$work/new.log")"
fi

# --- An exported game (tools/aylo-export) -------------------------------------------------------------------------
# What a game developer ships: the template exported with the zip's runtime, then run from the export alone.
exporter="$root/tools/aylo-export"
if [ -x "$exporter" ]; then
    mkdir -p "$work/MyGame"
    cp -R "$root/templates/game" "$work/MyGame/game"
    if "$exporter" "$work/MyGame/game" "$work/exports" > "$work/export.log" 2>&1; then
        ok "aylo-export exported templates/game"
    else
        fail "aylo-export failed: $(cat "$work/export.log")"
    fi
    exported="$work/exports/MyGame"
    for file in MyGame game.pak export.json licenses/THIRD_PARTY_NOTICES.md play.sh; do
        if [ -f "$exported/$file" ]; then ok "the export has $file"; else fail "the export has no $file"; fi
    done
    # Only the libraries export.json lists, and each one it lists.
    listed=$(grep -c '"file": "plugins/' "$exported/export.json" 2>/dev/null || true)
    shipped=0
    unlisted=0
    for library in $(cd "$exported" && find plugins -type f \( -name '*.so' -o -name '*.dylib' \) 2>/dev/null); do
        shipped=$((shipped + 1))
        grep -q "\"file\": \"$library\"" "$exported/export.json" || { unlisted=$((unlisted + 1)); echo "  not in export.json: $library" >&2; }
    done
    if [ "$unlisted" -eq 0 ] && [ "$shipped" -eq "$listed" ]; then
        ok "the export ships the $shipped libraries export.json lists, and no other"
    else
        fail "the export ships $shipped libraries, export.json lists $listed ($unlisted not listed)"
    fi
    all=$(find "$root/runtime/plugins" -type f \( -name '*.so' -o -name '*.dylib' \) | wc -l | tr -d ' ')
    if [ "$shipped" -lt "$all" ]; then ok "the export keeps $shipped of the $all libraries of runtime/plugins/"; else fail "the export keeps every library ($shipped of $all)"; fi
    if [ -f "$check" ]; then
        if bash "$check" "$exported" > "$work/export-check.log" 2>&1; then
            ok "the export depends on nothing outside its folder"
        else
            fail "something of the export resolves outside it: $(cat "$work/export-check.log")"
        fi
    fi
    # The program alone, started from another folder: it finds game.pak next to itself. A client through play.sh.
    if [ -x "$exported/MyGame" ] && command -v stdbuf >/dev/null 2>&1; then
        port=$((port + 1))
        (cd "$work" && stdbuf -oL "$exported/MyGame" --server --port "$port" > "$work/export-server.log" 2>&1) &
        export_server=$!
        sleep 2
        "$exported/play.sh" --port "$port" --headless > "$work/export-client.log" 2>&1 &
        export_client=$!
        joined=0
        for _ in 1 2 3 4 5 6 7 8 9 10; do
            sleep 1
            if grep -q "client connected" "$work/export-server.log"; then joined=1; break; fi
        done
        if [ "$joined" -eq 1 ]; then
            ok "the exported server, run from its pack, saw the exported client connect"
        else
            fail "the exported server never saw the client: $(cat "$work/export-server.log") $(cat "$work/export-client.log")"
        fi
        kill "$export_client" "$export_server" 2>/dev/null || true
        pkill -f "$exported/MyGame" 2>/dev/null || true
    else
        warn "no stdbuf: the exported game is not run (its output would be buffered)"
    fi
else
    fail "tools/aylo-export is missing or not executable"
fi

echo
if [ "$failures" -eq 0 ]; then
    echo "smoke test passed: $(basename "$zip")"
    exit 0
fi
echo "smoke test FAILED: $failures checks" >&2
exit 1
