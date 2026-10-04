#!/usr/bin/env bash
# Regenerates port/cloth/hcl.inc: MSM2's Havok Cloth runtime and Insomniac's per-frame cloth glue (the functions
# msm2::hcl exposes) lifted by re/lift_msm2.py over the executed RVAs of data/cloth/traces (run.sh trace, extend).
# The Havok heap, hkMemoryAllocator calls, the task queue and the system clock are the host's (port/cloth/hcl.cpp);
# so are the glue's active-record lists (one record, index 0), scratch scope and allocator, and the model instance
# lookup, the job queue (0x2bdbae0 one thread; the step 0x2bdbb00 is hclWorld::step and its tasks, clothStep), and
# the record pool's handle map (system +0x1ea88; one record: 0x308f4a0 insert keeps its index in the map's first
# words, 0x308f780 finds it), the setup's allocations (0x2af3e10, 0x2bdbfc0 an hkArray<hkMatrix4> and its capacity)
# and the root container's object of a type (0x478c970, 0x4c525e0: the hclClothContainer, no hkxScene). Every indirect call site gets the targets the
# traces saw (sites.py).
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
  --entry 0x454e660=clothWorldStep='rcx:ptr,rdx:ptr,r8d:u32,xmm3:f32,s28:ptr->void' \
  --entry 0x4781730=clothRemoveReference='rcx:ptr->void' \
  --entry 0x46202b0=clothPreTaskProcess='rcx:ptr->void' \
  --entry 0x46200a0=clothPostTaskProcess='rcx:ptr->void' \
  --entry 0x461fbe0=clothBranchTaskProcess='rcx:ptr->void' \
  --entry 0x2bdc220=clothSetup='rcx:ptr,edx:u32->void' \
  --entry 0x2bdec70=clothFrame='rcx:ptr->void' \
  --entry 0x2be0880=clothFinishFrame='rcx:ptr->void' \
  --entry 0x2be1920=clothPostStep='rcx:ptr->void' \
  --entry 0x2bdf700=clothWorldGravity='rcx:ptr,rdx:ptr->void' \
  --entry 0x2bdf800=clothRemoveRecord='rcx:ptr,edx:u32->void' \
  --entry 0x454c1c0=clothWorldDtor='rcx:ptr->void' \
  --entry 0x4798040=clothTaskGraphCtor='rcx:ptr->rax' \
  --entry 0x4798b60=clothTaskGraphReset='rcx:ptr->void' \
  --entry 0x47980b0=clothTaskGraphDtor='rcx:ptr->void' \
  --call 0x312af80='g[0] = msm2::bitmap::Allocate(reinterpret_cast<void*>(g[1]));' \
  --call 0x312b8b0='msm2::bitmap::UpdateSummary(reinterpret_cast<void*>(g[1]), int32_t(g[2]));' \
  --call 0x312b110='g[0] = msm2::bitmap::Set(reinterpret_cast<void*>(g[1]), int32_t(g[2]));' \
  --call 0x312b540='msm2::bitmap::Clear(reinterpret_cast<void*>(g[1]), int32_t(g[2]));' \
  --call 0x312b810='msm2::bitmap::Reset(reinterpret_cast<void*>(g[1]));' \
  --call 0x312b1a0='g[0] = msm2::bitmap::List(reinterpret_cast<uint16_t*>(g[1]), reinterpret_cast<void*>(g[2]));' \
  --call 0x308fcf0='g[0] = 1;' \
  --call 0x308fab0='wr<uint32_t>(g[2], 0); wr<uint32_t>(g[8], 0); g[0] = 1;' \
  --call 0x2af35f0='g[0] = g[1];' --call 0x2af3660='' \
  --call 0x2af4490='g[0] = clothScratch(g[1]);' \
  --call 0x2cf61a0='g[0] = clothModelInstance;' \
  --call 0x308f780='g[0] = rd<uint32_t>(g[1]); if (g[0]) wr<uint32_t>(g[8], rd<uint32_t>(g[1] + 4));' \
  --call 0x308f130='wr<uint32_t>(g[1], 0);' \
  --call 0x308f4a0='wr<uint32_t>(g[1], 1); wr<uint32_t>(g[1] + 4, uint32_t(g[8]));' \
  --call 0x2bdbae0='g[0] = 1;' --call 0x2bdbb00='clothStep(g[2], lane0(x[2]), g[9]);' \
  --call 0x2bdbd70='/* tasks completed synchronously by clothStep */' \
  --call 0x478c970='g[0] = g[1];' --call 0x4c525e0='g[0] = g[2] == G(0xaa6d530) ? clothContainer : 0;' \
  --call 0x2af3e10='g[0] = clothAlloc(g[1]);' \
  --call 0x2af3ee0='clothFree(g[1]);' \
  --call 0x2bdbfc0='g[0] = clothAlloc(uint32_t(g[2]) * 64); wr<uint32_t>(rd<uint64_t>(g[4] + 0x20), uint32_t(g[2]));' \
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

# Keep the owned program data in step with every translated RIP operand and vtable.
data/venv/bin/python re/cloth/program.py > port/cloth/program.inc
