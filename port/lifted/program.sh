#!/usr/bin/env bash
# The program: Spider-Man2.exe translated whole by engine/tools/lift.py, then split into units (re/split_lift.py).
#   port/lifted/program.sh <out dir> <parts>
# Roots: the PE entry point 5067fd4 (CRT startup, static initializers, WinMain 372ef0), the TLS callback 5067b14, and
# every function a code pointer in the module's data names (re/data_roots.py: vtables, initializer and callback
# tables), with everything they call. Every indirect call is liftDispatch over the translation (--open-sites), every
# function whose address code takes is in it (--lift-taken), every import is the platform's (--import-host,
# liftImport), gs is the thread's TEB, .rdata/vtables/data are the module image's (G), and a target outside the module
# is the platform's (liftForeign: native code such as D3D12/DXGI COM objects).
set -euo pipefail
here="$(cd "$(dirname "$0")/../.." && pwd)"
out="$1"; parts="$2"
mkdir -p "$out"
python3 "$here/re/data_roots.py" > "$out/roots.txt"
python3 "$here/re/lift_msm2.py" 0x5067fd4 programEntry '->eax' --follow --open-sites --lift-taken --import-host \
  --gs 'liftTeb()' --rdata-global --vtables-global --rsp-arg --root 0x5067b14 --roots-file "$out/roots.txt" \
  --dispatch-fallback 'liftForeign(c, site, target)' --jobs "$(nproc)" --hook-bits > "$out/program.inc.tmp"
mv "$out/program.inc.tmp" "$out/program.inc"
python3 "$here/re/split_lift.py" "$out/program.inc" "$out" "$parts"
# The rdtsc instructions (oracles running the exe's own code trap them to answer as the translation does).
grep -h -o "// [0-9a-f]*: rdtsc$" "$out"/part*.inc | sed 's#// \([0-9a-f]*\): rdtsc#\1#' | sort -u > "$out/rdtsc_sites.txt"
rm "$out/program.inc"
