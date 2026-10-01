#!/usr/bin/env bash
# Full differential test run of one commit on the current test set, every test once per session.
# Builds <commit> (default HEAD) with clang in a detached worktree of its own (<out>/src, so runs of different commits
# can overlap), links the repo's data/ and volumes/.venv into it, snapshots the repo's working tests/testset.txt (the
# set the harness last swapped in), then runs tools/verify_sessions.py.
# Output: data/scratch/testset-verify/<short>/{src,build.log,head,testset.txt,table.txt,results.json,runs/}.
# Remove a finished run's worktree with: git worktree remove --force <out>/src
#   tools/verify_run.sh [commit] [N jobs] [test name regex] [verify_sessions.py options, e.g. --resume]
set -eu
REPO="$HOME/Projects/trevorswing"
REV=$(git -C "$REPO" rev-parse "${1:-HEAD}")
J=${2:-1}
FILTER=(${3:+-R "$3"})
SHORT=${REV:0:7}
OUT="$REPO/data/scratch/testset-verify/$SHORT"
WT="$OUT/src"
BUILD="$OUT/build"
mkdir -p "$OUT"

[ -d "$WT" ] || git -C "$REPO" worktree add -q --detach "$WT" "$REV"
ln -sfn "$REPO/data" "$WT/data"
ln -sfn "$REPO/volumes/.venv" "$WT/volumes/.venv"  # the wallrun_box_ledge fixture's interpreter (open3d)
cp "$REPO/tests/testset.txt" "$OUT/testset.txt"
echo "$REV" > "$OUT/head"

cmake -S "$WT" -B "$BUILD" -G Ninja -DCMAKE_CXX_COMPILER=clang++ -DCMAKE_C_COMPILER=clang > "$OUT/build.log" 2>&1
cmake --build "$BUILD" -- -k 0 >> "$OUT/build.log" 2>&1 || grep -E "^FAILED: " "$OUT/build.log"
python3 "$REPO/tools/verify_sessions.py" "$BUILD" "$OUT/testset.txt" "$OUT" -j "$J" "${FILTER[@]}" "${@:4}" | tee "$OUT/table.txt"
