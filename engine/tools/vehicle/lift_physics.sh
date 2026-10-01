#!/usr/bin/env bash
# Regenerates engine/src/vehicle/db8a00.inc: CAutomobile::ProcessPhysics 0xdb8a00(vehicle, dt, canPostpone, timeslice)
# translated by engine/tools/lift.py along the instructions tse_vehphys_replay --trace saw execute
# (data/scratch/engine-vehicle/exec_db8a00.txt) and the virtual call targets it saw (exec_db8a00.txt.icalls).
# The job enqueue 0x141f70 hands the integrator job to the engine (enqueueJob); the external module query 0x701cb0
# returns 0 (the replay's binding: the player's CControl).
set -euo pipefail
cd "$(dirname "$0")/../../.."
T=data/scratch/engine-vehicle
LOCKS=(--icall '5121374=(void)0;' --icall '51215ac=(void)0;')
SITES=()
while read -r site targets; do SITES+=(--site "$site=@$targets"); done < <(
  awk '$2 == "rva" { t[$1] = t[$1] ? t[$1] "," $3 : $3 } END { for (s in t) print s, t[s] }' $T/exec_db8a00.txt.icalls)
python3 engine/tools/lift.py db8a00 liftedProcessPhysics 'rcx:ptr,xmm1:f32,r8:u64,r9:u64->void' --follow \
  --open-sites --gs gTeb --stack 0x10000 --executed $T/exec_db8a00.txt "${LOCKS[@]}" "${SITES[@]}" \
  --icall '512292c=g[0] = static_cast<uint32_t>(crtRand());' --icall '512291c=g[0] = bsearchHash(g[1], g[2], g[8], g[9]);' --call '141f70=g[0] = enqueueJob(g[1]);' \
  --call '701cb0=g[0] = 0;' "$@" > engine/src/vehicle/db8a00.inc
