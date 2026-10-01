#!/usr/bin/env bash
# Regenerates engine/src/euphoria/2116fd0.inc, the Euphoria step 0x2116fd0 with every behaviour tick (vf5 of the
# behaviour vtables, gta-re/nm_tables.py behaviours, at the scheduler's call 0x217f5ec). Cut like the simulator step
# (engine/src/physics/simulator): the locks as no-ops (one thread), the thread-sync and thread-static paths as traps;
# braceForImpact's qsort compares with 0x2190230.
set -eu
cd "$(dirname "$0")/../../.."
TICKS=$(python3 gta-re/nm_tables.py behaviours | awk '$3 != 0 {print $6}' | paste -sd,)
# the other virtual calls and tail jumps the original makes on data/recordings/gta/nm_step (tse_nm_step_replay --trace,
# engine/tools/traffic/icall_sites.py); any other target aborts (--open-sites)
sites=(
  --site 21190b3=@2119860,211b6e0 --site 212765e=@21190a0 --site 21284a2=@211cd10 --site 2171f47=@214920
  --site 217b9ba=@221d690 --site 217be4a=@221d690 --site 217f5ce=@218be70 --site 220c183=@218be70
  --site 2187336=@217bd50 --site 218734a=@217bd50 --site 218735e=@217b8c0 --site 218738b=@217bd50
  --site 218821d=@217be30 --site 2188232=@217be30 --site 2188247=@217b9a0 --site 218826f=@217be30
  --site 21897da=@217bd50 --site 21897ee=@217b8c0 --site 218981b=@217bd50
  --site 218a74e=@217bd50 --site 218a762=@217bd50 --site 218a776=@217bd50 --site 218a78a=@217bd50
  --site 218a79e=@217bd50 --site 218a7cb=@217bd50
  --site 218bda2=@218c080 --site 218bdcd=@218c080 --site 22097d5=@218c080
  --site 218c6b1=@221d680,221d760 --site 218d36c=@221d680,221d760 --site 218d399=@221d670,221d750
  --site 218c6de=@71be70,71be80 --site 218d6d7=@71be70,71be80 --site 218d716=@221d740 --site 218d7f0=@221d820
  --site 21a08fb=@2188150 --site 21a0e3e=@2188150 --site 21d6f9d=@2142db0 --site 220971c=@220b780
  --site 22097f8=@2187cd0,2189920,218ad20
)
for s in 219fc0c 219fc34 219fc5c 219fc84 219fcac 219fcd4 219fcfc 219fd24 219fd4c 219fd74 219fd99 219fdc1 219fde6 \
         219fe0e 219fe33 219fe5b 219fe83 219fea9; do sites+=(--site "$s=@218c080"); done
# the vtables the tree takes with lea (.rdata whose first slot is a function) are stored into objects: the game's
# addresses, not copies of the constants
for vt in 24835e0 2657fe0 2658040 26580a0 2658100 2658160 26581c0 2658220 2658280 26582e0 2658340 2731e80 2731ed0; do
  sites+=(--global "$vt=reinterpret_cast<const uint64_t*>(G(0x$vt))")
done
python3 engine/tools/lift.py 2116fd0 liftedNmStep 'rcx:ptr,xmm1:f32->void' --follow --open-sites --gs gTeb \
  --entry '2116e00=liftedNmPreStep=rcx:ptr,xmm1:f32->void' --entry '2112c50=liftedNmPost=rcx:ptr,rdx:ptr,r8:ptr->void' \
  --stack 0x10000 --site "217f5ec=@$TICKS" "${sites[@]}" --qsort 2190230 \
  --call '141e70=__builtin_trap();' --call '142280=__builtin_trap();' --call '142360=__builtin_trap();' \
  --call '241a5bc=__builtin_trap();' --call '241a624=__builtin_trap();' --call '241a7bc=__builtin_trap();' \
  --call '1388f0=(void)0;' --call '138920=(void)0;' --call '138150=(void)0;' --call '1381b0=(void)0;' \
  > engine/src/euphoria/2116fd0.inc
