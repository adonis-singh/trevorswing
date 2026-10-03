#!/usr/bin/env bash
# GTA d69050/d4e8d0: ped-intelligence factory/pool, with native allocator/config/TLS/pool services.
set -euo pipefail
cd "$(dirname "$0")/../../.."
args=()
for routine in 18a0 149060 15a490 241a5bc 241a7cc 241a624; do
  args+=(--call "$routine=CallTrafficService(c,G(0x$routine),{entry_rsp});")
done
python3 engine/tools/lift.py d69050 liftedPedIntelligenceFactory 'rcx:ptr->rax' --follow --open-sites \
  --rdata-global --gs gTeb --rsp-arg --entry 'd4e8d0=liftedPedIntelligencePool=rcx:u64,rdx:u64,r8:u64->void' \
  --export d69050 --export d4e8d0 "${args[@]}" > engine/src/traffic/lifted/ped_intelligence_init.inc
