#!/usr/bin/env bash
# Waits for the MSM2 lock, records one dev session with the attach spec, releases the lock.
#   tests/attach/record_when_free.sh SESSION SAVE PAD HERO
set -u
cd "$(dirname "$0")/../.."
session=$1 save=$2 pad=$3 hero=$4
log=data/recordings/dev/${session//\//_}.log
mkdir -p data/recordings/dev
until python3 harness/msm2.py lock port-attach >/dev/null 2>&1; do sleep 30; done
rm -rf "data/recordings/$session"
MSM2_OWNER=port-attach python3 tests/attach/record.py "$session" --save "$save" --pad "$pad" --hero "$hero" \
  --spec harness/hook/specs/testset/frame.spec --spec harness/hook/specs/testset/state.spec \
  --spec harness/hook/specs/testset/attach.spec > "$log" 2>&1
MSM2_OWNER=port-attach python3 harness/msm2.py stop >> "$log" 2>&1
MSM2_OWNER=port-attach python3 harness/msm2.py unlock >> "$log" 2>&1
echo "done $session" >> "$log"
