#!/usr/bin/env bash
# SkinManagerBase::BuildJointMapAndUnMatchedTrees 365d4f0. Model handles and allocation are host boundaries.
set -euo pipefail
cd "$(dirname "$0")/../.."
data/venv/bin/python re/lift_msm2.py 0x365d4f0 skinMapBuild 'rcx:ptr,rdx:ptr->void' --follow \
  --entry 0x2b12a70=skinTreeApply='rcx:ptr,edx:u32,r8:ptr->void' \
  --entry 0x2b1aaa0=skinJointWorldApply='rcx:ptr,edx:u32,r8:ptr->void' \
  --entry 0x2b13db0=skinInitialCopy='rcx:ptr,rdx:ptr->al' \
  --entry 0x2b1a990=skinInitialBranch='rcx:ptr,rdx:ptr,r8:ptr->void' \
  --entry 0x2afcae0=skinJointLookup='rcx:ptr,edx:u32->eax' \
  --entry 0x311e5a0=skinLocalRotation='rcx:ptr,rdx:ptr->rax' \
  --call 0x2cf61a0='g[0] = skinInstance(g[1]);' \
  --call 0x2af3e10='g[0] = skinAllocate(g[1]);' \
  --call 0x3098620='g[0] = g[1];' \
  --call 0x2cf6400='(void)g[1];' \
  --global 0x83e2790=kMapAllocationLabel > port/pose/binding.inc
