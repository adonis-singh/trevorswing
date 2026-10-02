#!/usr/bin/env bash
# Regenerates port/cloth/hcl.inc: MSM2's Havok Cloth runtime and Insomniac's transform fill (the functions msm2::hcl
# exposes) lifted by re/lift_msm2.py over the executed RVAs of data/cloth/traces (run.sh trace).
# The Havok heap, hkMemoryAllocator calls, the task queue and the system clock are the host's (port/cloth/hcl.cpp);
# every indirect call site gets the targets the traces saw (sites.py).
set -euo pipefail
cd "$(dirname "$0")/../.."
TR=data/cloth/traces
EXEC=()
for f in $TR/*.txt; do EXEC+=(--executed "$f"); done
# register jumps are switch tables lift.py decodes; HOST: the call went to host code
SITES=()
while read -r a rest; do
  SITES+=(--site "${a}=@${rest##* }")
done < <(data/venv/bin/python re/cloth/sites.py $TR/*.edges | rg -v "jmp (rcx|rdx|rax|r[0-9]+):|HOST|0x47834dc|0x4783ee3")
data/venv/bin/python re/lift_msm2.py 0x461f0a0 clothTaskProcess 'rcx:ptr->void' --follow --stack 0x10000 --gs liftTeb --rdata-global \
  --entry 0x454bf50=clothWorldCtor='rcx:ptr,rdx:ptr->rax' \
  --entry 0x45520f0=clothSetupDefaults='rcx:ptr->rax' \
  --entry 0x4552570=clothCreateInstance='rcx:ptr,rdx:ptr->rax' \
  --entry 0x4555000=clothBindTransformSet='rcx:ptr,edx:u32,r8:ptr->void' \
  --entry 0x454b1d0=clothInstantiate='rcx:ptr->void' \
  --entry 0x454d750=clothAddInstance='rcx:ptr,rdx:ptr->void' \
  --entry 0x4554670=clothSetActive='rcx:ptr,edx:u32->void' \
  --entry 0x454ca20=clothStepMemory='rcx:ptr,edx:u32,r8:ptr,r9:ptr,s28:ptr->void' \
  --entry 0x454e660=clothWorldStep='rcx:ptr,rdx:ptr,r8d:u32,xmm3:f32,s28:ptr->void' \
  --entry 0x4781730=clothRemoveReference='rcx:ptr->void' \
  --entry 0x46202b0=clothPreTaskProcess='rcx:ptr->void' \
  --entry 0x46200a0=clothPostTaskProcess='rcx:ptr->void' \
  --entry 0x461fbe0=clothBranchTaskProcess='rcx:ptr->void' \
  --entry 0x2be2560=clothFillTransforms='rcx:ptr,rdx:ptr,r8:ptr->void' \
  --call 0x4783ce0='g[0] = clothAlloc(g[1]);' \
  --call 0x4783d80='clothFree(g[1]);' \
  --call 0x4798570='g[0] = clothAddTask(g[2], g[8]);' \
  --call 0x47c5140='g[0] = 0;' --call 0x47c5150='g[0] = 10000000;' \
  --call 0x4790020='g[0] = liftMemmove(g[1], g[2], g[8]);' \
  --icall 0x529a6c8='' --icall 0x529a6c0='' --icall 0x529a6a0='' --icall 0x529a6b8='g[0] = 1;' \
  --site 0x478485d='g[0] = clothHeapAlloc(g[2], g[8]);' --site 0x478488f='g[0] = clothHeapAlloc(g[2], g[8]);' --site 0x4552d31='g[0] = clothHeapAlloc(g[2], g[8]);' \
  --site 0x4552c31='g[0] = clothHeapAlloc(g[2], g[8]);' --site 0x45595a1='g[0] = clothHeapAlloc(g[2], g[8]);' \
  --site 0x478349a='g[0] = clothHeapAlloc(g[2], g[8]);' --site 0x478247f='g[0] = clothHeapAlloc(g[2], g[8]);' \
  --site 0x4782540='clothHeapFree(g[2]);' --site 0x478488a='clothHeapFree(g[2]);' --site 0x4552d78='clothHeapFree(g[2]);' --site 0x47834dc='clothHeapFree(g[2]);' --site 0x4783ee3='clothHeapFree(g[2]);' \
  "${SITES[@]}" "${EXEC[@]}" > port/cloth/hcl.inc
