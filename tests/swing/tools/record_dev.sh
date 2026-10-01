#!/usr/bin/env bash
# Records port-swing dev sessions under the MSM2 lock. Waits for the lock, never touches a game or lock it
# does not own: a game session that already exists when the lock is taken belongs to someone else, so the
# lock is released again and the script waits. Only sessions created after taking the lock are stopped.
# Uses only the swing specs so conflicts in other workstreams' specs do not block dev recordings.
# Usage: [DEV_SPECS="a.spec b.spec"] tests/swing/tools/record_dev.sh NAME SAVE PAD HERO [NAME SAVE PAD HERO]...
set -euo pipefail
cd "$(dirname "$0")/../../.."
OWNER=port-swing
SPECS=()
for s in ${DEV_SPECS:-harness/hook/specs/testset/swing*.spec}; do SPECS+=(--spec "$s"); done
while true; do
  until python3 harness/msm2.py lock "$OWNER"; do sleep 60; done
  LOCK_T=$(date +%s)
  tmux has-session -t msm2 2>/dev/null || break
  echo "record_dev: a game session exists that this script did not start; waiting" >&2
  python3 harness/msm2.py unlock
  sleep 120
done
export MSM2_OWNER=$OWNER
stop_own() {
  [ "$(head -1 data/locks/msm2/owner 2>/dev/null)" = "$OWNER" ] || return 0
  tmux has-session -t msm2 2>/dev/null || return 0
  [ "$(tmux display -p -t msm2 '#{session_created}')" -ge "$LOCK_T" ] || return 0
  # msm2.py start can fail before recording the gamescope PID (pane still "tmux: server"); the session was
  # started under our lock, so its pane PID is our gamescope.
  [ -e data/locks/msm2/gamescope ] || tmux display -p -t msm2 "#{pane_pid}" > data/locks/msm2/gamescope
  python3 harness/msm2.py stop || true
}
cleanup() {
  [ "$(head -1 data/locks/msm2/owner 2>/dev/null)" = "$OWNER" ] || return 0
  stop_own
  python3 harness/msm2.py unlock
}
trap cleanup EXIT
while [ $# -ge 4 ]; do
  rm -rf "data/recordings/dev/$1"
  if ! python3 harness/msm2.py record "dev/$1" --save "$2" --pad "$3" --hero "$4" "${SPECS[@]}"; then
    mkdir -p "data/recordings/dev/$1"
    cp data/hook/hook.log "data/recordings/dev/$1/hook.log" || true
    python3 -c 'import sys; sys.path.insert(0, "harness"); import msm2, shutil; shutil.copy(msm2.GAME_LOG, sys.argv[1])' \
      "data/recordings/dev/$1/game.log" || true
  fi
  stop_own
  shift 4
done
