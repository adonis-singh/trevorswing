#!/usr/bin/env bash
# Native16d7130: union of driving-task-tls-1003 and exit-history-1003 allocator/TLS/task branches.
set -euo pipefail
cd "$(dirname "$0")/../../.."
T=data/engine/vehicles/exec
vehicle_pre_out=$(mktemp data/scratch/vehicle-runtime/driving-pre.XXXXXX)
trap 'command rm -f "$vehicle_pre_out"' EXIT
args=(16d7130 drivingAAPre 'rcx:ptr->eax' --export 16d7130 --extern 16e64a0 --extern de87f0 --extern e8de40 --extern 16d3980 --extern 16d3750 --extern baa430 --extern 1b806f0 --root 1bb0 --root 323d0 --root baa430 --root e1eae0 --follow --open-sites --rsp-arg --gs gTeb --vtables-global
    --call '33e90=tse::traffic::CallTrafficService(c,G(0x33e90),{entry_rsp});'
    --call '8ba40=tse::traffic::CallTrafficService(c,G(0x8ba40),{entry_rsp});'
    --call '33580=tse::traffic::CallTrafficService(c,G(0x33580),{entry_rsp});'
    --call '33f90=tse::traffic::CallTrafficService(c,G(0x33f90),{entry_rsp});'
    --call '701cb0=tse::traffic::CallTrafficService(c,G(0x701cb0),{entry_rsp});'
    --icall '512292c=tse::traffic::CallTrafficService(c,G(0x512292c),{entry_rsp},true);'
    --icall '5121374=tse::traffic::CallTrafficService(c,G(0x5121374),{entry_rsp},true);'
    --icall '51215ac=tse::traffic::CallTrafficService(c,G(0x51215ac),{entry_rsp},true);'
    --executed "$T/exec_16d7130.txt" --executed "$T/exec_16d7130_exit-history-1003.txt")
traces=("$T/exec_16d7130.txt.icalls" "$T/exec_16d7130_exit-history-1003.txt.icalls")
for branch in drv_aa_vfa8 drv_aa_vfa8-miss-2 drv_aa_vfa8-lookup-374 drv_aa_vfa8-growth-419 drv_aa_vfa8-growth-420; do
    args+=(--executed "$T/${branch}_vehicle-player-inputs-1004.txt")
    traces+=("$T/${branch}_vehicle-player-inputs-1004.txt.icalls")
done
args+=($(python3 engine/tools/traffic/icall_sites.py "${traces[@]}"))
python3 engine/tools/lift.py "${args[@]}" > "$vehicle_pre_out"
mv "$vehicle_pre_out" engine/src/vehicle/driving_pre.inc
