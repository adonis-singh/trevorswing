#!/usr/bin/env python3
"""Lists the .rdata scalars an asm listing (re/disasm.py output) loads, with exact bits and the shortest C++
literal that parses to the same value, so ported constants are bit-exact.

  python3 tests/swing/tools/consts.py data/scratch/asm/1332a60.asm
"""
import re
import struct
import sys
from pathlib import Path

import numpy as np
import pefile

EXE = Path.home() / "Games/MSM2/Spider-Man2.exe"
pe = pefile.PE(str(EXE), fast_load=True)


def read(rva, n):
    return pe.get_data(rva, n)


seen = {}
for line in Path(sys.argv[1]).read_text().splitlines():
    m = re.search(r"(\w+) (xmm\w+|\w+), (?:dword|qword|xmmword) ptr \[rip [^\]]*\].*\.rdata:0x([0-9a-f]+)", line)
    if not m:
        m2 = re.search(r"(v\w+) .*(dword|qword|xmmword) ptr \[rip [^\]]*\].*\.rdata:0x([0-9a-f]+)", line)
        if not m2:
            continue
        op, width, addr = m2.group(1), m2.group(2), int(m2.group(3), 16)
    else:
        op, width, addr = m.group(1), None, int(m.group(3), 16)
    if addr in seen:
        continue
    is_double = op.endswith("sd") or "qword" in line and "ss" not in op
    if is_double:
        (v,) = struct.unpack("<d", read(addr, 8))
        bits = struct.unpack("<Q", read(addr, 8))[0]
        seen[addr] = f"0x{addr:x}  f64 0x{bits:016x}  {repr(float(v))}"
    else:
        raw = read(addr, 4)
        bits = struct.unpack("<I", raw)[0]
        v = np.frombuffer(raw, dtype=np.float32)[0]
        lit = repr(float(v)) if not np.isfinite(v) else np.format_float_positional(v, unique=True, trim="-")
        if np.isfinite(v) and abs(v) != 0 and (abs(v) < 1e-5 or abs(v) > 1e7):
            lit = np.format_float_scientific(v, unique=True, trim="-")
        if np.isfinite(v) and not any(ch in lit for ch in ".e"):
            lit += ".0"
        seen[addr] = f"0x{addr:x}  f32 0x{bits:08x}  {lit}f   ({op})"
for s in seen.values():
    print(s)
