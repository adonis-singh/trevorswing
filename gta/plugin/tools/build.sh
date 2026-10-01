#!/usr/bin/env bash
# Build the plugin from the committed tree (HEAD) only: every gta5 session loads this one DLL, so nobody's
# uncommitted edits may end up in it. Outputs are copied to gta/plugin/build/, where boot.py, gta.sh start and
# gta.sh reload load them from.
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/../../.." && pwd)"
SNAP="$ROOT/data/gta/buildsrc"
OUT="$ROOT/data/gta/buildsnap"
mkdir -p "$SNAP" "$ROOT/gta/plugin/build"
# Refresh the snapshot in place (unchanged files keep their timestamps, so ninja rebuilds only what changed).
TMP="$(mktemp -d)"
trap 'rm -rf "$TMP"' EXIT
REV="$(git -C "$ROOT" rev-parse --short HEAD)"
git -C "$ROOT" archive "$REV" CMakeLists.txt cmake engine/include port tests volumes/runtime gta/plugin | tar -x -C "$TMP"
rsync -rlpc --delete "$TMP/" "$SNAP/"  # no -t: changed files get a new mtime, so ninja rebuilds them
cmake -S "$SNAP" -B "$OUT" -G Ninja -DCMAKE_TOOLCHAIN_FILE="$SNAP/cmake/mingw.cmake" >/dev/null
cmake --build "$OUT" --target TrevorSwing TrevorSwingCore
cp "$OUT/TrevorSwing.asi" "$OUT/TrevorSwingCore.dll" "$ROOT/gta/plugin/build/"
echo "$REV" > "$ROOT/gta/plugin/build/commit"
echo "built from HEAD $REV"
