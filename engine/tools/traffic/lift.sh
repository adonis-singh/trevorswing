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
  # entity position table [0x435f760] (radius queries 0x1168c30, locked only when 0x44c159c is set)
  $(D 435f760 435f760 0) $(D 44c159c 44c14e0 0xbc) --call '1388f0=__builtin_trap();' --call '138920=__builtin_trap();'
  --icall '512292c=g[0]=crtRand();' --stack 0x10000 $(D 512292c 512292c 0)
  # MWC random state 0x286ad30 (the route search's); constant 1000 at 0x29250c4; follow-route look-ahead tunable
  # 0x42f3954 (float); 0x42e40a0 (u8, compared with vehicle +0xde); count 0x43de12c; flag 0x4437352; vehicle pool
  # holder 0x435f240
  --global '286ad30=(reinterpret_cast<uint8_t*>(gRouteWorld.mwc))'
  --global '286ad34=(reinterpret_cast<uint8_t*>(gRouteWorld.mwc)+4)'
  $(D 29250c4 29250c0 4) $(D 42f3954 42f3950 4) $(D 42e40a0 42e40a0 0) $(D 43de12c 43de120 0xc)
  $(D 4437352 44357c0 0x1b92) $(D 435f240 435f240 0)
  # function-local statics of 0xf881d0 (world bounds min 0x4449d10 / max 0x4449d30, copies 0x4449d50 / 0x4449d60,
  # guards 0x4449d20 / 0x4449d40 / 0x4449d70) and 0x1627630 (look-ahead time 0x47b4194, guard 0x47b4198); last
  # convertible roof change 0x47b4174; 0x47b4170
  $(for o in 0 8 10 18 20 28 30 38 40 48 50 58 60; do echo "--global $(printf %x $((0x4449d10 + 0x$o)))=(gd4449d10+0x$o)"; done)
  $(D 47b4170 47b4130 0x40) $(D 47b4174 47b4130 0x44) $(D 47b4194 47b4130 0x64) $(D 47b4198 47b4130 0x68)
  # weather: rain 0x47125b4 / 0x47125b8, types 0x4712880 / 0x4712884 (the convertible roof check 0xeb7d20)
  $(D 47125b4 47125b0 4) $(D 47125b8 47125b0 8) $(D 4712880 47125b0 0x2d0) $(D 4712884 47125b0 0x2d4)
  # constants (0, 0, 0) at 0x481dd60
  $(D 481dd60 481dc00 0x160) $(D 481dd64 481dc00 0x164) $(D 481dd68 481dc00 0x168)
  # path search (0xf4ffe0, route to a target): node buckets 0x442c9c0 (5000 u32, -1 at startup) after CPathFind,
  # static cos 4 deg 0x44317e0 (guard 0x44317e4); next-node flag 0x4437470; population zones [0x47169e8] (count u16
  # 0x47169f0, zone filter 0x12d5070); 0x472daa0; route search enable 0x28d2d68; player info [0x434a958]; bias nodes
  # 0x43ddb00 (count 0x43ddf10); statics of the wander 0x47b4150 / 0x47b4160 / 0x47b4168 (guard 0x47b416c)
  $(D 442c9c0 4426e10 0x5bb0) $(D 442c9c4 4426e10 0x5bb4) $(D 44317e0 4426e10 0xa9d0) $(D 44317e4 4426e10 0xa9d4)
  $(D 4437470 4437470 0) $(D 47169e8 47169e0 8) $(D 47169f0 47169e0 0x10) $(D 472daa0 472daa0 0)
  $(D 28d2d68 28d2d60 8) $(D 434a958 434a950 8) $(D 43ddb00 43ddb00 0) $(D 43ddf10 43ddf10 0)
  $(D 47b4150 47b4130 0x20) $(D 47b4160 47b4130 0x30) $(D 47b4168 47b4130 0x38) $(D 47b416c 47b4130 0x3c)
  # path region streaming request (every region is resident)
  --call 'f4dd70=(void)0;'
  --gs gTeb --call '241a5bc=__builtin_trap();' --call '241a624=__builtin_trap();'
  --icall '512265c=x[0]=simd::set_ss(crtCosf(lane0(x[0])));'
  --icall '51226e4=x[0]=simd::set_ss(crtSinf(lane0(x[0])));'
  --icall '5122644=x[0]=simd::set_ss(crtAtan2f(lane0(x[0]),lane0(x[1])));'
  --icall '51226fc=x[0]=simd::set_ss(crtSqrtf(lane0(x[0])));'
  # regd entity reference [rcx+8] (0x8baa0 resolves network ids only when 0x29cb211 is set, never offline)
  --call '8baa0=g[0]=rd<uint64_t>(g[1]+8);'
  # the follow-route translation (lifted/1621d30.inc)
  --call '1621d30=followRouteBuild(g[1],g[2],g[8],g[9],rd<uint64_t>(g[4]+0x20),rd<uint64_t>(g[4]+0x28));'
  # camera frame 0xd6ba20(frame, 0) and the viewport sphere test 0x160e10(pos, radius) of the route search wander
  --call 'd6ba20=gCameraFrame(g[1],g[2]);'
  --call '160e10=g[0]=gSphereVisible(g[1],lane0(x[1]));'
  # operator new (key in rcx, size in rdx); task pool [0x47ac748] (size rdx, alignment r8)
  --call '15a7c0=g[0]=gAllocAligned(g[2]);'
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
  --site 'f88212=@1bb0' --site 'f87900=@fdcc10' --site 'f8c7a5=@fdcb80,1bb0'
  # SetSubTask 0xcd45e0: the replaced subtask's deleting destructor (vf 0x30)
  --site 'cd4601=gDeleteTask(g[1]);'
  --site 'f88f08=@f8da40'
  $(for s in f86b9d f8aed3 f8ad7a f8b065 f8b34f; do echo "--site $s=@32750"; done) --site 'f8a796=@fc06f0'
  $(for s in f464c7 f469e6 f47ab6 f8b02f f69ce6; do echo "--site $s=@fdcb80,1bb0"; done)
  # driver ped's task 0x35 (ped intelligence +0x378) object [+0x98] vf 0x190
  --site 'f88bdc=__builtin_trap();' --site 'f88bf6=__builtin_trap();'
  # convertible roof task 0x1fc into the vehicle's secondary task tree (intelligence +0x7d0, vf 0x40)
  --call 'eb7e40=__builtin_trap();' --call 'eb7f10=__builtin_trap();'
  # intelligence +0x8c0 -> [+0xd0] (+0x4b set) -> [+0x218] vf 0x258; the task chain's vf 0x258
  --site 'f47b17=__builtin_trap();' --site 'f47b46=@fdcba0,1bb0'
  --site 'f8aeed=@1bb0' --site 'f8b3b6=@1bb0' --site 'f8adca=@fc06f0' --site 'f8af6e=@fc06f0' --site 'f8add6=@fdcba0,1bb0'
  # vehicle vf 0x388 velocity, 0x1c8, 0x1d0 bounding box max, 0x78 frag instance
  --site '16247ed=@eb6ea0' --site '162710b=@eb6ea0' --site '16211ae=@eb6ea0'
  --site '1620bf3=@c15360' --site '162177d=@c15360' --site '161e813=@c15360'
  $(for s in 1621ba3 16366b4 1627911 1627a9a; do echo "--site $s=@eb6ea0"; done)
  $(for s in 1636f2b 1620c3d 1621201 16217c7 1627818 162783e 161e859 163675c 1627abc 1627ace; do echo "--site $s=@c153c0"; done)
  --site 'e19246=@f33740' --site 'c1536b=@f33740'
  --site 'cd40b6=@1bb0' --site 'cd40c7=@1bb0' --site 'cd40db=@1bb0'
  --site 'f8a918=@c153c0' --site 'f8ab36=@c14d80' --site 'c14d8b=@f33740' --site 'c153cb=@f33740'
  # route search FSM (vtable 0x26a9550) run by 0x16150f0: vf 8, update vf 0x10, vf 0x18
  --site '16150fe=@1bb0' --site '1615224=@1f90'
  $(for s in 1615155 1615186 1615195 16151ac 16151cb 16151e8 1615202; do echo "--site $s=@1619fd0"; done)
  # vehicle gadgets (+0xc88): only with driving flag 0x100000
  --site 'ddf521=__builtin_trap();'
  # cruise UpdateFSM 0xf87540: restart vf 0x2a0; states 3-10 (OnEnter / OnUpdate / OnExit) not translated yet
  --site 'f875b6=@f86a90'
  $(for f in f89030 f89180 f89710 f89850 f89950 f89b30 f89d00 f89e10 f89e50 f89fa0 f8a090 f8a1f0 f8a220 f8a370 \
      f8a440 f8a550 f8a5b0; do echo "--call $f=liftNotTranslated(0x$f);"; done)
)
lift() { python3 engine/tools/lift.py "$@" --follow "${common[@]}" "${tasks[@]}"; }
# G(rva) is left only for code addresses (.text ends at 0x247a400: jump tables); any other G( is an unmapped global
unmapped() {
  local bad
  bad=$({ grep -o 'G(0x[0-9a-f]*ull)' "$1" || true; } | sort -u | while read -r g; do
    v=${g#G(}; v=${v%ull)}; if [ $((v)) -ge $((0x247a400)) ]; then echo "$g"; fi; done)
  if [ -n "$bad" ]; then echo "$1: unmapped globals:" $bad >&2; exit 1; fi
}
# lift.sh check RVA: list what does not translate in RVA's tree with the arguments above
if [ "${1:-}" = check ]; then lift "$2" x 'rcx:ptr->eax' --check "${@:3}" | tail -40; exit; fi
if [ "${1:-}" = open ]; then lift "$2" x 'rcx:ptr->eax' --open-sites "${@:3}"; exit; fi
lift 1621d30 liftedFollowRouteBuild 'rcx:ptr,rdx:ptr,r8:ptr,r9:u32,s28:ptr,s30:ptr->void' \
  > engine/src/traffic/lifted/1621d30.inc
lift f87540 liftedCruiseUpdateFSM 'rcx:ptr,rdx:u32,r8:u32->eax' > engine/src/traffic/lifted/f87540.inc
for f in engine/src/traffic/lifted/{1621d30,f87540}.inc; do unmapped "$f"; done
