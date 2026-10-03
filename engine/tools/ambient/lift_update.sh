#!/usr/bin/env bash
# Extract the runtime boundary already present in boot.inc; retain the solver/level service ownership.
set -euo pipefail
cd "$(dirname "$0")/../../.."
python3 engine/tools/lift.py 1080dd0 liftedSimulatorUpdate 'rcx:ptr,xmm1:f32,r8:u32->void' \
  --rsp-arg --follow --open-sites \
  --call '1080ae0=updateHost->step(g[4]-8,g[1],simd::cvtss_f32(x[1]),static_cast<uint32_t>(g[8]));' \
  --call '1ec8f30=updateHost->flushLevel(g[4]-8,g[1]);' \
  --call '107d630=updateHost->drainDeferred(g[4]-8,g[1]);' \
  --site '1080f0e=wr<uint64_t>(g[4]-8,G(0x1080f14)); updateHost->completed(g[4]-8,g[1],rd<uint64_t>(g[7]+0x8b0));' \
  > engine/src/physics/simulator/update.inc
