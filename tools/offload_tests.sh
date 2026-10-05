#!/usr/bin/env bash
# Runs the CPU-heavy differential tests of a commit on workhorse (12 cores, 31 GB) so this machine stays quiet for
# captures, and brings the logs back to data/scratch/offload/<commit>/.
# Usage: tools/offload_tests.sh [-c commit] [-j heavy jobs] [-l light jobs] --verify [REGEX] [verify_sessions.py options]
#        tools/offload_tests.sh [-c commit] [-j N] --ctest REGEX
#   --verify  tools/verify_sessions.py on the pinned test set: every ctest test once per session (per-session
#             tests) or once (oracles); REGEX limits the tests, e.g. --verify '^state_release$'
#   --ctest   plain `ctest -R REGEX -j N` on the test set the `testset` link names (each test walks all sessions)
# Commit: the committed tree only (default HEAD of the checkout this script is in; -c names another), like
# tools/headcheck.sh. verify_sessions.py is this checkout's, so any commit runs with the VERIFY_* runner overrides. Steps, each idempotent:
#   1. the commit reaches workhorse's clone (~/trevorswing-offload/repo): an incremental git bundle, no remote is added
#   2. the inputs the tests read are rsynced: gta/tuning gta/ledgepaths anim/graph msm2/ledgepaths engine/cache
#      (without textures/drawables) engine/ipl_active.txt, and the recordings the `testset` link names minus
#      video/audio (200 GB the first time, ~50 min on the LAN; recordings are written once, later runs only compare)
#   3. the clone is checked out at the commit and built incrementally (clang, ninja, cmake from the offload toolchain)
#   4. the tests run detached on workhorse (nohup: an ssh drop does not stop them; this script polls and reconnects)
#   5. results.json, table.txt and runs/ (the per-test logs) come back
# Tests run with HOME=~/trevorswing-offload/home, which holds the files the oracles read from ~/Games (the MSM2 exe,
# the prefix DLLs, dxil-spirv, DXVK/vkd3d). Targets that need the GTA exe (stos_test) do not build there: they are
# listed, not fatal, and verify_sessions marks their tests "not built".
set -euo pipefail
HERE=$(cd "$(dirname "$0")" && pwd)
REPO=$(dirname "$(git -C "$HERE" rev-parse --path-format=absolute --git-common-dir)")
HOST=${OFFLOAD_HOST:-workhorse}
O='$HOME/trevorswing-offload'  # expanded on the host
REV=$(git -C "$HERE" rev-parse HEAD)
HEAVY_JOBS=1
LIGHT_JOBS=4
while [ $# -gt 0 ]; do
  case $1 in
    -c) REV=$(git -C "$HERE" rev-parse "$2"); shift 2 ;;
    -j) HEAVY_JOBS=$2; shift 2 ;;
    -l) LIGHT_JOBS=$2; shift 2 ;;
    *) break ;;
  esac
done
MODE=${1:-}
shift || true
case $MODE in
  --verify) [ -n "${1:-}" ] && [ "${1:0:1}" != - ] && { REGEX=(-R "$1"); shift; } || REGEX=() ;;
  --ctest) [ -n "${1:-}" ] || { echo "usage: --ctest REGEX" >&2; exit 2; }; REGEX=(-R "$1"); shift ;;
  *) echo "usage: tools/offload_tests.sh [-c commit] [-j N] [-l N] --verify [REGEX] [options] | --ctest REGEX" >&2; exit 2 ;;
esac
SHORT=${REV:0:9}
OUT="$REPO/data/scratch/offload/$SHORT"
# the remote login shell is fish: every remote command goes through bash
remote() { ssh -n -o ConnectTimeout=15 -o ServerAliveInterval=15 "$HOST" bash -c "'$1'"; }
rsy() { rsync -a --partial -e "ssh -o Compression=no -c aes128-gcm@openssh.com -o ConnectTimeout=15" "$@"; }
retry() { local n=0; until "$@"; do n=$((n + 1)); [ $n -ge 30 ] && return 1; echo "retry $n: $1 ${2:0:60}" >&2; sleep 20; done; }

echo "== 1. commit $SHORT to $HOST"
if ! retry remote "git -C $O/repo cat-file -e $REV^{commit} 2>/dev/null && echo have" | grep -q have; then
  TIP=$(retry remote "git -C $O/repo rev-parse -q --verify refs/offload/tip || true")
  git -C "$REPO" update-ref refs/offload/tip "$REV"
  BASE=()
  [ -n "$TIP" ] && git -C "$REPO" cat-file -e "$TIP^{commit}" 2>/dev/null && BASE=("^$TIP")
  BUNDLE=$(mktemp --suffix=.bundle)
  git -C "$REPO" bundle create "$BUNDLE" refs/offload/tip "${BASE[@]}" 2>&1 | tail -1
  retry rsy "$BUNDLE" "$HOST:trevorswing-offload/offload.bundle"
  rm -f "$BUNDLE"
  retry remote "cd $O/repo && git fetch -q $O/offload.bundle refs/offload/tip:refs/offload/tip"
fi
retry remote "cd $O/repo && git checkout -q --detach $REV"

echo "== 2. build inputs and recordings"
cd "$REPO/data"
retry rsy -R gta/tuning gta/ledgepaths anim/graph msm2/ledgepaths engine/ipl_active.txt \
  --exclude=textures.tsc --exclude=drawables.tsc engine/cache "$HOST:trevorswing-offload/data/"
SET=$(basename "$(readlink -f recordings/testset)")
retry rsy --inplace -W --exclude=video.mp4 --exclude=audio.wav "recordings/$SET/" \
  "$HOST:trevorswing-offload/data/recordings/$SET/"
retry remote "cd $O/data/recordings && ln -sfn $SET testset"
cd "$REPO"

echo "== 3-4. build and run on $HOST"
JOB="$O/jobs/$SHORT-$(date +%s)"
JOBNAME=${JOB##*/}
TMP=$(mktemp)
{
  echo "O=\$HOME/trevorswing-offload"
  echo "export PATH=\$O/venv/bin:\$O/toolchain:\$O/toolchain/cmake-4.1.2-linux-x86_64/bin:\$PATH"
  echo "cd \$O/repo"
  echo "echo build \$(date +%T)"
  echo "HOME=\$O/home cmake --build build -- -j 12 -k 0 > \$O/jobs/$JOBNAME/build.log 2>&1 || true"
  echo "echo build failed targets: \$(grep -c '^FAILED' \$O/jobs/$JOBNAME/build.log); grep -h '^FAILED' \$O/jobs/$JOBNAME/build.log | cut -c1-120 | head"
  echo "echo run \$(date +%T)"
  echo "OUT=\$O/out/$SHORT; mkdir -p \$OUT"
  if [ "$MODE" = --verify ]; then
    echo "HOME=\$O/home VERIFY_LIGHT_JOBS=$LIGHT_JOBS \\"
    echo "  VERIFY_CAPPED='systemd-run --user --scope --quiet -p MemoryMax=4096M -p MemorySwapMax=0' \\"
    echo "  VERIFY_HEAVY='systemd-run --user --scope --quiet -p MemoryMax=20G -p MemorySwapMax=0' \\"
    echo "  python3 \$O/jobs/$JOBNAME/verify_sessions.py build tests/testset.txt \$OUT -j $HEAVY_JOBS $([ $# -gt 0 -o ${#REGEX[@]} -gt 0 ] && printf '%q ' "${REGEX[@]}" "$@") | tee \$OUT/table.txt"
  else
    echo "HOME=\$O/home ctest --test-dir build $(printf '%q ' "${REGEX[@]}") -j $HEAVY_JOBS --output-on-failure > \$OUT/ctest.log 2>&1 || true"
    echo "tail -5 \$OUT/ctest.log"
  fi
} > "$TMP"
retry remote "mkdir -p $JOB"
retry rsy "$TMP" "$HOST:trevorswing-offload/jobs/$JOBNAME/run.sh"
retry rsy "$HERE/verify_sessions.py" "$HOST:trevorswing-offload/jobs/$JOBNAME/"  # this checkout's runner, whatever the commit
rm -f "$TMP"
retry remote "cd $JOB && (nohup setsid bash run.sh > job.log 2>&1 < /dev/null; echo \$? > exit) > /dev/null 2>&1 &"
echo "job $JOB"
SHOWN=0
while ! remote "test -f $JOB/exit" 2>/dev/null; do
  sleep 30
  NOW=$(remote "wc -l < $JOB/job.log" 2>/dev/null || echo "$SHOWN")
  if [ "$NOW" -gt "$SHOWN" ] && remote "tail -n +$((SHOWN + 1)) $JOB/job.log" 2>/dev/null; then SHOWN=$NOW; fi
done
retry remote "tail -n +$((SHOWN + 1)) $JOB/job.log; echo exit \$(cat $JOB/exit)"

echo "== 5. logs to $OUT"
mkdir -p "$OUT"
retry rsy --exclude=roots "$HOST:trevorswing-offload/out/$SHORT/" "$OUT/"
retry rsy "$HOST:trevorswing-offload/jobs/$JOBNAME/" "$OUT/job/"
echo "done: $OUT"
