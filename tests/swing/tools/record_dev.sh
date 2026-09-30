#!/usr/bin/env bash
# Records port-swing dev sessions under the MSM2 lock. Waits for the lock, never touches a game or lock it
# does not own. Usage: tests/swing/tools/record_dev.sh NAME SAVE PAD HERO [NAME SAVE PAD HERO]...
set -euo pipefail
cd "$(dirname "$0")/../../.."
OWNER=port-swing
SPECS=()
for s in harness/hook/specs/testset/*.spec; do SPECS+=(--spec "$s"); done
until python3 harness/msm2.py lock "$OWNER"; do sleep 60; done
export MSM2_OWNER=$OWNER
stop_own() {
  [ "$(head -1 data/locks/msm2/owner 2>/dev/null)" = "$OWNER" ] || return 0
  tmux has-session -t msm2 2>/dev/null || return 0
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
  python3 harness/msm2.py record "dev/$1" --save "$2" --pad "$3" --hero "$4" "${SPECS[@]}" || true
  stop_own
  shift 4
done
