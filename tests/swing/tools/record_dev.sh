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
cleanup() {
  [ "$(head -1 data/locks/msm2/owner 2>/dev/null)" = "$OWNER" ] || return 0
  tmux has-session -t msm2 2>/dev/null && python3 harness/msm2.py stop || true
  python3 harness/msm2.py unlock
}
trap cleanup EXIT
while [ $# -ge 4 ]; do
  rm -rf "data/recordings/dev/$1"
  python3 harness/msm2.py record "dev/$1" --save "$2" --pad "$3" --hero "$4" "${SPECS[@]}"
  tmux has-session -t msm2 2>/dev/null && python3 harness/msm2.py stop || true
  shift 4
done
