#!/usr/bin/env bash
# Regenerates engine/src/vehicle/db8a00.inc, one translation of the vehicle step's entries below by engine/tools/lift.py
# (each function once), along the instructions tse_vehphys_replay --trace saw execute (data/engine/vehicles/exec/
# exec_<rva>.txt, the union over the recordings' per-call and --loop --hook traces) and the virtual call targets it saw
# (exec_<rva>.txt.icalls), including veh-traffic-1 (80 vehicle ProcessPhysics objects) and its ambient
# probe/post-update branches:
#   0xdb8a00 CAutomobile::ProcessPhysics(vehicle, dt, canPostpone, timeslice). Native job submission, references,
#     locks and external-module queries use required full-register services; recording substitutes stay in tests.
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
  --export db8a00 --export dbbf90 --export ddd700 --export ddd050 --export ea58a0 --export e0ad80 --export df1920
  --export 13662f0 --extern de87f0 --extern baa430 --extern 1b806f0 --extern 4f0c30 --extern 5b7a60
  --entry '1077ec0=liftedColliderJob=rcx:ptr->void' --entry '10768f0=liftedColliderVelocity=rcx:ptr,rdx:ptr->void'
  --entry '10767e0=liftedColliderLastMatrix=rcx:ptr,rdx:u64->void'
  --extern 1077ec0 --extern 10768f0 --extern 10767e0
  --executed $T/exec_db8a00.txt)
# Native13662f0 (933B): complete metadata lookup; the vehicle predicate reuses its DD canonical body.
exec {vehicle_lookup_coverage_fd}< <(python3 - <<'PY'
import sys
sys.path.insert(0, 'gta-re')
import capstone
from gta5 import BASE, img
im = img()
begin, end = im.func_of(0x13662f0, root=False)
md = capstone.Cs(capstone.CS_ARCH_X86, capstone.CS_MODE_64)
for ins in md.disasm(im.bytes(begin, end - begin), BASE + begin):
    print(f'{ins.address - BASE:x}')
PY
)
args+=(--executed "/dev/fd/$vehicle_lookup_coverage_fd")
for routine in 33e90 8ba40 33580 33f90 141f70 701cb0 dd2140; do
  args+=(--call "$routine=tse::traffic::CallTrafficService(c,G(0x$routine),{entry_rsp});")
done
for slot in 5121374 51215ac 512292c 512291c 5121564 512156c; do
  args+=(--icall "$slot=tse::traffic::CallTrafficService(c,G(0x$slot),{entry_rsp},true);")
done
for e in "${ENTRIES[@]}"; do args+=(--executed $T/exec_$e.txt); done
args+=($(python3 engine/tools/traffic/icall_sites.py $T/exec_db8a00.txt.icalls $(printf "$T/exec_%s.txt.icalls " "${ENTRIES[@]}")))
vehicle_lift_out=$(mktemp data/scratch/engine-vehicle/lift.XXXXXX)
trap 'command rm -f "$vehicle_lift_out"' EXIT
python3 engine/tools/lift.py "${args[@]}" > "$vehicle_lift_out"
mv "$vehicle_lift_out" engine/src/vehicle/db8a00.inc
