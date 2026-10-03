#!/usr/bin/env bash
# Regenerates engine/src/vehicle/db8a00.inc, one translation of the vehicle step's entries below by engine/tools/lift.py
# (each function once), along the instructions tse_vehphys_replay --trace saw execute (data/engine/vehicles/exec/
# exec_<rva>.txt, the union over the recordings' per-call and --loop --hook traces) and the virtual call targets it saw
# (exec_<rva>.txt.icalls), including veh-traffic-1 (80 vehicle ProcessPhysics objects) and its ambient
# probe/post-update branches:
#   0xdb8a00 CAutomobile::ProcessPhysics(vehicle, dt, canPostpone, timeslice). The job enqueue 0x141f70 hands the
#     integrator job to the engine (enqueueJob); the external module query 0x701cb0 returns 0 (the replay's binding:
#     the player's CControl).
#   0xdbbf90 CAutomobile::ProcessControl(vehicle, flag dl, xmm2), once per frame; its AI step 0xdd2140 is engine-traffic's
#     translation (tse::traffic::VehicleAIStep).
#   0xddd700 / 0xddd050 per-wheel suspension probe consume(wheel, results, collider, matrix copy, 5*dt) / prepare(wheel, edx).
#   0xea58a0 wheel contact(wheel, contact, results, matrix) from the simulator's collision step (0xdc2340). Not shared
#     with the simulator's translation: it calls the regd set 0x33e90, which that one runs as code and this one hosts.
#   0xe0ad80 / 0xdf1920 CAutomobile vf +0x370 / +0x378 after the simulator update.
#   0x1077ec0 collider job(job), its velocity update 0x10768f0(collider, dt vector) and the simulator update's last
#     matrix 0x10767e0(collider, flag dl) are --extern: the simulator step's translation (engine/src/physics/simulator)
#     exports them, lifted with exec_1077ec0.txt (tse_vehphys_replay --loop --hook veh_vel --trace), exec_10768f0.txt
#     and exec_10767e0.txt.
set -euo pipefail
cd "$(dirname "$0")/../../.."
T=data/engine/vehicles/exec
ENTRIES=(dbbf90 ddd700 ddd050 ea58a0 e0ad80 df1920)
args=(db8a00 liftedProcessPhysics 'rcx:ptr,xmm1:f32,r8:u64,r9:u64->void' --follow --open-sites --gs gTeb --rsp-arg --vtables-global
  --entry 'dbbf90=liftedProcessControl=rcx:ptr,rdx:u64,xmm2:f32->void'
  --entry 'ddd700=liftedProbeConsume=rcx:ptr,rdx:ptr,r8:ptr,r9:ptr,s28:f32->void'
  --entry 'ddd050=liftedProbePrep=rcx:ptr,rdx:u64->void'
  --entry 'ea58a0=liftedWheelContact=rcx:ptr,rdx:ptr,r8:ptr,r9:ptr->void'
  --entry 'e0ad80=liftedWriteBackMatrix=rcx:ptr,rdx:ptr,r8:u64,r9:u64->void'
  --entry 'df1920=liftedVf378=rcx:ptr,rdx:ptr,r8:u64,r9:u64->void'
  --entry '1077ec0=liftedColliderJob=rcx:ptr->void' --entry '10768f0=liftedColliderVelocity=rcx:ptr,rdx:ptr->void'
  --entry '10767e0=liftedColliderLastMatrix=rcx:ptr,rdx:u64->void'
  --extern 1077ec0 --extern 10768f0 --extern 10767e0
  # Enter/LeaveCriticalSection (kernel32 import slots): the vehicle step runs on one thread
  --icall '5121374=(void)0;' --icall '51215ac=(void)0;'
  # regd references as plain pointers (set 0x33e90, copy u16 + pointer 0x8ba40, unregister 0x33580, known-reference
  # add 0x33f90), the host services of gta_dump.h and engine/tools/traffic/lift_ai.sh
  --call '33e90=wr<uint64_t>(g[1],g[2]);'
  --call '8ba40=wr<uint16_t>(g[1],rd<uint16_t>(g[2]));wr<uint64_t>(g[1]+8,rd<uint64_t>(g[2]+8));g[0]=g[1];'
  --call '33580=(void)0;' --call '33f90=(void)0;'
  --icall '512292c=g[0] = static_cast<uint32_t>(crtRand());' --icall '512291c=g[0] = bsearchHash(g[1], g[2], g[8], g[9]);'
  --icall '5121564=g[0] = initOnceBegin(g[1], g[2], g[8], g[9]);' --icall '512156c=g[0] = initOnceComplete(g[1], g[8]);'
  --call '141f70=g[0] = enqueueJob(g[1]);' --call '701cb0=g[0] = 0;'
  # the AI step on this stack, called as from its one call site 0xdbc2d7 (return address 0x140dbc2dc)
  --call 'dd2140=g[4] -= 8; wr<uint64_t>(g[4], 0x140dbc2dcull); tse::traffic::VehicleAIStep(g[4], g[1], g[2], lane0(x[2])); g[4] += 8;'
  --executed $T/exec_db8a00.txt)
for e in "${ENTRIES[@]}"; do args+=(--executed $T/exec_$e.txt); done
args+=($(python3 engine/tools/traffic/icall_sites.py $T/exec_db8a00.txt.icalls $(printf "$T/exec_%s.txt.icalls " "${ENTRIES[@]}")))
vehicle_lift_out=$(mktemp data/scratch/engine-vehicle/lift.XXXXXX)
trap 'command rm -f "$vehicle_lift_out"' EXIT
python3 engine/tools/lift.py "${args[@]}" > "$vehicle_lift_out"
mv "$vehicle_lift_out" engine/src/vehicle/db8a00.inc
