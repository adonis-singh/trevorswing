#!/usr/bin/env bash
# Build the plugin against the committed tree (HEAD) plus the working copy of gta/plugin/, so the porters'
# uncommitted edits in port/ never end up in the game. Outputs are copied to gta/plugin/build/, where boot.py,
# gta.sh start and gta.sh reload load them from.
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/../../.." && pwd)"
SNAP="$ROOT/data/gta/buildsrc"
OUT="$ROOT/data/gta/buildsnap"
mkdir -p "$SNAP" "$ROOT/gta/plugin/build"
# Refresh the snapshot in place (unchanged files keep their timestamps, so ninja rebuilds only what changed).
TMP="$(mktemp -d)"
trap 'rm -rf "$TMP"' EXIT
git -C "$ROOT" archive HEAD CMakeLists.txt cmake port tests volumes/runtime gta/plugin | tar -x -C "$TMP"
rsync -a --delete --exclude build "$ROOT/gta/plugin/" "$TMP/gta/plugin/"
rsync -rlpc --delete "$TMP/" "$SNAP/"  # no -t: changed files get a new mtime, so ninja rebuilds them
cmake -S "$SNAP" -B "$OUT" -G Ninja -DCMAKE_TOOLCHAIN_FILE="$SNAP/cmake/mingw.cmake" >/dev/null
cmake --build "$OUT" --target TrevorSwing TrevorSwingCore
cp "$OUT/TrevorSwing.asi" "$OUT/TrevorSwingCore.dll" "$ROOT/gta/plugin/build/"
echo "built from HEAD $(git -C "$ROOT" rev-parse --short HEAD) + working gta/plugin"
