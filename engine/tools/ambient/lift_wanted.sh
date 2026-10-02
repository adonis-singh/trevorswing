#!/usr/bin/env bash
# Regenerates engine/src/ambient/lifted/12c8eb0.inc, translated by engine/tools/lift.py: CWanted::Update 0x12c8eb0
# (docs/re-gta/wanted.md) with its callees, along the instructions the held-call traces saw execute
# (tse_wanted_step_replay --trace, data/recordings/gta/wanted_*), with the virtual calls those traces saw (their
# .icalls, engine/tools/traffic/icall_sites.py).
set -euo pipefail
cd "$(dirname "$0")/../../.."
executed=()
icalls=()
for t in data/recordings/gta/wanted_*/trace.txt; do
  executed+=(--executed "$t")
  icalls+=("$t.icalls")
done
sites=()
while read -r flag site; do sites+=("$flag" "$site"); done < <(python3 engine/tools/traffic/icall_sites.py <(sort -u "${icalls[@]}"))
mkdir -p engine/src/ambient/lifted
python3 engine/tools/lift.py 12c8eb0 liftedWantedUpdate 'rcx:ptr,rdx:ptr,r8:ptr,r9:u32->void' --follow --open-sites \
  --gs gTeb --rsp-arg "${executed[@]}" "${sites[@]}" > engine/src/ambient/lifted/12c8eb0.inc
wc -l engine/src/ambient/lifted/12c8eb0.inc
