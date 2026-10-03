#!/usr/bin/env bash
# Native16d7130: union of driving-task-tls-1003 and exit-history-1003 allocator/TLS/task branches.
set -euo pipefail
cd "$(dirname "$0")/../../.."
T=data/engine/vehicles/exec
vehicle_pre_out=$(mktemp data/scratch/vehicle-runtime/driving-pre.XXXXXX)
trap 'command rm -f "$vehicle_pre_out"' EXIT
args=(16d7130 drivingAAPre 'rcx:ptr->eax' --export 16d7130 --follow --open-sites --rsp-arg --gs gTeb --vtables-global
    --call '33e90=tse::traffic::CallTrafficService(c,G(0x33e90),{entry_rsp});'
    --call '8ba40=tse::traffic::CallTrafficService(c,G(0x8ba40),{entry_rsp});'
    --call '33580=tse::traffic::CallTrafficService(c,G(0x33580),{entry_rsp});'
    --call '33f90=tse::traffic::CallTrafficService(c,G(0x33f90),{entry_rsp});'
    --call '701cb0=tse::traffic::CallTrafficService(c,G(0x701cb0),{entry_rsp});'
    --icall '512292c=tse::traffic::CallTrafficService(c,G(0x512292c),{entry_rsp},true);'
    --icall '5121374=tse::traffic::CallTrafficService(c,G(0x5121374),{entry_rsp},true);'
    --icall '51215ac=tse::traffic::CallTrafficService(c,G(0x51215ac),{entry_rsp},true);'
    --executed "$T/exec_16d7130.txt" --executed "$T/exec_16d7130_exit-history-1003.txt")
args+=($(python3 engine/tools/traffic/icall_sites.py "$T/exec_16d7130.txt.icalls" "$T/exec_16d7130_exit-history-1003.txt.icalls"))
python3 engine/tools/lift.py "${args[@]}" > "$vehicle_pre_out"
mv "$vehicle_pre_out" engine/src/vehicle/driving_pre.inc
