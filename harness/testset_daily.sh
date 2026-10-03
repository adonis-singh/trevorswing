#!/bin/bash
# Records one test set at 00:05 on msm2b from the harness owner's worktree (tmux harness-rec).
# Resume transient failures up to five starts; a hook FATAL needs a fix, not another identical boot.
set -u
cd "$(dirname "$0")/.." || exit 1
ROOT=$(dirname "$(git rev-parse --path-format=absolute --git-common-dir)")
LOG=data/scratch/msm2-harness/testset.log
mkdir -p "$(dirname "$LOG")"
pid=""
cleanup() {
  if [ -n "$pid" ]; then
    kill -TERM "$pid" 2>/dev/null || true
    wait "$pid" 2>/dev/null || true
  fi
}
trap cleanup EXIT
trap 'exit 130' INT
trap 'exit 143' TERM
stopped() {
  [ -e "$ROOT/STOP" ] || [ -e "$ROOT/DONE" ] || [ -e "$ROOT/.agent/swarm/msm2-harness/STOP" ]
}
until_time() {
  local left
  while :; do
    stopped && return 1
    left=$(( $1 - $(date +%s) ))
    [ "$left" -gt 0 ] || return 0
    [ "$left" -le 30 ] || left=30
    sleep "$left"
  done
}
while true; do
  target=$(date -d "today 00:05" +%s)
  [ "$target" -gt "$(date +%s)" ] || target=$(date -d "tomorrow 00:05" +%s)
  until_time "$target" || exit 0
  for i in 1 2 3 4 5; do
    stopped && exit 0
    MSM2_OWNER=msm2-harness MSM2_INSTANCE=msm2b python3 -u harness/record_testset.py >> "$LOG" 2>&1 &
    pid=$!
    while kill -0 "$pid" 2>/dev/null; do
      stopped && exit 0
      sleep 5
    done
    status=0
    wait "$pid" || status=$?
    pid=""
    [ "$status" -ne 0 ] || break
    if [ "$status" -eq 78 ]; then
      echo "daily recorder: hook FATAL, stopped without retry" >> "$LOG"
      exit "$status"
    fi
    until_time "$(( $(date +%s) + 60 ))" || exit 0
  done
done
