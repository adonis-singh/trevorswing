#!/usr/bin/env bash
# A DLL the program loads (Wine's builtin msvcp140.dll), translated whole by engine/tools/lift.py (re/lift_pe.py),
# then split into units (re/split_lift.py).   port/lifted/module.sh <dll> <out dir> <parts>
# Roots: the DLL's entry point (DllMain), every function start of its unwind table (re/data_roots.py <dll>: all of
# them, less Wine's asm data blocks in .text) and its exports. As for the exe: indirect calls through
# liftDispatch, imports through the platform (liftImport), calls outside the DLL through liftForeign (the exe's
# code, other modules), hooks set at run time. __wine_longjmp (its x87 restore) is a hook that stops when called.
set -euo pipefail
here="$(cd "$(dirname "$0")/../.." && pwd)"
dll="$1"; out="$2"; parts="$3"
mkdir -p "$out"
python3 "$here/re/data_roots.py" "$dll" > "$out/roots.txt"
read -r entry longjmp < <(python3 - "$dll" <<'PY'
import pefile, re, subprocess, sys
pe = pefile.PE(sys.argv[1], fast_load=True)
text = pe.sections[0].VirtualAddress
sym = re.search(r"0x([0-9a-f]+) __wine_longjmp$", subprocess.run(["objdump", "-t", sys.argv[1]], capture_output=True,
                text=True, check=True).stdout, re.M)
print(hex(pe.OPTIONAL_HEADER.AddressOfEntryPoint), hex(int(sym.group(1), 16) + text) if sym else "")
PY
)
calls=()
[[ -n "$longjmp" ]] && calls+=(--call "${longjmp#0x}=liftHook(c, $longjmp, {entry_rsp});")
python3 "$here/re/lift_pe.py" "$dll" "$entry" dllEntry '->eax' --follow --open-sites --lift-taken --import-host \
  --gs 'liftTeb()' --rdata-global --vtables-global --rsp-arg --roots-file "$out/roots.txt" \
  --dispatch-fallback 'liftForeign(c, site, target)' --jobs "$(nproc)" --hook-bits "${calls[@]}" > "$out/program.inc.tmp"
mv "$out/program.inc.tmp" "$out/program.inc"
python3 "$here/re/split_lift.py" "$out/program.inc" "$out" "$parts"
rm "$out/program.inc"
