#!/usr/bin/env bash
# Regenerates engine/src/vehicle/f27cf0.inc: GTA's vehicle wheel/body integrator job 0xf27cf0 and its whole call tree,
# translated by engine/tools/lift.py. The names in the statements are defined in engine/src/vehicle/integrator.cpp.
# Extra arguments go to lift.py (--probe FUNC_RVA for tse_vehicle_replay TSE_PROBE_CALL; never commit a probed .inc).
set -euo pipefail
cd "$(dirname "$0")/../../.."
D() { echo "--global $1=(gd$2+$3)"; }
args=(
  f27cf0 liftedIntegrateJob 'rcx:ptr->rax' --follow --stack 0x8000 --gs gTeb
  # sub-handling GetType (vtable slot 2) on rcx
  $(for s in f27e22 f27e6a f287a5 f287da f294b2 f294fa f1ddb5 f1ddea f1e025 f1e05a f1e36e f1e4d2 f1e5aa f1e86a \
             f1fcfe f1fd4a f20585 f205ba f213f8 f2142a f23182 f232ba f23512 f2355a f235d5 f2360a f23699 f236da f2372a \
             e759ee e75a2a e75a8e e75aca f2a5b1 f2a768; do
      echo "--site $s=g[0]=static_cast<uint32_t>(subHandlingType(g[1]));"; done)
  --site 'f239b5=x[0]=simd::set_ss(archetypeSlot70(g[1]));'
  # collider type != 0 (articulated) variants of the velocity/force setters: not used by cars
  --call '1cadef0=__builtin_trap();' --call '1cadf30=__builtin_trap();' --call '1cae5b0=__builtin_trap();'
  --call '1caebb0=__builtin_trap();'
  # MSVC _Init_thread_header/_footer: the TEB (gTeb) makes every thread-safe static look initialised
  --call '241a5bc=__builtin_trap();' --call '241a624=__builtin_trap();'
  --call '2479f10=std::memcpy(reinterpret_cast<void*>(P(g[1],g[8])),reinterpret_cast<const void*>(P(g[2],g[8])),g[8]);g[0]=g[1];'
  # CRT (Wine ucrtbase)
  --icall '51226fc=x[0]=simd::set_ss(crtSqrtf(lane0(x[0])));'
  --icall '512265c=x[0]=simd::set_ss(crtCosf(lane0(x[0])));'
  --icall '51226e4=x[0]=simd::set_ss(crtSinf(lane0(x[0])));'
  --icall '512261c=x[0]=simd::set_ss(crtAcosf(lane0(x[0])));'
  --icall '5122644=x[0]=simd::set_ss(crtAtan2f(lane0(x[0]),lane0(x[1])));'
  --icall '51226d4=x[0]=simd::set_ss(crtPowf(lane0(x[0]),lane0(x[1])));'
  --icall '512292c=g[0]=static_cast<uint32_t>(crtRand());'
  $(D 28cae00 28cae00 0) $(D 28cae28 28cae00 0x28)
  $(D 2e9726c 2e97260 0xc) $(D 2e97518 2e97500 0x18)
  $(D 4356810 4356800 0x10)
  $(D 43dfb28 43dfb20 8) $(D 43dfb2c 43dfb20 0xc) $(D 43dfb30 43dfb20 0x10)
  $(D 44556b4 44556b0 4)
  $(D 446971d 4469700 0x1d)
  $(for o in $(seq 0x64 0x10 0x174); do printf -- '--global %x=(gd4714900+%#x) ' $((0x4714900 + o)) $o; done)
  $(D 471d920 471d920 0)
  $(for o in 74 150 154 158 160 170 174 180 184 2e0 2e4 2e8 380 384 388; do printf -- '--global %x=(gd481dc00+0x%s) ' $((0x481dc00 + 0x$o)) $o; done)
)
python3 engine/tools/lift.py "${args[@]}" "$@" > engine/src/vehicle/f27cf0.inc
