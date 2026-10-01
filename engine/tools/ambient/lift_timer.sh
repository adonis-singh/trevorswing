#!/usr/bin/env bash
# Regenerates engine/src/ambient/lifted/{158bf0,158d20}.inc, translated by engine/tools/lift.py:
#   158bf0: the timers' static initialiser.
#   158d20: GTA's per-frame timer update: the nine timer records 0x2e97228..0x2e97328 (game timer 0x2e97268, time
#           step 0x2e97274) from the performance counter, under the pause flags 0x2e97414..0x2e97425.
# QueryPerformanceCounter (0x12c8a0) is cut to the TimerHost (tse/gta_timer.h) through
# engine/src/ambient/gta_timer.cpp.
# Usage: lift_timer.sh (regenerate) | lift_timer.sh check (what in the tree does not translate)
set -euo pipefail
cd "$(dirname "$0")/../../.."
args=(
  --call '12c8a0=g[0]=hostQpc();'
  # 0x1411bc0's virtual call runs only with [0x47669a2] set
  --open-sites
)
if [ "${1:-}" = check ]; then
  python3 engine/tools/lift.py 158d20 liftedTimerUpdate '->void' --follow --check "${args[@]}" | tail -1
  exit
fi
mkdir -p engine/src/ambient/lifted
python3 engine/tools/lift.py 158bf0 liftedTimerInit '->void' > engine/src/ambient/lifted/158bf0.inc
python3 engine/tools/lift.py 158d20 liftedTimerUpdate '->void' --follow "${args[@]}" > engine/src/ambient/lifted/158d20.inc
wc -l engine/src/ambient/lifted/158bf0.inc engine/src/ambient/lifted/158d20.inc
