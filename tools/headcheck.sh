#!/usr/bin/env bash
# Builds exactly what is committed at HEAD (a detached git worktree, so nobody's uncommitted files matter)
# with the top-level CMake and clang, all targets. Prints PASS, or each failing file with the last commit
# that touched it. Usage: tools/headcheck.sh [commit]   (default HEAD). Exit code 0 = HEAD builds.
set -u
REPO="$HOME/Projects/trevorswing"
WT="$REPO/data/scratch/headcheck/src"
BUILD="$REPO/data/scratch/headcheck/build"
LOG="$REPO/data/scratch/headcheck/build.log"
REV=$(git -C "$REPO" rev-parse "${1:-HEAD}")

# One run at a time: every caller shares this worktree and these ninja dirs.
mkdir -p "$REPO/data/locks" "$(dirname "$WT")"
exec 8>"$REPO/data/locks/headcheck.lock"
flock 8
if [ -d "$WT" ]; then
  git -C "$WT" checkout -q --detach "$REV"
else
  git -C "$REPO" worktree add -q --detach "$WT" "$REV"
fi

cmake -S "$WT" -B "$BUILD" -G Ninja -DCMAKE_CXX_COMPILER=clang++ -DCMAKE_C_COMPILER=clang -DCMAKE_CXX_SCAN_FOR_MODULES=OFF > "$LOG" 2>&1
cfg=$?
if [ $cfg -eq 0 ]; then
  cmake --build "$BUILD" -- -k 0 >> "$LOG" 2>&1
  bld=$?
else
  bld=1
fi
# Windows plugin (mingw), which links msm2port into TrevorSwingCore.dll.
cmake -S "$WT" -B "$BUILD-mingw" -G Ninja -DCMAKE_TOOLCHAIN_FILE="$WT/cmake/mingw.cmake" -DCMAKE_CXX_SCAN_FOR_MODULES=OFF >> "$LOG" 2>&1 &&
  cmake --build "$BUILD-mingw" --target TrevorSwing TrevorSwingCore -- -k 0 >> "$LOG" 2>&1 || bld=1

short=$(git -C "$REPO" log -1 --format='%h %s' "$REV")
if [ $cfg -eq 0 ] && [ $bld -eq 0 ]; then
  echo "PASS $short"
  exit 0
fi
[ $cfg -ne 0 ] && echo "FAIL configure at $short" || echo "FAIL build at $short"
grep -oE '^FAILED: \[code=[0-9]+\] [^ ]+' "$LOG" | sed 's/^FAILED: \[code=[0-9]*\] /  failed target: /' | sort -u | head -12
# Files named in compiler/CMake errors, relative to the worktree, with the commit that last touched them.
grep -E "$WT/[^:( ]+(:[0-9]+)?[:(].*(error|Error)" "$LOG" | grep -oE "$WT/[^:( ]+(:[0-9]+:[0-9]+)?[:(].{0,160}" |
  sed "s#$WT/##" | sort -u | head -12 |
while IFS= read -r line; do
  f=${line%%:*}; f=${f%%(*}
  echo "  $line"
  echo "    last change: $(git -C "$REPO" log -1 --format='%h %s' "$REV" -- "$f" 2>/dev/null)"
done
grep -oE 'undefined reference to `[^'"'"']+' "$LOG" | sed 's/^/  /' | sort -u | head -8
exit 1
