#!/usr/bin/env bash
# Native CGameWorld entity callback proxies; downstream entity virtual bodies remain required services.
set -euo pipefail
cd "$(dirname "$0")/../../.."
roots=(c7f350 c7f370 c7f7e0 c7f5d0 c7f560 c7f580 c7f5a0 c7f6b0 c7f780 c7f7a0 c7f940 c7f950)
exports=()
for routine in "${roots[@]}"; do exports+=(--export "$routine"); done
python3 engine/tools/lift.py c7f560 liftedWorldEntity 'rcx:ptr,rdx:ptr->rax' --open-sites \
  --rdata-global --rsp-arg "${exports[@]}" \
  --call '15c6d30=CallTrafficService(c,G(0x15c6d30),{entry_rsp});' \
  --call 'c802d0=CallTrafficService(c,G(0xc802d0),{entry_rsp});' \
  --call '1b65120=CallTrafficService(c,G(0x1b65120),{entry_rsp});' \
  --call 'fed410=CallTrafficService(c,G(0xfed410),{entry_rsp});' \
  --call 'fed330=CallTrafficService(c,G(0xfed330),{entry_rsp});' \
  --call 'e153e0=CallTrafficService(c,G(0xe153e0),{entry_rsp});' \
  --call '7142e0=CallTrafficService(c,G(0x7142e0),{entry_rsp});' \
  --call '33e90=CallTrafficService(c,G(0x33e90),{entry_rsp});' \
  --call '787030=CallTrafficService(c,G(0x787030),{entry_rsp});' \
  --call '1afe900=CallTrafficService(c,G(0x1afe900),{entry_rsp});' \
  --call '1afe150=CallTrafficService(c,G(0x1afe150),{entry_rsp});' \
  --call '15dd0f0=CallTrafficService(c,G(0x15dd0f0),{entry_rsp});' \
  --dispatch-fallback '(CallTrafficService(c,G(target),c.g[4]),true)' \
  > engine/src/traffic/lifted/world_entity.inc

# CGameWorld mode initialization registers the same native callbacks, then builds its world list.
python3 engine/tools/lift.py c4f210 liftedInitializeWorld 'rcx:u32->rax' --rdata-global --rsp-arg \
  --export c4f210 \
  --call 'fed200=CallTrafficService(c,G(0xfed200),{entry_rsp});' \
  --call 'fed280=CallTrafficService(c,G(0xfed280),{entry_rsp});' \
  --call '18a0=CallTrafficService(c,G(0x18a0),{entry_rsp});' \
  --call '9412e0=CallTrafficService(c,G(0x9412e0),{entry_rsp});' \
  --call '940940=CallTrafficService(c,G(0x940940),{entry_rsp});' \
  > engine/src/traffic/lifted/world_init.inc

# Native entity region/reaction wrappers reuse the existing entity-to-region selector791610.
python3 engine/tools/lift.py 787030 liftedWorldEntityQuery 'rcx:ptr->rax' --follow --rdata-global --rsp-arg --open-sites --guard-stack \
  --export 787030 --export c1f7a0 --export 15c6d30 --export e153e0 --export c6fd40 --export c67000 --export 93b6e0 --export c10830 --export 1109390 --export 20e7a30 --export a84250 --export a9c120 --export a87520 --export a839b0 --export a83ae0 --export a83720 --export a83d40 --export 1fabd50 --export 1fac130 --export 1f9ce90 --export 1fabc80 --export a9c140 --export a9be90 --export 1fab540 --export a9a910 --export a76ed0 --export 20e7970 \
  --call 'a87810=CallTrafficService(c,G(0xa87810),{entry_rsp});' \
  --call 'a839b0=CallTrafficService(c,G(0xa839b0),{entry_rsp});' \
  --call 'a83ae0=CallTrafficService(c,G(0xa83ae0),{entry_rsp});' \
  --call 'a83720=CallTrafficService(c,G(0xa83720),{entry_rsp});' \
  --call 'a83d40=CallTrafficService(c,G(0xa83d40),{entry_rsp});' \
  --call '1fabd50=CallTrafficService(c,G(0x1fabd50),{entry_rsp});' \
  --call '1fac130=CallTrafficService(c,G(0x1fac130),{entry_rsp});' \
  --call '1f9ce90=CallTrafficService(c,G(0x1f9ce90),{entry_rsp});' \
  --call '1fabc80=CallTrafficService(c,G(0x1fabc80),{entry_rsp});' \
  --call 'a9c290=CallTrafficService(c,G(0xa9c290),{entry_rsp});' \
  --call 'a9c140=CallTrafficService(c,G(0xa9c140),{entry_rsp});' \
  --call 'a9be90=CallTrafficService(c,G(0xa9be90),{entry_rsp});' \
  --call 'a9a910=CallTrafficService(c,G(0xa9a910),{entry_rsp});' \
  --call '18a0=CallTrafficService(c,G(0x18a0),{entry_rsp});' \
  --call '12c140=CallTrafficService(c,G(0x12c140),{entry_rsp});' \
  --call '12c880=CallTrafficService(c,G(0x12c880),{entry_rsp});' \
  --call '12c870=CallTrafficService(c,G(0x12c870),{entry_rsp});' \
  --call '1388f0=CallTrafficService(c,G(0x1388f0),{entry_rsp});' \
  --call '138920=CallTrafficService(c,G(0x138920),{entry_rsp});' \
  --call 'a84250=CallTrafficService(c,G(0xa84250),{entry_rsp});' \
  --call 'a9c120=CallTrafficService(c,G(0xa9c120),{entry_rsp});' \
  --call '791610=CallTrafficService(c,G(0x791610),{entry_rsp});' \
  --call 'e14fa0=CallTrafficService(c,G(0xe14fa0),{entry_rsp});' \
  --call '93b6e0=CallTrafficService(c,G(0x93b6e0),{entry_rsp});' \
  --call '15a9c0=CallTrafficService(c,G(0x15a9c0),{entry_rsp});' \
  --call '93f550=CallTrafficService(c,G(0x93f550),{entry_rsp});' \
  --dispatch-fallback '(CallTrafficService(c,G(target),c.g[4]),true)' \
  > engine/src/traffic/lifted/world_helpers.inc

# Native world-list object creation and replacement; pool/lock/allocator services remain required.
python3 engine/tools/lift.py 9412e0 liftedWorldListCreate 'rcx:ptr->rax' --rdata-global --rsp-arg \
  --export 9412e0 --export 940940 --export 1597e0 --export 93e670 --export 159880 --export 15a180 --export 159a90 --export 15d270 --export dae3e0 --export dae510 \
  --call '1597e0=CallTrafficService(c,G(0x1597e0),{entry_rsp});' \
  --call '15a7c0=CallTrafficService(c,G(0x15a7c0),{entry_rsp});' \
  --call '93e670=CallTrafficService(c,G(0x93e670),{entry_rsp});' \
  --call '18a0=CallTrafficService(c,G(0x18a0),{entry_rsp});' \
  --call '18b0=CallTrafficService(c,G(0x18b0),{entry_rsp});' \
  --call '18d0=CallTrafficService(c,G(0x18d0),{entry_rsp});' \
  --call 'ccca30=CallTrafficService(c,G(0xccca30),{entry_rsp});' \
  --call '1e700f0=CallTrafficService(c,G(0x1e700f0),{entry_rsp});' \
  --call '159880=CallTrafficService(c,G(0x159880),{entry_rsp});' \
  --call '15a180=CallTrafficService(c,G(0x15a180),{entry_rsp});' \
  --call '159a90=CallTrafficService(c,G(0x159a90),{entry_rsp});' \
  --call '2479f20=CallTrafficService(c,G(0x2479f20),{entry_rsp});' \
  --call '15d270=CallTrafficService(c,G(0x15d270),{entry_rsp});' \
  > engine/src/traffic/lifted/world_list.inc
