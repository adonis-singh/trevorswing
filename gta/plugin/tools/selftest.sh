#!/usr/bin/env bash
# Builds msm2port natively (clang, top-level flags) and runs the Linux side of the `portcheck` self-test.
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/../../.." && pwd)"
B="$ROOT/gta/plugin/build/linux"
cmake -S "$ROOT" -B "$B" -G Ninja -DCMAKE_CXX_COMPILER=clang++ -DCMAKE_C_COMPILER=clang >/dev/null
cmake --build "$B" --target msm2port >/dev/null
clang++ -std=c++20 -O2 -ffp-contract=off -fno-fast-math -mavx2 -mno-fma -I"$ROOT/port/include" \
  -I"$ROOT/gta/plugin/src" "$ROOT/gta/plugin/tools/selftest_main.cpp" "$ROOT/gta/plugin/src/msm2host/selftest.cpp" \
  "$B/port/libmsm2port.a" -o "$B/selftest"
"$B/selftest"
