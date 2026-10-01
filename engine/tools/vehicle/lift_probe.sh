#!/usr/bin/env bash
# Regenerates engine/src/vehicle/ddd700.inc and ddd050.inc: GTA's per-wheel suspension probe consume 0xddd700(wheel,
# results, collider, matrix copy, 5*dt) and prepare 0xddd050(wheel, edx), translated by engine/tools/lift.py along the
# instructions tse_vehphys_replay --trace saw execute (data/scratch/engine-vehicle/exec_ddd700.txt, exec_ddd050.txt).
set -euo pipefail
cd "$(dirname "$0")/../../.."
T=data/scratch/engine-vehicle
# Enter/LeaveCriticalSection (kernel32 import slots): the vehicle step runs on one thread
LOCKS=(--icall '5121374=(void)0;' --icall '51215ac=(void)0;')
# regd reference set 0x33e90 as a plain pointer, the host service of gta_dump.h and engine/tools/traffic/lift_ai.sh
HOST=(--call '33e90=wr<uint64_t>(g[1],g[2]);')
python3 engine/tools/lift.py ddd700 liftedProbeConsume 'rcx:ptr,rdx:ptr,r8:ptr,r9:ptr,s28:f32->void' --follow \
  --open-sites --gs gTeb --rsp-arg --executed $T/exec_ddd700.txt "${LOCKS[@]}" "${HOST[@]}" "$@" > engine/src/vehicle/ddd700.inc
python3 engine/tools/lift.py ddd050 liftedProbePrep 'rcx:ptr,rdx:u64->void' --follow --open-sites --gs gTeb --rsp-arg \
  --executed $T/exec_ddd050.txt "${LOCKS[@]}" "${HOST[@]}" "$@" > engine/src/vehicle/ddd050.inc
