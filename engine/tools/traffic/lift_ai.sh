#!/usr/bin/env bash
# Regenerates engine/src/traffic/lifted/dd2140.inc and f7a350.inc, translated by engine/tools/lift.py along the
# instructions tse_vehai_replay --trace saw execute ($T, default data/scratch/engine-traffic/t2/trace) and the
# indirect call targets it saw ($T.icalls, through icall_sites.py):
#   0xdd2140 vehicle AI update(vehicle, dl full update, xmm2 dt), from the vehicle ProcessControl 0xdbbf90.
#   0xf7a350 deferred-work drain of the four AI queues (serial, worker counts 0), from the world control pass.
# Globals are read at their GTA addresses (the mapped image, tse::mapGtaImage; the replay maps the dump there).
# Lock imports (EnterCriticalSection 0x5121374, LeaveCriticalSection 0x51215ac) are no-ops: the translation runs on
# one thread.
set -euo pipefail
cd "$(dirname "$0")/../../.."
T=${T:-data/scratch/engine-traffic/t2/trace}
LOCKS=(--icall '5121374=(void)0;' --icall '51215ac=(void)0;')
SITES=($(python3 engine/tools/traffic/icall_sites.py "$T.icalls"))
lift() {  # rva name signature [lift.py args]
  local rva=$1 name=$2 sig=$3
  shift 3
  python3 engine/tools/lift.py "$rva" "$name" "$sig" --follow --open-sites --gs gTeb --stack 0x10000 \
    --executed "$T" "${LOCKS[@]}" "${SITES[@]}" "$@" > engine/src/traffic/lifted/$rva.inc
}
lift dd2140 liftedVehicleAI 'rcx:ptr,rdx:u64,xmm2:f32->void'
lift f7a350 liftedDeferredDrain '->void'
