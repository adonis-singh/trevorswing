#!/usr/bin/env bash
# Full differential test run of one commit on the current test set.
# Builds <commit> (default HEAD) in a detached worktree with clang, links the repo's data/ into it and uses the
# repo's working tests/testset.txt (the set the harness last swapped in), then runs every ctest test verbosely.
# Output: data/scratch/testset-verify/<short>/{build.log,ctest.log,head,testset.txt}; then
# tools/verify_table.py <that dir> prints the per-test table.
#   tools/verify_run.sh [commit] [-j N]
set -eu
REPO="$HOME/Projects/trevorswing"
REV=$(git -C "$REPO" rev-parse "${1:-HEAD}")
J=${2:-6}
SHORT=${REV:0:7}
WT="$REPO/data/scratch/testset-verify/src"
OUT="$REPO/data/scratch/testset-verify/$SHORT"
BUILD="$OUT/build"
mkdir -p "$OUT"

if [ -d "$WT" ]; then
  git -C "$WT" checkout -q --detach "$REV"
else
  git -C "$REPO" worktree add -q --detach "$WT" "$REV"
fi
ln -sfn "$REPO/data" "$WT/data"
cp "$REPO/tests/testset.txt" "$OUT/testset.txt"
cp "$OUT/testset.txt" "$WT/tests/testset.txt"
echo "$REV" > "$OUT/head"

cmake -S "$WT" -B "$BUILD" -G Ninja -DCMAKE_CXX_COMPILER=clang++ -DCMAKE_C_COMPILER=clang > "$OUT/build.log" 2>&1
cmake --build "$BUILD" -- -k 0 >> "$OUT/build.log" 2>&1 || grep -E "^FAILED: " "$OUT/build.log"
ctest --test-dir "$BUILD" -V -j "$J" --timeout 3600 > "$OUT/ctest.log" 2>&1 || true
git -C "$WT" checkout -q -- tests/testset.txt
echo "$OUT"
