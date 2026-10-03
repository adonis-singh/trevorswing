#!/usr/bin/env bash
# Extract the runtime boundary already present in boot.inc; retain the solver/level service ownership.
set -euo pipefail
cd "$(dirname "$0")/../../.."
python3 engine/tools/lift.py 1080dd0 liftedSimulatorUpdate 'rcx:ptr,xmm1:f32,r8:u32->void' \
  --rsp-arg --follow --open-sites \
  --call '1080ae0=updateHost->step(g[4]-8,g[1],simd::cvtss_f32(x[1]),static_cast<uint32_t>(g[8]));' \
  --call '1ec8f30=updateHost->flushLevel(g[4]-8,g[1]);' \
  --call '107d630=updateHost->postStepPass(g[4]-8,g[1]);' \
  --site '1080f0e=wr<uint64_t>(g[4]-8,G(0x1080f14)); updateHost->completed(g[4]-8,g[1],rd<uint64_t>(g[7]+0x8b0));' \
  > engine/src/physics/simulator/update.inc
python3 engine/tools/lift.py 1049a80 liftedSimulationSlice 'xmm0:f32,rdx:u32->void' \
  --rsp-arg --follow --open-sites \
  --site '1049ad1=wr<uint64_t>(g[4]-8,G(0x1049ad4)); sliceHost->update(g[4]-8,rd<uint64_t>(g[0]+8),g[1],simd::cvtss_f32(x[1]),static_cast<uint8_t>(g[8]));' \
  --call '104acd0=sliceHost->afterUpdate(g[4]-8);' \
  --call '1003f60=sliceHost->fragments(g[4]-8,g[1],simd::cvtss_f32(x[1]));' \
  --call '1079b90=sliceHost->finishSimulator(g[4]-8,g[1],simd::cvtss_f32(x[1]));' \
  --call '13bf4f0=sliceHost->optionalPass(g[4]);' \
  > engine/src/physics/simulator/slice.inc
python3 engine/tools/lift.py 1828060 liftedComplete '->void' --follow --open-sites --rsp-arg \
  --call '1828490=completionHost->processGroup(g[4]-8,g[1],g[2],static_cast<uint32_t>(g[8]),g[9]);' \
  --call '1053e30=completionHost->submit(g[4]-8,g[1],g[2]);' \
  --call 'e8710=completionHost->release(g[4]-8,g[1]);' \
  > engine/src/physics/simulator/completion.inc
python3 engine/tools/lift.py 1049720 liftedPhysicsFrame '->void' --follow --open-sites --rsp-arg --gs frameTeb \
  --call '7c70e0=g[0]=frameHost->call(g[4]-8,G(0x7c70e0));' \
  --call '4b9000=g[0]=frameHost->call(g[4]-8,G(0x4b9000),g[1]);' \
  --call 'fed690=g[0]=frameHost->call(g[4]-8,G(0xfed690),g[1],g[2]);' \
  --call '140e660=g[0]=frameHost->call(g[4]-8,G(0x140e660),g[1],g[2]);' \
  --call '275c00=g[0]=frameHost->call(g[4]-8,G(0x275c00),g[1]);' \
  --call '1003730=g[0]=frameHost->call(g[4]-8,G(0x1003730),g[1],g[2],g[8]);' \
  --call '1ef6480=g[0]=frameHost->call(g[4]-8,G(0x1ef6480),g[1]);' \
  --call '1047ef0=g[0]=frameHost->call(g[4]-8,G(0x1047ef0),0,g[2],0,bits(x[0]));' \
  --call '1049a80=g[0]=frameHost->call(g[4]-8,G(0x1049a80),0,g[2],0,bits(x[0]));' \
  --call '1049b30=g[0]=frameHost->call(g[4]-8,G(0x1049b30),g[1],0,0,0,bits(x[1]));' \
  --call '140e5d0=g[0]=frameHost->call(g[4]-8,G(0x140e5d0),g[1],0,g[8],0,bits(x[1]));' \
  --call '1c57930=g[0]=frameHost->call(g[4]-8,G(0x1c57930),g[1]);' \
  --call '1003fd0=g[0]=frameHost->call(g[4]-8,G(0x1003fd0),g[1],0,g[8],0,bits(x[1]));' \
  --call '14070c0=g[0]=frameHost->call(g[4]-8,G(0x14070c0),g[1],g[2],0,0,0,bits(x[2]));' \
  --call '787720=g[0]=frameHost->call(g[4]-8,G(0x787720),g[1]);' \
  --call '14075c0=g[0]=frameHost->call(g[4]-8,G(0x14075c0),g[1],g[2]);' \
  --call '140e760=g[0]=frameHost->call(g[4],G(0x140e760),g[1],g[2]);' \
  --call '241a5bc=g[0]=frameHost->call(g[4]-8,G(0x241a5bc),g[1]);' \
  --call '507630=g[0]=frameHost->call(g[4]-8,G(0x507630),g[1]);' \
  --call '241a7cc=g[0]=frameHost->call(g[4]-8,G(0x241a7cc),g[1]);' \
  --call '241a624=g[0]=frameHost->call(g[4]-8,G(0x241a624),g[1]);' \
  > engine/src/physics/simulator/frame.inc
