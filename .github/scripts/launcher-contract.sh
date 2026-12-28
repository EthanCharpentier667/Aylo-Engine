#!/usr/bin/env bash
# launcher-contract.sh <folder of zips>: writes `launcher-contract-<n>.txt` in the folder, <n> being the
# `launcher_contract` of the manifest of every engine zip there. The release carries that file, so that the launcher knows
# from its name alone whether it can install the release (docs/release/package.md). Needs unzip and jq.
set -euo pipefail

folder=${1:?usage: launcher-contract.sh <folder of zips>}
contract=""
for zip in "$folder"/aylo-engine-*.zip; do
    case "$zip" in *-symbols.zip) continue ;; esac
    if [ ! -f "$zip" ]; then
        echo "error: no engine zip in $folder" >&2
        exit 1
    fi
    found=$(unzip -p "$zip" "$(basename "$zip" .zip)/manifest.json" | jq -r '.launcher_contract // empty')
    if ! [[ "$found" =~ ^[1-9][0-9]*$ ]]; then
        echo "error: the manifest of $(basename "$zip") has no launcher_contract" >&2
        exit 1
    fi
    if [ -n "$contract" ] && [ "$contract" != "$found" ]; then
        echo "error: $(basename "$zip") says launcher contract $found, another zip says $contract" >&2
        exit 1
    fi
    contract=$found
done

file="$folder/launcher-contract-$contract.txt"
cat > "$file" <<EOF
This version of the AYLO Engine needs an AYLO Launcher that knows the launcher contract $contract.
The launcher reads it from the name of this file: there is nothing to download here.
EOF
echo "$file"
