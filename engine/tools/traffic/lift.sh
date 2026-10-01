#!/usr/bin/env bash
# Regenerates engine/src/traffic/lifted/*.inc: GTA traffic AI functions and their call trees, translated by
# engine/tools/lift.py. The names in the statements are defined in engine/src/traffic/lifted.cpp.
# Usage: lift.sh (regenerate all) | lift.sh check RVA [lift.py args] (what in RVA's tree does not translate)
set -euo pipefail
cd "$(dirname "$0")/../../.."
D() { echo "--global $1=(gd$2+$3)"; }
V() { for v; do echo "--global $v=gtaVtable(0x$v)"; done; }
mkdir -p engine/src/traffic/lifted
common=(
  # CPathFind (regions +0x1640, empty link +0x4f64), junctions (0x80 x 0x890), road records [0x43dfe90]/0x43dfe98
  $(D 4426e10 4426e10 0) $(D 442bd74 4426e10 0x4f64)
  $(D 43e18e0 43e18e0 0) $(D 43e20bc 43e18e0 0x7dc)
  $(D 43dfe90 43dfe90 0) $(D 43dfe98 43dfe90 8)
  $(D 43e10b0 43e10b0 0) $(D 2a7dd30 2a7dd30 0)
  $(D 481dc74 481dc00 0x74) $(D 481dd30 481dc00 0x130) $(D 481dd80 481dc00 0x180) $(D 481dd84 481dc00 0x184)
  $(D 481dee0 481dc00 0x2e0) $(D 481dee8 481dc00 0x2e8)
  # vehicle timeslice table (0xf8a7c0 with p3 = 0)
  $(D 44c14e0 44c14e0 0) $(D 44c1520 44c14e0 0x40)
  # game timer 0x2e97268 (ms), frame counter 0x2e9726c; allocator key 0x47b4138..0x47b4148
  $(D 2e97268 2e97260 8) $(D 2e9726c 2e97260 0xc)
  $(D 47b4138 47b4130 8) $(D 47b4140 47b4130 0x10) $(D 47b4148 47b4130 0x18)
  # function-local static vec 0.2 at 0x47b4180, its guard 0x47b4190 and the TLS index 0x2e97518 (fake TEB gTeb:
  # guard 0 and thread epoch 0 read as initialised)
  $(D 47b4180 47b4130 0x50) $(D 47b4188 47b4130 0x58) $(D 47b4190 47b4130 0x60) $(D 2e97518 2e97260 0x2b8)
  # network game flag 0x29cb211 (0 offline); prefetch stride 0x2e1db70; replay state 0x3e31acc, 0x4a18178,
  # 0x4a18220 (0x3e80eb8 is only passed along); script road speed zones (0x20 each) 0x44357c0, count 0x4437340;
  # task constructor defaults 0x44c1fc0, 0x47a0694, 0x47a0698; ped personality table [0x471d3d8] (0xb8 each);
  # task pool [0x47ac748]; zero vector 0x481dd50
  $(D 29cb211 29cb210 1) $(D 2e1db70 2e1db70 0) $(D 3e31acc 3e31ac0 0xc) $(D 3e80eb8 3e31ac0 0)
  $(D 4a18178 4a18170 8) $(D 4a18220 4a18170 0xb0) $(D 44357c0 44357c0 0) $(D 4437340 44357c0 0x1b80)
  $(D 44c1fc0 44c1fc0 0) $(D 47a0694 47a0690 4) $(D 47a0698 47a0690 8) $(D 471d3d8 471d3d0 8)
  $(D 47ac748 47ac740 8) $(D 481dd50 481dc00 0x150)
  # vtables stored into constructed objects keep their GTA addresses (dispatch reads the slots through them)
  $(V 262d9a0 264cb20 264ae10 26a8dc0)
  --gs gTeb --call '241a5bc=__builtin_trap();' --call '241a624=__builtin_trap();'
  --icall '512265c=x[0]=_mm_set_ss(crtCosf(lane0(x[0])));'
  --icall '51226e4=x[0]=_mm_set_ss(crtSinf(lane0(x[0])));'
  --icall '5122644=x[0]=_mm_set_ss(crtAtan2f(lane0(x[0]),lane0(x[1])));'
  --icall '51226fc=x[0]=_mm_set_ss(crtSqrtf(lane0(x[0])));'
  # regd entity reference [rcx+8] (0x8baa0 resolves network ids only when 0x29cb211 is set, never offline)
  --call '8baa0=g[0]=rd<uint64_t>(g[1]+8);'
  # engine route search port (route_search.cpp) and the follow-route translation
  --call '1619eb0=routeConstruct(g[1]);'
  --call '161b5b0=routeStart(g[1],g[2],g[8],g[9],rd<uint64_t>(g[4]+0x20),rd<uint32_t>(g[4]+0x28),rd<uint64_t>(g[4]+0x30));'
  --call '16150f0=g[0]=routeRun(g[1]);'
  --call '1621d30=followRouteBuild(g[1],g[2],g[8],g[9],rd<uint64_t>(g[4]+0x20),rd<uint64_t>(g[4]+0x28));'
  # operator new (key in rcx, size in rdx); task pool [0x47ac748] (size rdx, alignment r8)
  --call '15a7c0=g[0]=allocAligned(g[2]);'
  --call '1392b0=g[0]=gAlloc(g[2]);'
  # regd references are plain pointers: set (0x33e90), copy u16 + pointer (0x8ba40), unregister (0x33580)
  --call '33e90=wr<uint64_t>(g[1],g[2]);'
  --call '8ba40=wr<uint16_t>(g[1],rd<uint16_t>(g[2]));wr<uint64_t>(g[1]+8,rd<uint64_t>(g[2]+8));g[0]=g[1];'
  --call '33580=(void)0;'
  # navmesh path server line test of the three-point-turn check (probe at CTaskVehicleCruiseNew +0x58c)
  --call '16195e0=g[0]=gProbeStart(g[1],g[2],g[8],lane0(x[3]),rd<uint64_t>(g[4]+0x20),rd<uint64_t>(g[4]+0x28),rd<uint64_t>(g[4]+0x30),rd<uint64_t>(g[4]+0x38),rd<uint64_t>(g[4]+0x40),rd<uint64_t>(g[4]+0x48));'
  --call '1619530=g[0]=gProbePoll(g[1],g[2],g[8],g[9],rd<uint64_t>(g[4]+0x20),rd<uint64_t>(g[4]+0x28));'
  --call '1618860=gProbeCancel(g[1]);'
  # navmesh loaded at a position (0x11320b0(pos, b) -> bool)
  --call '11320b0=g[0]=gNavmeshLoaded(g[1],g[2]);'
)
# virtual calls, dispatched on the slot's GTA function. Tasks: 0x240 node list, 0x250 follow-route helper, 0x230
# target, 0x2a8 search flags, 0x2b0, 0x2b8, 0x2c0 preferred node list, 0x90. Vehicles: 0x1b0 bound radius, 0x1d0
# bounding box max, their 0x78 frag instance.
tasks=(
  $(for s in f47fc6 f66fb6 f879c6 f87b19 f61f46 f8823e; do echo "--site $s=@fdcb80,1bb0"; done)
  $(for s in f47cc6 f47cde f47cf4; do echo "--site $s=@f4210,1bb0"; done)
  $(for s in f878d5 f87d7d f87e39 f8a833 f8b88e; do echo "--site $s=@fc06f0"; done)
  $(for s in f87852 f87c7e f8a7eb; do echo "--site $s=@32750"; done)
  $(for s in f87890 f87ec0; do echo "--site $s=@1bb0"; done)
  --site 'f88212=@1bb0,33770' --site 'f87900=@fdcc10' --site 'f8c7a5=@fdcb80,1bb0'
  # SetSubTask 0xcd45e0: the replaced subtask's deleting destructor (vf 0x30)
  --site 'cd4601=gDeleteTask(g[1]);'
  # vehicle vf 0x388 velocity
  --site '16247ed=@eb6ea0'
  --site 'cd40b6=@1bb0' --site 'cd40c7=@1bb0' --site 'cd40db=@1bb0'
  --site 'f8a918=@c153c0' --site 'f8ab36=@c14d80' --site 'c14d8b=@f33740' --site 'c153cb=@f33740'
  # vehicle gadgets (+0xc88): only with driving flag 0x100000
  --site 'ddf521=__builtin_trap();'
)
lift() { python3 engine/tools/lift.py "$@" --follow "${common[@]}" "${tasks[@]}"; }
# lift.sh check RVA: list what does not translate in RVA's tree with the arguments above
if [ "${1:-}" = check ]; then lift "$2" x 'rcx:ptr->eax' --check "${@:3}" | tail -40; exit; fi
lift 1621d30 liftedFollowRouteBuild 'rcx:ptr,rdx:ptr,r8:ptr,r9:u32,s28:ptr,s30:ptr->void' \
  > engine/src/traffic/lifted/1621d30.inc
lift f87830 liftedCruiseState0Enter 'rcx:ptr->eax' > engine/src/traffic/lifted/f87830.inc
lift f87c30 liftedCruiseState0Update 'rcx:ptr->eax' > engine/src/traffic/lifted/f87c30.inc
lift f87fb0 liftedCruiseState2Enter 'rcx:ptr->eax' > engine/src/traffic/lifted/f87fb0.inc
