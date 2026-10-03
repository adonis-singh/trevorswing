#!/usr/bin/env bash
# Full differential test run of one commit on the current test set, every test once per session.
# Uses the commit's head build published by tools/headcheck.sh (data/build-head/<commit>, default the one
# data/build-head/latest points at), reflink-copied into <out>/head so headcheck's pruning cannot remove it during
# the run. Links volumes/.venv into the copy, pins the generated data the tests read (reflink copies of PINNED,
# the rest of data/ linked to the live tree, so an owner regenerating or deleting a file mid-run changes nothing),
# snapshots the main checkout's tests/testset.txt once, then runs tools/verify_sessions.py. Resumes keep that list.
# Output: data/scratch/testset-verify/<short>/{head/,commit,testset.txt,table.txt,results.json,runs/}.
#   tools/verify_run.sh [commit] [N jobs] [test name regex] [verify_sessions.py options, e.g. --resume]
set -eu
REPO=$(dirname "$(git -C "$(dirname "$0")" rev-parse --path-format=absolute --git-common-dir)")
HEADS="$REPO/data/build-head"
REV=$(git -C "$REPO" rev-parse "${1:-$(basename "$(readlink -f "$HEADS/latest")")}")
J=${2:-1}
FILTER=(${3:+-R "$3"})
OUT="$REPO/data/scratch/testset-verify/${REV:0:7}"
PINNED="gta/tuning gta/ledgepaths anim/graph engine/cache"
mkdir -p "$OUT"

pin() {  # <path under data/>: copy it into the head's data/, each parent level a directory of links to the live tree
  local d="$OUT/head.tmp/data" rel="" part
  for part in ${1//\// }; do
    if [ -L "$d" ]; then
      rm "$d"
      mkdir "$d"
      ln -s "$REPO/data$rel"/* "$d/"
    fi
    rel="$rel/$part"
    d="$d/$part"
  done
  rm "$d"
  cp -a --reflink=always "$REPO/data$rel" "$d"
}

if [ ! -d "$OUT/head" ]; then
  [ -d "$HEADS/$REV" ] || { echo "no head build for $REV in $HEADS (tools/headcheck.sh $REV publishes one)"; exit 1; }
  cp -a --reflink=always "$HEADS/$REV" "$OUT/head.tmp"
  find "$OUT/head.tmp/build" -name CTestTestfile.cmake -exec sed -i "s#$HEADS/$REV#$OUT/head#g" {} +
  ln -sfn "$REPO/volumes/.venv" "$OUT/head.tmp/volumes/.venv"  # the wallrun_box_ledge fixture's interpreter (open3d)
  for p in $PINNED; do pin "$p"; done
  mv -T "$OUT/head.tmp" "$OUT/head"
fi
[ -f "$OUT/testset.txt" ] || cp "$REPO/tests/testset.txt" "$OUT/testset.txt"
echo "$REV" > "$OUT/commit"

python3 "$REPO/tools/verify_sessions.py" "$OUT/head/build" "$OUT/testset.txt" "$OUT" -j "$J" "${FILTER[@]}" "${@:4}" |
  tee "$OUT/table.txt"
