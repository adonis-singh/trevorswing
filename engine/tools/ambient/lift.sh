#!/usr/bin/env bash
# Regenerates engine/src/ambient/lifted/*.inc: GTA's ambient audio zone code, translated by engine/tools/lift.py.
# The statements call the AmbientHost (tse/ambient_audio.h) through the functions in engine/src/ambient/
# ambient_audio.cpp; globals go through that file's G().
# Usage: lift.sh (regenerate all) | lift.sh check RVA SIG (what in RVA's tree does not translate)
set -euo pipefail
cd "$(dirname "$0")/../../.."
mkdir -p engine/src/ambient/lifted
host=(
  # metadata objects, game variables, categories
  --call 'a97770=g[0]=hostObject(g[2],g[8]);'
  --call 'a9a080=g[0]=hostVariable(g[2]);'
  --call 'a821c0=g[0]=hostCategory(g[2]);'
  # sounds: create on the ambient entity (rcx), prepare, built-in parameter / variable of a sound
  --call '20e8370=hostCreateSound(g[2],g[8],g[9]);'
  --call '1fab840=hostPrepare(g[1]);'
  --call '1fac280=g[0]=hostSoundParameter(g[1],g[2]);'
  --call '1faa530=g[0]=hostSoundVariable(g[1],g[2],g[8]);'
  # dynamic wave slots 0x3f5fbf0
  --call '9958a0=g[0]=hostSlotsFree();'
  --call '975b20=g[0]=hostSlotAllocate(lane0(x[3]));'
  --call '975f00=g[0]=hostSlot(g[2]);'
  --call '975ec0=hostSlotReference(g[2]);'
  --call '975f20=hostSlotRelease(g[2]);'
  # dynamic banks, environment groups, audio scenes (dat15 object 0x3fa0028, start 0x1dcca20 into the registry slot
  # 0x49e6280, stop), the positioned zone list 0x3f72040
  --call '98ff00=g[0]=hostBankLoaded(g[1]);'
  --call '98eba0=hostBankRelease(g[1]);'
  --call '1da2f30=g[0]=hostEnvironmentGroup();'
  --call 'a917e0=(void)0;' --call '93f540=(void)0;'
  --call '1dd1bc0=hostEnvironmentGroupInterior(g[1],g[2],g[8]);'
  --site '1e0a621=g[0]=hostSceneObject(g[2]);'
  --call '1dcca20=g[0]=hostSceneStart(g[2],g[8]);'
  --call '1dc6140=hostSceneStop(g[1]);'
  --call 'a20c10=hostZoneListAdd(g[2],g[8]);'
  --call 'a20cb0=hostZoneListRemove(g[2]);'
  # height map maximum at (x, y)
  --call 'c86240=x[0]=_mm_set_ss(hostGroundHeight(lane0(x[0]),lane0(x[1])));'
  # heap
  --call '18b0=g[0]=hostAlloc(g[1],g[2]);' --call '18a0=g[0]=hostAlloc(g[1],16);' --call '18d0=hostFree(g[1]);'
  # stack probe, thread-static init (the fake TEB reads as initialised), replay playback, critical sections
  --call '241aa30=(void)0;' --call '241a7bc=__builtin_trap();' --call '2e4290=__builtin_trap();'
  --call '1388f0=(void)0;' --call '138920=(void)0;'
  --gs gTeb
  # shore line type (vf 0x30) and point-over-water test (vf 0x28) of the four shore line classes
  --site '1e0b46b=@1bb0,31ce0,2160,31cf0' --site '1e36c22=@1bb0,31ce0,2160,31cf0'
  --site '1e0b4a7=@1e11040,1bb0,1e122d0,1e0fd00' --site '1e0b4d5=@1e11040,1bb0,1e122d0,1e0fd00'
  # shore line tree query callback
  --site 'ccd25c=@1e36c00'
  # requested settings setters and StopAndForget tail-call the replay recorder [0x289dc90]
  --site 'a9c2be=(void)0;' --site 'a9c5a6=(void)0;' --site 'a9c7c4=(void)0;' --site 'a9c38f=(void)0;'
)
lift() { python3 engine/tools/lift.py "$@" --follow "${host[@]}"; }
if [ "${1:-}" = check ]; then lift "$2" x "$3" --check | tail -40; exit; fi
lift 1df8970 liftedZoneUpdate 'rcx:ptr,rdx:u32,r8:ptr,r9:u32,s28:f32,s30:u64->void' \
  > engine/src/ambient/lifted/1df8970.inc
wc -l engine/src/ambient/lifted/*.inc
