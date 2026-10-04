#!/usr/bin/env bash
# Regenerates engine/src/vehicle/f27cf0.inc: GTA's vehicle wheel/body integrator job 0xf27cf0 and its whole call tree,
# translated by engine/tools/lift.py. The names in the statements are defined in engine/src/vehicle/integrator.cpp.
# Extra arguments go to lift.py (--probe FUNC_RVA for tse_vehicle_replay TSE_PROBE_CALL; never commit a probed .inc).
set -euo pipefail
cd "$(dirname "$0")/../../.."
args=(
  f27cf0 liftedIntegrateJob 'rcx:ptr->rax' --export f27cf0 --follow --gs gTeb --rsp-arg
  # sub-handling GetType (vtable slot 2) on rcx
  $(for s in f27e22 f27e6a f287a5 f287da f294b2 f294fa f1ddb5 f1ddea f1e025 f1e05a f1e36e f1e4d2 f1e5aa f1e86a \
             f1fcfe f1fd4a f20585 f205ba f213f8 f2142a f23182 f232ba f23512 f2355a f235d5 f2360a f23699 f236da f2372a \
             e759ee e75a2a e75a8e e75aca f2a5b1 f2a768; do
      echo "--site $s=g[0]=static_cast<uint32_t>(subHandlingType(g[1]));"; done)
  --site 'f239b5=x[0]=simd::set_ss(archetypeSlot70(g[1]));'
  # Articulated velocity/force setters reuse the canonical physics/boot bodies with the actual CALL stack.
  --call '1cadef0=tse::traffic::CallTrafficService(c,G(0x1cadef0),{entry_rsp});'
  --call '1cadf30=tse::traffic::CallTrafficService(c,G(0x1cadf30),{entry_rsp});'
  --call '1cae5b0=tse::traffic::CallTrafficService(c,G(0x1cae5b0),{entry_rsp});'
  --call '1caebb0=tse::traffic::CallTrafficService(c,G(0x1caebb0),{entry_rsp});'
  # MSVC _Init_thread_header/_footer: GTA's thread (its TLS block, useTls) has initialised every static on this path
  --call '241a5bc=liftUnreached(0x241a5bc);' --call '241a624=liftUnreached(0x241a624);'
  # CRT (Wine ucrtbase)
  --icall '51226fc=x[0]=simd::set_ss(crtSqrtf(lane0(x[0])));'
  --icall '512265c=x[0]=simd::set_ss(crtCosf(lane0(x[0])));'
  --icall '51226e4=x[0]=simd::set_ss(crtSinf(lane0(x[0])));'
  --icall '512261c=x[0]=simd::set_ss(crtAcosf(lane0(x[0])));'
  --icall '5122644=x[0]=simd::set_ss(crtAtan2f(lane0(x[0]),lane0(x[1])));'
  --icall '51226d4=x[0]=simd::set_ss(crtPowf(lane0(x[0]),lane0(x[1])));'
  --icall '512292c=g[0]=static_cast<uint32_t>(crtRand());'
)
python3 engine/tools/lift.py "${args[@]}" "$@" > engine/src/vehicle/f27cf0.inc
