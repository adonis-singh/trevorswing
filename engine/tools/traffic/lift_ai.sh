#!/usr/bin/env bash
# Regenerates engine/src/traffic/lifted/{dd2140,f7a350,f03890,d6a9d0,f02a30,94ec30,1b64bf0}.inc, translated by engine/tools/lift.py
# along the instructions tse_traffic_replay --trace saw execute (TRACES, default: ai_trace from traffic_3 and
# traffic_4, traffic_9, 10, 12, 14, 15 and 17 veh_ai and population traces, traffic_13 population traces,
# traffic_17 veh_create, traffic_18 ped_ai, traffic_19 all six hooks, all in data/scratch/engine-traffic, and
# engine-vehicle's ProcessControl 0xdbbf90 trace with the player car's AI step) and
# the indirect call targets they saw (<trace>.icalls, through icall_sites.py):
#   0xdd2140 vehicle AI update(vehicle, dl full update, xmm2 dt), from the vehicle ProcessControl 0xdbbf90.
#   0xf7a350 deferred-work drain of the four AI queues (serial, worker counts 0), from the world control pass; its
#     second entry 0xf79a50 is the driving controls step of one queued 0x1cb task (on a job worker in the game).
#   0xf03890 vehicle population process, 0xd6a9d0 ped population process (population.spec).
#   0xed0680 vehicle factory(factory, model id, r8d, r9d, [rsp+0x28] matrix) -> the vehicle, which the vehicle
#     population calls: a second entry of 0xf03890's translation.
#   0x1b64bf0 ped AI update(ped, dl full update, xmm2 dt): intelligence update 0xd65400 and the task tree 0xcd46e0.
#   0xf02a30 the vehicle population job and 0x94ec30 a ped population job, which the job enqueue 0x141f70 runs (runJob,
#     lifted.cpp) on the enqueue's entry rsp: g[4] at 0xf07670's tail jump 0xf07988, g[4] - 8 at the call 0x941604.
# Globals and .rdata are read at their GTA addresses (the mapped image, tse::mapGtaImage; the replay maps the dump
# there; --rdata-global: the AI stores vtables in its objects, ped creation stores type-name strings such as 0x27fa11d).
# Lock imports (EnterCriticalSection 0x5121374, LeaveCriticalSection 0x51215ac) are no-ops and RAGE's mutex lock
# 0x138250 / unlock 0x1382a0 succeed for any handle: the translation runs on one thread.
set -euo pipefail
cd "$(dirname "$0")/../../.."
S=data/scratch/engine-traffic
TRACES=(${TRACES:-$S/ai_trace $S/t9_trace_veh_ai $S/t9_trace_veh_population $S/t9_trace_ped_population
  $S/t10_trace_veh_ai $S/t10_trace_veh_population $S/t10_trace_ped_population
  $S/t12_trace_veh_ai $S/t12_trace_veh_population $S/t12_trace_ped_population
  $S/t13_trace_veh_population $S/t13_trace_ped_population
  $S/t14_trace_veh_ai $S/t14_trace_veh_population $S/t14_trace_ped_population
  $S/t15_trace_veh_ai $S/t15_trace_veh_population $S/t15_trace_ped_population
  $S/t17_trace_veh_ai $S/t17_trace_veh_population $S/t17_trace_ped_population $S/t17_trace_veh_create
  $S/t18_trace_ped_ai
  $S/t19_trace_veh_ai $S/t19_trace_veh_population $S/t19_trace_ped_population $S/t19_trace_ped_ai $S/t19_trace_veh_create
  $S/t19_trace_veh_controls
  $S/t21_trace_veh_ai $S/t21_trace_veh_population $S/t21_trace_ped_population $S/t21_trace_ped_ai $S/t21_trace_veh_create
  $S/t21_trace_veh_controls
  $S/t20_trace_veh_ai $S/t20_trace_veh_population $S/t20_trace_ped_population $S/t20_trace_ped_ai $S/t20_trace_veh_create
  $S/t20_trace_veh_controls
  $S/t21_trace_veh_ai $S/t21_trace_veh_population $S/t21_trace_ped_population $S/t21_trace_ped_ai $S/t21_trace_veh_create
  $S/t21_trace_veh_controls
  data/engine/vehicles/exec/exec_dbbf90.txt})
EXECUTED=()
for t in "${TRACES[@]}"; do EXECUTED+=(--executed "$t"); done
LOCKS=(--icall '5121374=(void)0;' --icall '51215ac=(void)0;' --call '138250=g[0]=g[1]!=0;' --call '1382a0=g[0]=g[1]!=0;')
# host services (tse_traffic_replay binds the exe's functions to the same): pool allocation 0x1392b0(pool, size) and
# free 0x139650(pool, p); regd references as plain pointers: set 0x33e90, copy u16 + pointer 0x8ba40, unregister 0x33580,
# known-reference add 0x33f90;
# rand (import slot 0x512292c) on the host's seed; QueryPerformanceCounter (0x512162c, the timer start 0x12d3c0) 0; 0x701cb0 (asks an object in another module, vtable outside the
# image) is false, as the replay's original runs have it
HOST=(--call '701cb0=g[0]=0;' --call '1392b0=g[0]=gAlloc(g[2]);' --call '139650=(void)0;' --icall '512292c=g[0]=crtRand();' --icall '512162c=wr<uint64_t>(g[1],0);g[0]=1;'
  --call '33e90=wr<uint64_t>(g[1],g[2]);'
  --call '8ba40=wr<uint16_t>(g[1],rd<uint16_t>(g[2]));wr<uint64_t>(g[1]+8,rd<uint64_t>(g[2]+8));g[0]=g[1];'
  --call '33580=(void)0;' --call '33f90=(void)0;' --call '141f70=g[0]=runJob(g[4],g[1]);'
  --site '941604=wr<uint64_t>(g[4]-8,G(0x941609ull));g[0]=runJob(g[4]-8,g[1]);')
SITES=($(python3 engine/tools/traffic/icall_sites.py "${TRACES[@]/%/.icalls}"))
lift() {  # rva name signature [lift.py args]
  local rva=$1 name=$2 sig=$3
  shift 3
  python3 engine/tools/lift.py "$rva" "$name" "$sig" --follow --open-sites --rdata-global --gs gTeb --rsp-arg \
    "${EXECUTED[@]}" "${LOCKS[@]}" "${HOST[@]}" "${SITES[@]}" "$@" > engine/src/traffic/lifted/$rva.inc
}
lift dd2140 liftedVehicleAI 'rcx:ptr,rdx:u64,xmm2:f32->void'
lift f7a350 liftedDeferredDrain '->void' --entry 'f79a50=liftedVehicleControls=rcx:ptr,rdx:ptr->void'
lift f03890 liftedVehiclePopulation '->void' --qsort 12e1cc0 --qsort d8dc30 --qsort d8dbd0 --qsort 1d41ac0 \
  --entry 'ed0680=liftedVehicleCreate=rcx:ptr,rdx:ptr,r8:u64,r9:u64->rax'
lift f02a30 liftedPopulationJob 'rcx:ptr->al'
lift 94ec30 liftedPedJob 'rcx:ptr->al'
lift 1b64bf0 liftedPedAI 'rcx:ptr,rdx:u64,xmm2:f32->void'
lift d6a9d0 liftedPedPopulation '->void' --qsort 4d4c90 --qsort 10e0da0 --qsort 10e0de0 --qsort 10f82f0 --qsort 1d41ac0 --qsort 1d456e0
