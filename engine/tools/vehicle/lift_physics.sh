#!/usr/bin/env bash
# Regenerates engine/src/vehicle/<rva>.inc for the functions below, translated by engine/tools/lift.py along the
# instructions tse_vehphys_replay --trace saw execute (data/scratch/engine-vehicle/exec_<rva>.txt, the union over the
# recordings' per-call and --loop --hook traces) and the virtual call targets it saw (exec_<rva>.txt.icalls):
#   0xdb8a00 CAutomobile::ProcessPhysics(vehicle, dt, canPostpone, timeslice). The job enqueue 0x141f70 hands the
#     integrator job to the engine (enqueueJob); the external module query 0x701cb0 returns 0 (the replay's binding:
#     the player's CControl).
#   0xea58a0 wheel contact(wheel, contact, results, matrix) from the simulator's collision step (0xdc2340).
#   0xe0ad80 / 0xdf1920 CAutomobile vf +0x370 / +0x378 after the simulator update.
#   0x10768f0 collider velocity update(collider, dt vector) from the collider job 0x1077ec0.
#   0x10767e0 collider last matrix(collider, flag dl) from the simulator update (0x1080ae0).
#   0x1077ec0 collider job(job): exec_1077ec0.txt from tse_vehphys_replay --loop --hook veh_vel --trace (the
#     vehicle's collider alone).
#   0xdbbf90 CAutomobile::ProcessControl(vehicle), once per frame; its AI step 0xdd2140 is engine-traffic's
#     translation (tse::traffic::VehicleAIStep).
set -euo pipefail
cd "$(dirname "$0")/../../.."
T=data/scratch/engine-vehicle
LOCKS=(--icall '5121374=(void)0;' --icall '51215ac=(void)0;')
# regd reference set 0x33e90 as a plain pointer, the host service of gta_dump.h and engine/tools/traffic/lift_ai.sh
HOST=(--call '33e90=wr<uint64_t>(g[1],g[2]);')
lift() {  # rva name signature [lift.py args]
  local rva=$1 name=$2 sig=$3 sites=()
  shift 3
  while read -r site targets; do sites+=(--site "$site=@$targets"); done < <(
    awk '$2 == "rva" { t[$1] = t[$1] ? t[$1] "," $3 : $3 } END { for (s in t) print s, t[s] }' $T/exec_$rva.txt.icalls)
  python3 engine/tools/lift.py "$rva" "$name" "$sig" --follow --open-sites --gs gTeb --rsp-arg \
    --executed $T/exec_$rva.txt "${LOCKS[@]}" "${HOST[@]}" "${sites[@]}" "$@" > engine/src/vehicle/$rva.inc
}
lift db8a00 liftedProcessPhysics 'rcx:ptr,xmm1:f32,r8:u64,r9:u64->void' \
  --icall '512292c=g[0] = static_cast<uint32_t>(crtRand());' --icall '512291c=g[0] = bsearchHash(g[1], g[2], g[8], g[9]);' \
  --call '141f70=g[0] = enqueueJob(g[1]);' --call '701cb0=g[0] = 0;'
lift ea58a0 liftedWheelContact 'rcx:ptr,rdx:ptr,r8:ptr,r9:ptr->void'
lift e0ad80 liftedWriteBackMatrix 'rcx:ptr,rdx:ptr,r8:u64,r9:u64->void'
lift df1920 liftedVf378 'rcx:ptr,rdx:ptr,r8:u64,r9:u64->void'
lift 10768f0 liftedColliderVelocity 'rcx:ptr,rdx:ptr->void'
lift 10767e0 liftedColliderLastMatrix 'rcx:ptr,rdx:u64->void'
lift 1077ec0 liftedColliderJob 'rcx:ptr->void'
lift dbbf90 liftedProcessControl 'rcx:ptr->void' \
  --icall '512292c=g[0] = static_cast<uint32_t>(crtRand());' --icall '512291c=g[0] = bsearchHash(g[1], g[2], g[8], g[9]);' \
  --call '141f70=g[0] = enqueueJob(g[1]);' --call '701cb0=g[0] = 0;' \
  --call 'dd2140=tse::traffic::VehicleAIStep(g[4] - 8, g[1], g[2], lane0(x[2]));'
