#!/usr/bin/env bash
# Native channel ring update6d58b0 and held-duration query6d6340; whole pure leaves, shared full-CPU query export.
set -euo pipefail
cd "$(dirname "$0")/../../.."
vehicle_history_out=$(mktemp data/scratch/vehicle-runtime/control-history.XXXXXX)
trap 'command rm -f "$vehicle_history_out"' EXIT
python3 engine/tools/lift.py 6d58b0 updateControlHistory 'rcx:ptr,rdx:u32,r8:u32->void' \
    --entry '6d6340=heldControl=rcx:ptr,rdx:u32,xmm2:f32,r9:ptr->al' \
    --export 6d6340 --export 6d58b0 --follow --rsp-arg > "$vehicle_history_out"
mv "$vehicle_history_out" engine/src/vehicle/control_history.inc
