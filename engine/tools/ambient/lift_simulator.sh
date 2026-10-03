#!/usr/bin/env bash
# Regenerates engine/src/physics/simulator/1080ae0.inc, translated by engine/tools/lift.py: the simulator step
# 0x1080ae0 (simulator.spec sim_step) and the ragdoll switch 0x1b44430 (rag_switch; trace_build.txt the first switch
# after boot; rag_step_1..4 the steps after rag_step, trace_0715.txt an earlier step, rag_drop_0..7 the landing of a
# drop; sim_step the steps of the NM agent lives, engine/tools/gta_nm_session.py), along the instructions their held-call traces saw execute (tse_simulator_replay / tse_ragswitch_replay
# --trace, data/recordings/gta/rag_*), with the virtual calls those traces saw (their .icalls, engine/tools/traffic/icall_sites.py). One thread: the locks are
# no-ops and the thread-sync paths trap; a thread-safe static's first initialisation (the first ragdoll switch after
# boot) runs the CRT's _Init_thread_header 0x241a5bc and _footer 0x241a624, whose wake-up of waiting threads goes
# through the guarded call 0x5081008 and its tail jump 0x241a703 (no-ops). The profile timers' QueryPerformanceCounter is hostCounter()
# (simulator.cpp), timeGetTime the program's liftTimeGetTime, rand the CRT's, and WaitForSingleObject 0 (the poll
# 0x137f20 of the buffer handoff 0x22de2f0, which ignores its result).
# Functions shared with other translations are one copy (lift.py --export / --extern):
#   the Euphoria functions the step calls are engine/src/euphoria's (engine/tools/euphoria/nm_exports.txt);
#   the RAGE functions Euphoria calls are exported here (engine/tools/euphoria/rage_externs.txt), along its nm_* traces;
#   so are the vehicle physics jobs and what engine/src/vehicle calls (VEHICLE), along its exec_* traces, the wheel
#   contact's (exec_ea58a0.txt) and the held steps with the car driving (exec_sim_1080ae0.txt: veh-drive-18-sim,
#   veh-drive-19-sim and veh-traffic-1-sim).
set -euo pipefail
cd "$(dirname "$0")/../../.."
R=data/recordings/gta
V=data/engine/vehicles/exec
VEHICLE="1077ec0 10768f0 10767e0 18a0 18b0 141920 ffce20 10079e0 105e7a0 1061d40 1072aa0 1075af0 1075b10 1076ce0
         127bb30 1c4c0f0 1ca0920 1ca2eb0 1ca3120 1ca3430 1ca4040 1ca5850 1cab320 1cac050 1caf520 1cb32e0 1cb5460
         1cb9fd0 1cbb4b0 1cc1f20 241aa30 2479f10 2479f20 2479f30"
traces=($R/rag_step/trace.txt $R/rag_step/trace_0715.txt $R/rag_step_{1..4}/trace.txt $R/rag_drop_{0..7}/trace.txt
        $R/rag_switch/trace.txt $R/rag_switch/trace_build.txt $R/nm_activate/trace.txt $R/nm_prestep/trace.txt
        $R/nm_step/trace.txt $R/nm_post/trace.txt $R/sim_step/trace.txt $V/exec_1077ec0.txt $V/exec_10768f0.txt
        $V/exec_10767e0.txt $V/exec_ea58a0.txt $V/exec_sim_1080ae0.txt)
executed=()
icalls=()
for t in "${traces[@]}"; do
  executed+=(--executed "$t")
  icalls+=("$t.icalls")
done
sites=()
while read -r flag site; do
  # The recorded wake-all target is replaced explicitly below for the mandatory import service below.
  case $site in 241a703=*) ;; *) sites+=("$flag" "$site");; esac
done < <(python3 engine/tools/traffic/icall_sites.py <(sort -u "${icalls[@]}"))
shared=()
for f in $(sort -u <(printf '%s\n' $VEHICLE) engine/tools/euphoria/rage_externs.txt); do shared+=(--export "$f"); done
while read -r f; do shared+=(--extern "$f"); done < engine/tools/euphoria/nm_exports.txt
python3 engine/tools/lift.py 1080ae0 liftedSimulatorStep 'rcx:ptr,xmm1:f32,r8:u32->void' --follow --open-sites \
  --gs gTeb --rsp-arg --vtables-global --entry '1b44430=liftedRagdollSwitch=rcx:ptr->void' "${executed[@]}" "${sites[@]}" \
  "${shared[@]}" --qsort 10a7db0 --qsort 1059e20 \
  --call '141e70=tse::traffic::CallTrafficService(c,G(0x141e70),{entry_rsp});' \
  --call '142280=tse::traffic::CallTrafficService(c,G(0x142280),{entry_rsp});' \
  --call '12fce0=tse::traffic::CallTrafficService(c,G(0x12fce0),{entry_rsp});' \
  --call '137f40=tse::traffic::CallTrafficService(c,G(0x137f40),{entry_rsp});' \
  --call '241a7bc=tse::traffic::CallTrafficService(c,G(0x241a7bc),{entry_rsp});' \
  --call '1388f0=tse::traffic::CallTrafficService(c,G(0x1388f0),{entry_rsp});' \
  --call '138920=tse::traffic::CallTrafficService(c,G(0x138920),{entry_rsp});' \
  --call '138150=tse::traffic::CallTrafficService(c,G(0x138150),{entry_rsp});' \
  --call '1381b0=tse::traffic::CallTrafficService(c,G(0x1381b0),{entry_rsp});' \
  --icall '512162c=wr<uint64_t>(g[1], hostCounter()); g[0] = 1;' --icall '5121634=__builtin_trap();' \
  --icall '512292c=g[0]=static_cast<uint32_t>(crtRand());' --icall '5121f0c=g[0] = liftTimeGetTime();' \
  --icall '5081008=tse::traffic::CallTrafficService(c,G(0x5081008),{entry_rsp},true);' \
  --icall '5121374=tse::traffic::CallTrafficService(c,G(0x5121374),{entry_rsp},true);' \
  --icall '51215ac=tse::traffic::CallTrafficService(c,G(0x51215ac),{entry_rsp},true);' \
  --icall '5121784=tse::traffic::CallTrafficService(c,G(0x5121784),{entry_rsp},true);' \
  --site '241a703=tse::traffic::CallTrafficService(c,G(0x5081008),g[4],true);' \
  > engine/src/physics/simulator/1080ae0.inc
wc -l engine/src/physics/simulator/1080ae0.inc
