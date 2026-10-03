#!/usr/bin/env bash
# typeaa pre-frame16d7130 on driving-task-tls-1003; includes native allocator/TLS/task branches.
set -euo pipefail
cd "$(dirname "$0")/../../.."
T=data/engine/vehicles/exec
vehicle_pre_out=$(mktemp data/scratch/vehicle-runtime/driving-pre.XXXXXX)
trap 'command rm -f "$vehicle_pre_out"' EXIT
args=(16d7130 drivingAAPre 'rcx:ptr->eax' --follow --open-sites --rsp-arg --gs gTeb --vtables-global
    --call '33e90=wr<uint64_t>(g[1],g[2]);'
    --call '8ba40=wr<uint16_t>(g[1],rd<uint16_t>(g[2]));wr<uint64_t>(g[1]+8,rd<uint64_t>(g[2]+8));g[0]=g[1];'
    --call '33580=(void)0;' --call '33f90=(void)0;'
    --call '701cb0=g[0]=0;'
    --icall '512292c=g[0]=crtRand();'
    --icall '5121374=(void)0;' --icall '51215ac=(void)0;'
    --executed "$T/exec_16d7130.txt")
args+=($(python3 engine/tools/traffic/icall_sites.py "$T/exec_16d7130.txt.icalls"))
python3 engine/tools/lift.py "${args[@]}" > "$vehicle_pre_out"
mv "$vehicle_pre_out" engine/src/vehicle/driving_pre.inc
