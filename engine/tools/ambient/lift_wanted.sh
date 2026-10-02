#!/usr/bin/env bash
# Regenerates engine/src/ambient/lifted/12c8eb0.inc, translated by engine/tools/lift.py: CWanted::Update 0x12c8eb0
# (docs/re-gta/wanted.md) and the entries natives and events call (level from points 0x12c89f0, the cop's report
# 0x12cb8e0, raise 0x12be1b0, set 0x12cca70, crime report 0x12cc6b0) with their callees, along the instructions the held-call traces saw execute
# (tse_wanted_step_replay --trace, data/recordings/gta/wanted_*), with the virtual calls those traces saw (their
# .icalls, engine/tools/traffic/icall_sites.py). One thread: Enter/LeaveCriticalSection are no-ops.
# The one vsprintf on these paths is the scanner's POLICE_SCANNER_IN_DIRECTION_%s (0x9983b2; va_list at [rsp+0x28]).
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
REGS='rcx:u64,rdx:u64,r8:u64,r9:u64->void'
python3 engine/tools/lift.py 12c8eb0 liftedWantedUpdate "$REGS" --follow --open-sites --gs gTeb --rsp-arg --vtables-global \
  --entry "12c89f0=liftedWantedLevelFromPoints=$REGS" --entry "12cb8e0=liftedWantedSpotted=$REGS" \
  --entry "12be1b0=liftedWantedRaiseLevel=$REGS" --entry "12cca70=liftedWantedSetLevel=$REGS" \
  --entry "12cc6b0=liftedWantedReportCrime=$REGS" "${executed[@]}" "${sites[@]}" \
  --icall '5121374=(void)0;' --icall '51215ac=(void)0;' \
  --icall '512244c=g[0]=static_cast<uint64_t>(std::snprintf(reinterpret_cast<char*>(g[2]),g[8],reinterpret_cast<const char*>(g[9]),reinterpret_cast<const char*>(rd<uint64_t>(rd<uint64_t>(g[4]+0x28)))));' \
  > engine/src/ambient/lifted/12c8eb0.inc
wc -l engine/src/ambient/lifted/12c8eb0.inc
