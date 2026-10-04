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

# f781a0 constructs vehicle-intelligence and optional-entry pools; existing ebb710/TLS stay boot-owned.
python3 engine/tools/lift.py f781a0 liftedVehicleIntelligenceFactory 'rcx:ptr->rax' --follow --open-sites \
  --rdata-global --gs gTeb --rsp-arg --export f781a0 --export f66600 --export f781e0 \
  --call '18a0=CallTrafficService(c,G(0x18a0),{entry_rsp});' \
  --call '149060=CallTrafficService(c,G(0x149060),{entry_rsp});' \
  --call '15a490=CallTrafficService(c,G(0x15a490),{entry_rsp});' \
  --call 'ebb710=CallTrafficService(c,G(0xebb710),{entry_rsp});' \
  --call '241a5bc=CallTrafficService(c,G(0x241a5bc),{entry_rsp});' \
  --call '241a7cc=CallTrafficService(c,G(0x241a7cc),{entry_rsp});' \
  --call '241a624=CallTrafficService(c,G(0x241a624),{entry_rsp});' > engine/src/traffic/lifted/vehicle_intelligence_init.inc

# AI-LOD registries resize24-byte ped and16-byte vehicle entries; native allocation/free stay required.
python3 engine/tools/lift.py d93a80 liftedPedLodResize 'rcx:ptr,rdx:u32->void' --follow --open-sites \
  --rdata-global --gs gTeb --rsp-arg --export d93a80 --export f64d50 \
  --call '18b0=CallTrafficService(c,G(0x18b0),{entry_rsp});' \
  --call '18d0=CallTrafficService(c,G(0x18d0),{entry_rsp});' > engine/src/traffic/lifted/population_lod.inc

# d8d160 scans the native encoded CPed pool every2000ms; no initializer or replacement registry.
python3 engine/tools/lift.py d8d160 liftedPopulationPedCount '->rax' --rdata-global --rsp-arg \
  --export d8d160 > engine/src/traffic/lifted/population_count.inc

# d8cd20 derives live spawn budgets from authored zone/density and existing quality interpolation.
python3 engine/tools/lift.py d8cd20 liftedPopulationTuning '->void' --follow --rdata-global --rsp-arg --gs gTeb --open-sites \
  --export d8cd20 --export 1332470 --export d8cb20 --export d90100 --export 9398e0 --export 939940 --export d8c030 --export dadfa0 --export dae240 --export d8a890 --export d902b0 --export d8b2e0 --export d8aea0 --export d8aaa0 --export d8bc30 --export dad750 --export dad890 --export dadc20 --export d90520 --export d905e0 --export d90c50 \
  --call 'aa4680=CallTrafficService(c,G(0xaa4680),{entry_rsp});' \
  --call 'd8c030=CallTrafficService(c,G(0xd8c030),{entry_rsp});' \
  --call 'ac68a0=CallTrafficService(c,G(0xac68a0),{entry_rsp});' \
  --call 'dadfa0=CallTrafficService(c,G(0xdadfa0),{entry_rsp});' \
  --call 'dae240=CallTrafficService(c,G(0xdae240),{entry_rsp});' \
  --call 'd8a890=CallTrafficService(c,G(0xd8a890),{entry_rsp});' \
  --dispatch-fallback '(CallTrafficService(c,G(target),c.g[4]),true)' \
  --call '1bb0=CallTrafficService(c,G(0x1bb0),{entry_rsp});' \
  --call '241a7bc=CallTrafficService(c,G(0x241a7bc),{entry_rsp});' \
  --call '102020=CallTrafficService(c,G(0x102020),{entry_rsp});' \
  --call '938dc0=CallTrafficService(c,G(0x938dc0),{entry_rsp});' \
  --call '18b0=CallTrafficService(c,G(0x18b0),{entry_rsp});' \
  --call '18d0=CallTrafficService(c,G(0x18d0),{entry_rsp});' \
  --call '4d50b0=CallTrafficService(c,G(0x4d50b0),{entry_rsp});' \
  --call 'd8bf00=CallTrafficService(c,G(0xd8bf00),{entry_rsp});' \
  --call '939940=CallTrafficService(c,G(0x939940),{entry_rsp});' \
  --call '9398e0=CallTrafficService(c,G(0x9398e0),{entry_rsp});' \
  --call 'd90100=CallTrafficService(c,G(0xd90100),{entry_rsp});' \
  --call 'c10830=CallTrafficService(c,G(0xc10830),{entry_rsp});' \
  --call 'd902b0=CallTrafficService(c,G(0xd902b0),{entry_rsp});' \
  --call '13b9040=CallTrafficService(c,G(0x13b9040),{entry_rsp});' \
  --call '13d37b0=CallTrafficService(c,G(0x13d37b0),{entry_rsp});' \
  --call '1332470=CallTrafficService(c,G(0x1332470),{entry_rsp});' \
  --call 'c3ed60=CallTrafficService(c,G(0xc3ed60),{entry_rsp});' \
  --call '11a040=CallTrafficService(c,G(0x11a040),{entry_rsp});' \
  --call '4f8450=CallTrafficService(c,G(0x4f8450),{entry_rsp});' \
  --call '4f92a0=CallTrafficService(c,G(0x4f92a0),{entry_rsp});' \
  --call '4f85d0=CallTrafficService(c,G(0x4f85d0),{entry_rsp});' \
  --call '11ade0=CallTrafficService(c,G(0x11ade0),{entry_rsp});' \
  --call '247a2f0=CallTrafficService(c,G(0x247a2f0),{entry_rsp});' \
  --call '2479f30=CallTrafficService(c,G(0x2479f30),{entry_rsp});' \
  --site 'd8b429=wr<uint64_t>(g[4]-8,G(0xd8b42b)); CallTrafficService(c,G(0x5122784),g[4]-8,true);' \
  --site 'd8b43d=wr<uint64_t>(g[4]-8,G(0xd8b43f)); CallTrafficService(c,G(0x5122784),g[4]-8,true);' \
  --site 'd8b451=wr<uint64_t>(g[4]-8,G(0xd8b453)); CallTrafficService(c,G(0x5122784),g[4]-8,true);' \
  --site 'd8b465=wr<uint64_t>(g[4]-8,G(0xd8b467)); CallTrafficService(c,G(0x5122784),g[4]-8,true);' \
  --site 'd8b479=wr<uint64_t>(g[4]-8,G(0xd8b47b)); CallTrafficService(c,G(0x5122784),g[4]-8,true);' \
  --site 'd8b48d=wr<uint64_t>(g[4]-8,G(0xd8b48f)); CallTrafficService(c,G(0x5122784),g[4]-8,true);' \
  --site 'd8b4a1=wr<uint64_t>(g[4]-8,G(0xd8b4a3)); CallTrafficService(c,G(0x5122784),g[4]-8,true);' \
  --site 'd8b4b5=wr<uint64_t>(g[4]-8,G(0xd8b4b7)); CallTrafficService(c,G(0x5122784),g[4]-8,true);' \
  --site 'd8b4c9=wr<uint64_t>(g[4]-8,G(0xd8b4cb)); CallTrafficService(c,G(0x5122784),g[4]-8,true);' \
  --site 'd8b4dd=wr<uint64_t>(g[4]-8,G(0xd8b4df)); CallTrafficService(c,G(0x5122784),g[4]-8,true);' \
  --icall '5122784=CallTrafficService(c,G(0x5122784),{entry_rsp},true);' \
  --icall '51226fc=CallTrafficService(c,G(0x51226fc),{entry_rsp},true);' > engine/src/traffic/lifted/population_tuning.inc

# Actual rewritten guard target5906b63: population-cycle phase controller; guarded entry remains required.
python3 engine/tools/lift.py 5906b63 liftedPopulationCyclePhase 'rcx:u32->void' --open-sites --rdata-global \
  --gs gTeb --rsp-arg --export 5906b63 \
  --call '2479f30=CallTrafficService(c,G(0x2479f30),{entry_rsp});' \
  --call 'd8b150=CallTrafficService(c,G(0xd8b150),{entry_rsp});' \
  --call 'd8bf00=CallTrafficService(c,G(0xd8bf00),{entry_rsp});' \
  --call 'd8cb20=CallTrafficService(c,G(0xd8cb20),{entry_rsp});' \
  --call 'd8b2e0=CallTrafficService(c,G(0xd8b2e0),{entry_rsp});' \
  --call 'd90520=CallTrafficService(c,G(0xd90520),{entry_rsp});' > engine/src/traffic/lifted/population_cycle_phase.inc

# Actual1a6db12 zone continuation consumes d90a30's existing0x48-byte outer frame.
python3 engine/tools/lift.py 1a6db12 liftedPopulationZonePhase 'rcx:u32->void' --open-sites --rdata-global \
  --rsp-arg --export 1a6db12 \
  --call '18d0=CallTrafficService(c,G(0x18d0),{entry_rsp});' \
  --call 'aa4680=CallTrafficService(c,G(0xaa4680),{entry_rsp});' \
  --call 'aa4460=CallTrafficService(c,G(0xaa4460),{entry_rsp});' \
  --call 'dae3e0=CallTrafficService(c,G(0xdae3e0),{entry_rsp});' \
  --call 'dae510=CallTrafficService(c,G(0xdae510),{entry_rsp});' \
  --call 'd90c50=CallTrafficService(c,G(0xd90c50),{entry_rsp});' > engine/src/traffic/lifted/population_zone_phase.inc
