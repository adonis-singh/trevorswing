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

# d6a5a0 applies population limits through native13b9040 quality interpolation; settings/TLS remain boot-owned.
python3 engine/tools/lift.py d6a5a0 liftedPopulationConfig '->void' --follow --open-sites --rdata-global \
  --gs gTeb --rsp-arg --export d6a5a0 --export 13b9040 \
  --call '4b9000=CallTrafficService(c,G(0x4b9000),{entry_rsp});' \
  --call '507630=CallTrafficService(c,G(0x507630),{entry_rsp});' \
  --call '241a5bc=CallTrafficService(c,G(0x241a5bc),{entry_rsp});' \
  --call '241a7cc=CallTrafficService(c,G(0x241a7cc),{entry_rsp});' \
  --call '241a624=CallTrafficService(c,G(0x241a624),{entry_rsp});' > engine/src/traffic/lifted/population_config.inc
