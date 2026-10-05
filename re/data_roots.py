#!/usr/bin/env python3
"""Functions Spider-Man2.exe reaches through code pointers held in data: every DIR64 base relocation whose value is
code at the start of a .pdata function, or outside every .pdata range (a leaf function, which has no unwind entry):
vtables, initializer tables, callback tables. One hex RVA per line, ascending.

  python3 re/data_roots.py > roots.txt
"""
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import msm2  # noqa: E402

pe = msm2.pefile.PE(msm2.EXE, fast_load=True)
pe.parse_data_directories(directories=[msm2.pefile.DIRECTORY_ENTRY["IMAGE_DIRECTORY_ENTRY_BASERELOC"]])
im = msm2.img()
starts = set(int(x) for x in im.pdata[:, 0])
begins, ends = im.pdata[:, 0], im.pdata[:, 1]


def leaf(v):
    """Code outside every .pdata function range."""
    import bisect
    i = bisect.bisect_right(begins, v) - 1
    return i < 0 or not (begins[i] <= v < ends[i])
base = pe.OPTIONAL_HEADER.ImageBase
roots = set()
for block in pe.DIRECTORY_ENTRY_BASERELOC:
    for e in block.entries:
        if e.type == 10:
            v = (im.u64(e.rva) - base) % 2**64
            if v in starts or (im.section_of(v) == ".text" and leaf(v)):
                roots.add(v)
sys.stdout.write("".join(f"{r:x}\n" for r in sorted(roots)))
