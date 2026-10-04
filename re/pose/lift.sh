#!/usr/bin/env bash
# Regenerates port/pose/vm.inc: MSM2's pose VM, AnimOps_Run 0x2921c50 with the compile 0x29292e0 and the ops it
# dispatches, the command emitters a graph builds the buffer with, and the root motion interpreter 0x2936380 (the
# clips' motion tracks), plus the controller's per-frame root executor 0x2938e10 and local-space conversion
# 0x28cb50e..0x28cb5f5, lifted by re/lift_msm2.py. __chkstk 0x50672d0 is a no-op (the host stack is committed). The scratch
# allocator, the clip samplers and memcpy/memset are the host's (port/pose/pose.cpp); the paths the port does not
# take yet abort through poseUnported: op 3 (cmd 8, its clip set lookup 0x28fa6d0), op 4, op 9, op 10, op 13
# (callbacks), the ctx flag pass 0x2929070, the skin 0x292c210 and the
# entity's extra joints 0x292bff0/0x292c040.
set -euo pipefail
cd "$(dirname "$0")/../.."
root_globals=()
for i in {0..10}; do
  printf -v rva '0x%x' "$((0xa019a90 + i * 8))"
  root_globals+=(--global "$rva=(kRootSin+$i)")
done
for i in {0..13}; do
  printf -v rva '0x%x' "$((0xa019b50 + i * 8))"
  root_globals+=(--global "$rva=(kRootAcos+$i)")
done
data/venv/bin/python re/lift_msm2.py 0x2921c50 animOpsRun \
  'rcx:ptr,rdx:ptr,r8:ptr,r9:ptr,s28:ptr,s30:ptr,s38:ptr,s40:u32,s48:ptr,s50:ptr->rax' --follow --stack 0x10000 \
  --entry 0x2920c00=cmdInit='rcx:ptr,edx:u32,r9:u32->rax' \
  --entry 0x291fea0=cmdClip='rcx:ptr,rdx:ptr,r8:u32,xmm3:f32,s28:f32,s30:f32,s38:u32,s40:u32->rax' \
  --entry 0x291f940=cmdBlend='rcx:ptr,xmm1:f32,r8:u32,r9:u32,s28:u32,s30:u32,s38:u32,s40:u32->rax' \
  --entry 0x2920140=cmdMirror='rcx:ptr,rdx:u32,r8:u32->rax' \
  --entry 0x291f4a0=cmdAdvance='rcx:ptr,rdx:ptr,xmm2:f32,r9:u32->rax' \
  --entry 0x291fac0=cmdEmpty='rcx:ptr,rdx:u32,r8:u32->rax' \
  --entry 0x2920b00=cmdFinish='rcx:ptr->void' \
  --entry 0x2936380=rootRun='rcx:ptr,rdx:ptr,r8:u32->void' \
  --entry 0x2938e10=frameRun='rcx:ptr,rdx:ptr,r8:ptr,r9:ptr,s28:ptr,s30:ptr,s38:ptr,s40:ptr,s48:ptr,s50:ptr,s58:ptr,s60:ptr,s68:u32,s70:u32,s78:u32,s80:ptr,s88:u32->void' \
  --entry 0x28cb50e=frameLocal='rdi:ptr->void' --stop 0x28cb5f5 \
  --entry 0x293fc90=modifierBuild='rcx:u64,rdx:ptr,r8:u32,xmm3:f32,s28:f32->rax' \
  --entry 0x2940780=modifierApply='rcx:ptr,rdx:ptr->void' \
  --entry 0x2928670=modelMatrices='rcx:ptr,rdx:ptr,r8:ptr,r9:u32->void' \
  --global 0x9efcbe0=kCommandSizes --global 0x9efcdf0=kCompact --global 0x9efcc70=kMirrorMasks --global 0xc10e6a0='&g_cmdTimeScale' \
  --global 0x9efc190=kTranslationScale --global 0xa0199c0=kIdentityQuat \
  "${root_globals[@]}" \
  --call 0x3132ba0='g[0] = poseAlloc(g[1], g[2], g[8]);' \
  --call 0x3133720='g[0] = liftMemmove(g[1], g[2], g[8]);' --call 0x3133b60='g[0] = liftMemset(g[1], g[2], g[8]);' \
  --call 0x28c4450='poseSample(c, true);' --call 0x28c5b40='poseSample(c, false);' \
  --call 0x28b6680='g[0] = poseModifier(g[1]);' \
  --call 0x2933f30='poseUnported(0x2933f30);' --call 0x28fa6d0='poseUnported(0x28fa6d0);' \
  --call 0x2934420='poseUnported(0x2934420);' --call 0x2934870='poseUnported(0x2934870);' \
  --call 0x2935330='poseUnported(0x2935330);' --call 0x2935c20='poseUnported(0x2935c20);' \
  --call 0x2af35f0='g[0] = g[1];' --call 0x2af3660='' \
  --call 0x2af4490='g[0] = modifierScratch(g[1]);' \
  --call 0x28b5dc0='modifierAllocate(g[2], g[9]);' \
  --call 0x506fbf9='g[0] = liftMemmove(g[1], g[2], g[8]);' \
  --call 0x2929070='poseUnported(0x2929070);' \
  --call 0x292c210='poseUnported(0x292c210);' --call 0x292bff0='poseUnported(0x292bff0);' \
  --call 0x292c040='poseUnported(0x292c040);' --call 0x50672d0=';' \
  --call 0x30838d0='poseUnported(0x30838d0);' --call 0x2a6c730='poseUnported(0x2a6c730);' \
  --call 0x2938a90='poseUnported(0x2938a90);' --call 0x28f8f00='poseUnported(0x28f8f00);' \
  --call 0x3080580='poseSort(c);' \
  | sed 's/[[:blank:]]*$//' > port/pose/vm.inc
