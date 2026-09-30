#!/usr/bin/env bash
# Native build and run of airtest.cpp against the committed port (the snapshot tools/build.sh refreshes).
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/../../.." && pwd)"
SNAP="$ROOT/data/gta/buildsrc"
OUT="$ROOT/data/gta/airtest"
[ -d "$SNAP/port" ] || { echo "run gta/plugin/tools/build.sh first" >&2; exit 1; }
mkdir -p "$OUT"
(cd "$OUT" && gcc -c -O2 -mavx2 -mno-fma -ffp-contract=off -fno-builtin -w "$SNAP"/port/math/wine/*.c)
g++ -std=c++20 -O2 -mavx2 -mno-fma -ffp-contract=off -I"$SNAP/port/include" -I"$SNAP/port" \
  -I"$ROOT/gta/plugin/src" -I"$ROOT/volumes/runtime" \
  "$ROOT/gta/plugin/tools/airtest.cpp" "$ROOT/gta/plugin/src/msm2host/air.cpp" \
  "$SNAP/port/state/air_exit.cpp" "$SNAP/port/state/swing_start.cpp" $(ls "$SNAP"/port/math/*.cpp) "$OUT"/*.o \
  -o "$OUT/airtest"
"$OUT/airtest"
