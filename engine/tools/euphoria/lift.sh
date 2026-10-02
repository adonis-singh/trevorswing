#!/usr/bin/env bash
# Regenerates engine/src/euphoria/2116fd0.inc: the Euphoria step 0x2116fd0 with every behaviour tick (vf5 of the
# behaviour vtables, gta-re/nm_tables.py behaviours, at the scheduler's call 0x217f5ec), the pre-step 0x2116e00, the
# message post 0x2112c50 and the activation 0x2114060. Cut like the simulator step (engine/src/physics/simulator):
# the locks as no-ops (one thread), the thread-sync and thread-static paths as traps; braceForImpact's qsort compares
# with 0x2190230. Functions shared with the simulator step's translation (engine/src/physics/simulator) are one copy:
# the Euphoria functions it calls are exported here (nm_exports.txt; their sites from its traces rag_*.icalls), the
# RAGE functions Euphoria calls are its copies (rage_externs.txt, --extern). timeGetTime (the inst's NM seed +0xd8 on
# its first activation) is the program's liftTimeGetTime; strcmp is the C library's (ucrt's returns -1, 0 or 1); the
# other imports the activation reaches (worker thread start 0x138500, the name compares) trap. The entries run on the
# caller's stack (--rsp-arg): the step copies stack bytes it never wrote into the heap.
set -eu
cd "$(dirname "$0")/../../.."
TICKS=$(python3 gta-re/nm_tables.py behaviours | awk '$3 != 0 {print $6}' | paste -sd,)
# the other virtual calls and tail jumps the original makes on the held calls (tse_nm_replay --trace, one .icalls per
# capture in traces/, engine/tools/traffic/icall_sites.py); any other target aborts (--open-sites). lift.py resolves
# the fake return 0x54dbda4 and the jump table 0x216abc9 itself.
sites=()
while read -r flag site; do
  case $site in 54dbda4=* | 216abc9=* | 217f5ec=*) ;; *) sites+=("$flag" "$site") ;; esac
done < <(python3 engine/tools/traffic/icall_sites.py <(sort -u engine/tools/euphoria/traces/*.icalls))
shared=()
while read -r f; do shared+=(--export "$f"); done < engine/tools/euphoria/nm_exports.txt
while read -r f; do shared+=(--extern "$f"); done < engine/tools/euphoria/rage_externs.txt
traps=()
for slot in 5121654 5121784 5121c34 512157c 5121324 5121334 512171c 51216fc 512148c 51214b4 512279c 5121674 5122804 51227f4 51223d4; do
  traps+=(--icall "$slot=__builtin_trap();")
done
python3 engine/tools/lift.py 2116fd0 liftedNmStep 'rcx:ptr,xmm1:f32->void' --follow --open-sites --gs gTeb \
  --entry '2116e00=liftedNmPreStep=rcx:ptr,xmm1:f32->void' --entry '2112c50=liftedNmPost=rcx:ptr,rdx:ptr,r8:ptr->void' \
  --entry '2114060=liftedNmActivate=rcx:ptr,rdx:ptr,r8:ptr,r9:ptr->rax' --vtables-global \
  "${shared[@]}" --rsp-arg --site "217f5ec=@$TICKS" "${sites[@]}" --qsort 2190230 \
  --call '141e70=__builtin_trap();' --call '142280=__builtin_trap();' --call '142360=__builtin_trap();' \
  --call '241a5bc=__builtin_trap();' --call '241a624=__builtin_trap();' --call '241a7bc=__builtin_trap();' \
  --call '1388f0=(void)0;' --call '138920=(void)0;' --call '138150=(void)0;' --call '1381b0=(void)0;' \
  --icall '5121374=(void)0;' --icall '51215ac=(void)0;' --icall '5121f0c=g[0] = liftTimeGetTime();' \
  --icall '512285c=int r = std::strcmp((const char*)g[1], (const char*)g[2]); g[0] = (uint32_t)((r > 0) - (r < 0));' \
  "${traps[@]}" \
  > engine/src/euphoria/2116fd0.inc
