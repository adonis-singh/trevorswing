#!/usr/bin/env bash
# Native typeaa vf+f0 and typead pre-frame paths in driving-task-clock-1003 and driving-task-tls-1003.
set -euo pipefail
cd "$(dirname "$0")/../../.."
T=data/engine/vehicles/exec
vehicle_frames_out=$(mktemp data/scratch/vehicle-runtime/driving-frames.XXXXXX)
trap 'command rm -f "$vehicle_frames_out"' EXIT
args=(16df820 drivingAAFrame 'rcx:ptr->eax' --entry '16d43c0=drivingADPre=rcx:ptr->eax'
    --follow --open-sites --rsp-arg --gs gTeb --vtables-global
    # Same registered-reference services as lift_physics.sh and gta_dump.h.
    --call '33e90=wr<uint64_t>(g[1],g[2]);'
    --call '8ba40=wr<uint16_t>(g[1],rd<uint16_t>(g[2]));wr<uint64_t>(g[1]+8,rd<uint64_t>(g[2]+8));g[0]=g[1];'
    --call '33580=(void)0;' --call '33f90=(void)0;'
    --call '701cb0=g[0]=0;'
    --executed "$T/exec_16df820.txt" --executed "$T/exec_16d43c0.txt"
    --executed "$T/exec_16df820_tls.txt" --executed "$T/exec_16d43c0_tls.txt")
args+=($(python3 engine/tools/traffic/icall_sites.py "$T/exec_16df820.txt.icalls" "$T/exec_16d43c0.txt.icalls" "$T/exec_16df820_tls.txt.icalls" "$T/exec_16d43c0_tls.txt.icalls"))
python3 engine/tools/lift.py "${args[@]}" > "$vehicle_frames_out"
mv "$vehicle_frames_out" engine/src/vehicle/driving_frames.inc
