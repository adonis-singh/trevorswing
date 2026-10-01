"""rage parser member tables of GTA5_Enhanced (runtime dump) for classes named in handling.meta.

Usage: python3 engine/tools/vehicle/parmembers.py <meta xml>... > table.tsv
Finds each class's static registration (fn_f3c140-style: class name hash at S, member pointer array at S+0x18),
reads each member record (+0 name hash, +8 offset, +0x10 type, +0x11 subtype) and names it from the XML tags
(case-sensitive joaat, as rage's parser hashes them).
"""
import re
import struct
import sys

import numpy as np

mem = np.load("data/gta-re/image.npy", mmap_mode="r")
B = bytes(mem)
BASE = 0x140000000


def joaat(s):
    h = 0
    for c in s.encode():
        h = (h + c) & 0xffffffff
        h = (h + (h << 10)) & 0xffffffff
        h ^= h >> 6
    h = (h + (h << 3)) & 0xffffffff
    h ^= h >> 11
    return (h + (h << 15)) & 0xffffffff


names = set()
for p in sys.argv[1:]:
    t = open(p, encoding="utf-8", errors="replace").read()
    names |= set(re.findall(r"<([A-Za-z_][A-Za-z0-9_]*)", t))
    names |= set(re.findall(r'type="([A-Za-z_][A-Za-z0-9_]*)"', t))
byhash = {joaat(n): n for n in names}
classes = sorted(n for n in names if n.startswith("C") and n[1:2].isupper())
RUNTIME = 0x6FFFF6CA0000  # image base when the dump was taken (data pointers in .data are runtime VAs)


def q(a):
    v = struct.unpack_from("<Q", B, a)[0]
    return v - RUNTIME + BASE if v >= RUNTIME else v


d = lambda a: struct.unpack_from("<I", B, a)[0]
print("class\tmember\thash\toffset\ttype\tsubtype")
for c in classes:
    h = struct.pack("<I", joaat(c))
    i = B.find(h, 0x286a000)
    found = False
    while i != -1 and i < 0x4fa0000:
        # registration data: hash dword, then member array pointer at +0x18
        arr = q(i + 0x18) - BASE
        if 0x247b000 <= arr < 0x2869e00 and 0x247b000 <= q(arr) - BASE < 0x4fa0000:
            n = 0
            while 0x247b000 <= q(arr + 8 * n) - BASE < 0x4fa0000:
                r = q(arr + 8 * n) - BASE
                mh = d(r)
                print(f"{c}\t{byhash.get(mh, hex(mh))}\t{mh:08x}\t{q(r + 8):#x}\t{B[r + 0x10]}\t{B[r + 0x11]}")
                n += 1
            found = n > 1
            if found:
                break
        i = B.find(h, i + 1)
    if not found:
        print(f"{c}\t-\tnot found", file=sys.stderr)
