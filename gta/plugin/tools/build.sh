#!/usr/bin/env bash
# Build the plugin from the committed tree (HEAD) only: every GTA session (both instances, gta/harness/gtalock.py)
# loads this one DLL, so nobody's uncommitted edits may end up in it. Outputs are copied to gta/plugin/build/, where
# boot.py, gta.sh start and gta.sh reload load them from.
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/../../.." && pwd)"
SNAP="$ROOT/data/gta/buildsrc"
OUT="$ROOT/data/gta/buildsnap"
mkdir -p "$SNAP" "$ROOT/gta/plugin/build" "$ROOT/data/locks"
# One build at a time; the outputs are renamed into place, so a starting game never loads a half-copied DLL.
exec 9>"$ROOT/data/locks/plugin_build"
flock 9
# Refresh the snapshot in place (unchanged files keep their timestamps, so ninja rebuilds only what changed).
TMP="$(mktemp -d)"
trap 'rm -rf "$TMP"' EXIT
REV="$(git -C "$ROOT" rev-parse --short HEAD)"
git -C "$ROOT" archive "$REV" CMakeLists.txt cmake engine/include engine/src/core/cache.cpp engine/src/core/world.cpp \
  engine/src/core/lifted/crt.h engine/src/core/lifted/runtime.h \
  engine/src/physics/collision.cpp engine/src/traversal/engine_world.cpp engine/src/traversal/engine_world.h port tests \
  volumes/runtime gta/plugin | tar -x -C "$TMP"
rsync -rlpc --delete "$TMP/" "$SNAP/"  # no -t: changed files get a new mtime, so ninja rebuilds them
cmake -S "$SNAP" -B "$OUT" -G Ninja -DCMAKE_TOOLCHAIN_FILE="$SNAP/cmake/mingw.cmake" >/dev/null
cmake --build "$OUT" --target TrevorSwing TrevorSwingCore -- -j 8
for f in TrevorSwing.asi TrevorSwingCore.dll; do
  cp "$OUT/$f" "$ROOT/gta/plugin/build/$f.tmp"
  mv "$ROOT/gta/plugin/build/$f.tmp" "$ROOT/gta/plugin/build/$f"
done
echo "$REV" > "$ROOT/gta/plugin/build/commit"
echo "built from HEAD $REV"
