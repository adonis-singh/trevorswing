#!/usr/bin/env bash
# Regenerates engine/src/ambient/lifted/{12cf417,12d1690}.inc, translated by engine/tools/lift.py:
#   12cf417: the wind part of the weather init 0x12cf3f0 (mode 1, r14 = weather): constructs the wind field
#            [0x3d73c30] (0x1c5e8c0), points the weather's +0x1b60 slots at its disturbance groups and sizes them.
#   12d1690: the wind update the weather update tail-calls: the weather's wind into the field, and its update
#            0x1c5ec80.
# The allocator and the world queries are cut to the WindHost (tse/wind.h) through engine/src/ambient/wind.cpp.
# Usage: lift_wind.sh (regenerate) | lift_wind.sh check (what in the trees does not translate)
set -euo pipefail
cd "$(dirname "$0")/../../.."
common=(
  --call '16b0=g[0]=hostAlloc(g[1],g[2]);'
)
# the vtables the field, its groups and the disturbance records carry: the game's addresses
for vt in 24835e0 2709a80 2709ac0 2709b00 2709b40 2709b80 2709bc0 2709c00; do
  common+=(--global "$vt=reinterpret_cast<const uint64_t*>(G(0x$vt))")
done
init=(
  # each group's reserve (vf 8): +8, +0x30, +0x58, +0x80, +0xa8, +0xd0
  --site '12cf48d=@1c60d80' --site '12cf4aa=@1c61a30' --site '12cf4c7=@1c61010'
  --site '12cf4e4=@1c61300' --site '12cf501=@1c61470' --site '12cf51e=@1c61ae0'
)
update=(
  # water height at a position into *rdx (0 no water, 1 ocean, 2 river); the river flow there
  --call 'b0c0c0=g[0]=hostWaterHeight(g[1],g[2]);'
  --call '3340d0=hostRiverFlow(g[1],g[2]);'
  # the player entity's velocity (entity vf 0x388), a pointer to the vector
  --site '12d18e5=g[0]=hostEntityVelocity(g[1]);'
  # the disturbance group's add (vf 0x20) of the field's six groups
  --site '12d1958=@1c60e30,1c61120,1c61590,1c61b90'
  # the gust group's (vtable 0x2709c00) count and add on itself
  --site '1c5fa8b=@1c61c30'
  --site '1c5fce6=@1c61b90'
  # thread-static init (the fake TEB reads as initialised)
  --call '241a7bc=__builtin_trap();'
  --gs gTeb
)
lift() { python3 engine/tools/lift.py "$@" "${common[@]}"; }
if [ "${1:-}" = check ]; then
  lift 12cf417 liftedWindInit 'r14:ptr->void' --follow --check "${init[@]}" | tail -1
  lift 12d1690 liftedWindUpdate 'rcx:ptr,xmm1:f32->void' --follow --check "${update[@]}" | tail -1
  exit
fi
mkdir -p engine/src/ambient/lifted
lift 12cf417 liftedWindInit 'r14:ptr->void' --follow "${init[@]}" > engine/src/ambient/lifted/12cf417.inc
lift 12d1690 liftedWindUpdate 'rcx:ptr,xmm1:f32->void' --follow "${update[@]}" > engine/src/ambient/lifted/12d1690.inc
wc -l engine/src/ambient/lifted/12cf417.inc engine/src/ambient/lifted/12d1690.inc
