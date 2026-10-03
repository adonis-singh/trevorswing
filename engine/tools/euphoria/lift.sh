#!/usr/bin/env bash
# Regenerates engine/src/euphoria/2116fd0.inc: the Euphoria step 0x2116fd0 with every behaviour tick (vf5 of the
# behaviour vtables, gta-re/nm_tables.py behaviours, at the scheduler's call 0x217f5ec), the pre-step 0x2116e00, the
# message post 0x2112c50 and the activation 0x2114060, along the instructions their held-call traces saw execute
# (tse_nm_replay --trace, unioned into data/recordings/gta/nm_*/trace.txt) and those of the simulator's traces
# (rag_*, and sim_step: the simulator steps of the NM lives; they call the Euphoria exports): the behaviours' feedback reaches GTA's NM tasks, whose other paths lead
# into most of the game. Native locks and job enqueue141f70 require TrafficServiceScope; the
# actual service owns scheduling/lifetime and the existing141e20 worker remains exported.
# Static-init wake241a703 uses the native import service; replay-only inline/no-wait answers
# are defined in tests. braceForImpact's qsort compares with2190230. Euphoria exports remain
# in nm_exports.txt; shared functions are one copy, including the simulator's RAGE exports.
# the RAGE functions Euphoria calls are its copies (rage_externs.txt, --extern). timeGetTime (the inst's NM seed
# +0xd8 on its first activation) uses the required native import service; strcmp is the C library's (ucrt's returns -1, 0
# or 1); the other imports the activation reaches (worker thread start 0x138500, the name compares) trap. The entries
# run on the caller's stack (--rsp-arg): the step copies stack bytes it never wrote into the heap.
set -eu
cd "$(dirname "$0")/../../.."
R=data/recordings/gta
executed=()
for t in $R/nm_{activate,prestep,step,post}/trace.txt $R/rag_step/trace.txt $R/rag_step/trace_0715.txt \
  $R/rag_step_{1..4}/trace.txt $R/rag_drop_{0..7}/trace.txt $R/rag_switch/trace.txt $R/rag_switch/trace_build.txt \
  $R/sim_step/trace.txt; do
  executed+=(--executed "$t")
done
TICKS=$(python3 gta-re/nm_tables.py behaviours | awk '$3 != 0 {print $6}' | paste -sd,)
# the other virtual calls and tail jumps the original makes on the held calls (tse_nm_replay --trace, one .icalls per
# capture in traces/, engine/tools/traffic/icall_sites.py); any other target aborts (--open-sites). lift.py resolves
# the fake return 0x54dbda4 and the jump table 0x216abc9 itself.
sites=()
while read -r flag site; do
  case $site in 54dbda4=* | 216abc9=* | 217f5ec=* | 241a703=*) ;; *) sites+=("$flag" "$site") ;; esac
done < <(python3 engine/tools/traffic/icall_sites.py <(sort -u engine/tools/euphoria/traces/*.icalls))
shared=()
while read -r f; do shared+=(--export "$f"); done < engine/tools/euphoria/nm_exports.txt
while read -r f; do shared+=(--extern "$f"); done < engine/tools/euphoria/rage_externs.txt
names=()
for n in 27d513e 27e839c 27ee747; do names+=(--global "$n=reinterpret_cast<const char*>(G(0x$n))"); done
traps=()
for slot in 5121654 51216ac 5121784 5121c34 512157c 5121324 5121334 512171c 51216fc 512148c 51214b4 512279c 5121674 5122804 51227f4 51223d4; do
  traps+=(--icall "$slot=__builtin_trap();")
done
python3 engine/tools/lift.py 2116fd0 liftedNmStep 'rcx:ptr,xmm1:f32->void' --follow --open-sites --gs gTeb \
  --entry '2116e00=liftedNmPreStep=rcx:ptr,xmm1:f32->void' --entry '2112c50=liftedNmPost=rcx:ptr,rdx:ptr,r8:ptr->void' \
  --entry '2114060=liftedNmActivate=rcx:ptr,rdx:ptr,r8:ptr,r9:ptr->rax' --vtables-global \
  "${executed[@]}" "${shared[@]}" --rsp-arg --site "217f5ec=@$TICKS" "${sites[@]}" --qsort 2190230 \
  --call '141f70=tse::traffic::CallTrafficService(c,G(0x141f70),{entry_rsp});' --export 141e20 \
  --site '241a703=tse::traffic::CallTrafficService(c,G(0x5081008),g[4],true);' \
  --call '241a7bc=tse::traffic::CallTrafficService(c,G(0x241a7bc),{entry_rsp});' \
  --call '1388f0=tse::traffic::CallTrafficService(c,G(0x1388f0),{entry_rsp});' \
  --call '138920=tse::traffic::CallTrafficService(c,G(0x138920),{entry_rsp});' \
  --call '138150=tse::traffic::CallTrafficService(c,G(0x138150),{entry_rsp});' \
  --call '1381b0=tse::traffic::CallTrafficService(c,G(0x1381b0),{entry_rsp});' \
  --icall '5121374=tse::traffic::CallTrafficService(c,G(0x5121374),{entry_rsp},true);' \
  --icall '51215ac=tse::traffic::CallTrafficService(c,G(0x51215ac),{entry_rsp},true);' --icall '5121f0c=tse::traffic::CallTrafficService(c,G(0x5121f0c),{entry_rsp},true);' \
  --icall '512285c=int r = std::strcmp((const char*)g[1], (const char*)g[2]); g[0] = (uint32_t)((r > 0) - (r < 0));' \
  "${names[@]}" "${traps[@]}" \
  > engine/src/euphoria/2116fd0.inc
