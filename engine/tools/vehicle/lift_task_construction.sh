#!/usr/bin/env bash
# Leave-task1647000 constructor and native config query4c160; common165bf20 remains boot-owned.
set -euo pipefail
cd "$(dirname "$0")/../../.."
mkdir -p data/scratch/vehicle-runtime
vehicle_construction_out=$(mktemp data/scratch/vehicle-runtime/task-construction.XXXXXX)
trap 'command rm -f "$vehicle_construction_out"' EXIT
args=(1647000 constructExitTask 'rcx:ptr,rdx:ptr,r8:ptr,xmm3:f32->rax'
      --export 1647000 --follow --rsp-arg --vtables-global)
for routine in 165bf20 1388f0 138920 33f90; do
    args+=(--call "$routine=tse::traffic::CallTrafficService(c,G(0x$routine),{entry_rsp});")
done
python3 engine/tools/lift.py "${args[@]}" > "$vehicle_construction_out"
mv "$vehicle_construction_out" engine/src/vehicle/task_construction.inc
