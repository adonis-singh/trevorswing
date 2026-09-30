#!/usr/bin/env bash
# Builds msm2port and the differential tests with the plugin's mingw toolchain and runs every test .exe under
# Wine (scratch prefix ~/Games/prefixes/selftest) on a session list (default tests/testset.txt), and the same
# tests of the native clang build (gta/plugin/build/linux, from selftest.sh) on the same list; prints both
# summaries per test. Shows whether the Windows binary code linked into TrevorSwingCore.dll gives the same
# bit-exact results as the Linux build.
# Usage: wintests.sh [session-list-file]
set -uo pipefail
ROOT="$(cd "$(dirname "$0")/../../.." && pwd)"
B="$ROOT/gta/plugin/build/wintests"
L="$ROOT/gta/plugin/build/linux"
TS="$(realpath "${1:-$ROOT/tests/testset.txt}")"
cmake --build "$L" -- -k 0 >/dev/null 2>&1
cmake -S "$ROOT" -B "$B" -G Ninja -DCMAKE_TOOLCHAIN_FILE="$ROOT/cmake/mingw.cmake" -DTS_WINDOWS_TESTS=ON -DCMAKE_EXE_LINKER_FLAGS=-static >/dev/null
cmake --build "$B" -- -k 0 2>&1 | grep -E "error|FAILED" | head -20
export WINEPREFIX="$HOME/Games/prefixes/selftest" WINEDEBUG=-all
mkdir -p "$WINEPREFIX"
fail=0
for exe in $(find "$B/tests" -name '*.exe' | sort); do
  name=$(basename "$exe" .exe)
  (cd "$B" && timeout 1800 wine "$exe" "$ROOT/data/recordings" "$TS") >"$B/$name.log" 2>&1
  rc=$?
  nat=$(find "$L/tests" -name "$name" -type f | head -1)
  (cd "$L" && timeout 1800 "$nat" "$ROOT/data/recordings" "$TS") >"$L/$name.log" 2>&1
  nrc=$?
  tr -d '\r' <"$B/$name.log" | grep -v -E "MESA|^[0-9a-f]{4}:(err|fixme)" >"$B/$name.clean.log"
  grep -v -E "dumped core" "$L/$name.log" >"$L/$name.clean.log"
  if cmp -s <(sort "$B/$name.clean.log") <(sort "$L/$name.clean.log"); then same=identical; else same=DIFFERENT; fail=1; fi
  echo "=== $name windows rc=$rc linux rc=$nrc output $same"
  tail -2 "$B/$name.clean.log" | sed 's/^/  /'
done
exit $fail
