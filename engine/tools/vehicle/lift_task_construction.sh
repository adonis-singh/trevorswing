#!/usr/bin/env bash
# Vehicle-task constructors; common task/reference/handle services remain boot-owned.
set -euo pipefail
cd "$(dirname "$0")/../../.."
mkdir -p data/scratch/vehicle-runtime
vehicle_construction_out=$(mktemp data/scratch/vehicle-runtime/task-construction.XXXXXX)
trap 'command rm -f "$vehicle_construction_out"' EXIT
args=(1647000 constructExitTask 'rcx:ptr,rdx:ptr,r8:ptr,xmm3:f32->rax'
      --entry '16d6950=constructDrivingAATask=rcx:ptr,rdx:ptr,r8:ptr->rax'
      --entry '16d4100=constructDrivingADTask=rcx:ptr->rax'
      --entry '16f2a10=constructDrivingAuxiliary=rcx:ptr,rdx:ptr,r8:ptr->rax'
      --export 1647000 --export 16d6950 --export 16d4100 --export 16f2a10 --follow --rsp-arg --vtables-global)
for routine in 165bf20 15fb1f0 15d55a0 1388f0 138920 33f90; do
    args+=(--call "$routine=tse::traffic::CallTrafficService(c,G(0x$routine),{entry_rsp});")
done
python3 engine/tools/lift.py "${args[@]}" > "$vehicle_construction_out"
mv "$vehicle_construction_out" engine/src/vehicle/task_construction.inc
