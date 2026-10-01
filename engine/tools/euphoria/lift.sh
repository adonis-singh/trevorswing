#!/usr/bin/env bash
# Regenerates engine/src/euphoria/2116fd0.inc: the Euphoria step 0x2116fd0 with every behaviour tick (vf5 of the
# behaviour vtables, gta-re/nm_tables.py behaviours, at the scheduler's call 0x217f5ec), the pre-step 0x2116e00, the
# message post 0x2112c50 and the incoming transforms 0x2112cc0. Cut like the simulator step
# (engine/src/physics/simulator): the locks as no-ops (one thread), the thread-sync and thread-static paths as traps;
# braceForImpact's qsort compares with 0x2190230.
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
python3 engine/tools/lift.py 2116fd0 liftedNmStep 'rcx:ptr,xmm1:f32->void' --follow --open-sites --gs gTeb \
  --entry '2116e00=liftedNmPreStep=rcx:ptr,xmm1:f32->void' --entry '2112c50=liftedNmPost=rcx:ptr,rdx:ptr,r8:ptr->void' \
  --entry '2112cc0=liftedNmIncoming=rcx:ptr,rdx:ptr->void' --vtables-global \
  --stack 0x10000 --site "217f5ec=@$TICKS" "${sites[@]}" --qsort 2190230 \
  --call '141e70=__builtin_trap();' --call '142280=__builtin_trap();' --call '142360=__builtin_trap();' \
  --call '241a5bc=__builtin_trap();' --call '241a624=__builtin_trap();' --call '241a7bc=__builtin_trap();' \
  --call '1388f0=(void)0;' --call '138920=(void)0;' --call '138150=(void)0;' --call '1381b0=(void)0;' \
  > engine/src/euphoria/2116fd0.inc
