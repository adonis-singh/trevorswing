"""Annotate disassembly with the exact value of each referenced f32 constant.

  python3 re/disasm.py -a <rva> | python3 re/fconst.py

Appends `{0x3d088889 0.0333333351f}` (bits and a round-trip decimal) for the first f32 at every
`.rdata:`/`.data:` address in a line.
"""
import re
import struct
import sys

from msm2 import img

ADDR = re.compile(r"\.(?:r?data):0x([0-9a-f]+)")


def f32(rva):
    raw = bytes(img().buf[rva:rva + 4])
    return struct.unpack("<I", raw)[0], struct.unpack("<f", raw)[0]


for line in sys.stdin:
    line = line.rstrip("\n")
    m = ADDR.search(line)
    if m:
        bits, val = f32(int(m.group(1), 16))
        line += f"  {{0x{bits:08x} {val:.9g}f}}"
    print(line)
