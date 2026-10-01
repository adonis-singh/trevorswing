#!/usr/bin/env python3
"""Return-address chains from the 'stack' pre dumps of a recording's hooks (streamed with mmap, for large rec.bin).

  python3 engine/tools/traffic/rec_stacks.py <recording dir> <hook> [depth (8)] [top (20)]

A stack word counts as a return address when it points into the image right after a call instruction. Prints the
most frequent chains (innermost first) as RVAs with their containing functions.
"""
import collections
import mmap
import struct
import sys
from pathlib import Path

REPO = Path(__file__).resolve().parents[3]
sys.path.insert(0, str(REPO / "gta-re"))
from gta5 import img  # noqa: E402

HOOKDEF, CALL = 1, 3


def after_call(im, rva):
    b = im.bytes(rva - 6, 6)
    return (b[1] == 0xe8 or (b[4] == 0xff and (b[5] >> 3) & 7 == 2) or (b[3] == 0xff and (b[4] >> 3) & 7 == 2)
            or (b[0] == 0xff and (b[1] >> 3) & 7 == 2) or (b[1] == 0xff and (b[2] >> 3) & 7 == 2)
            or (b[2] == 0xff and (b[3] >> 3) & 7 == 2))


def main():
    path, hook = Path(sys.argv[1]) / "rec.bin", sys.argv[2]
    depth = int(sys.argv[3]) if len(sys.argv) > 3 else 8
    top = int(sys.argv[4]) if len(sys.argv) > 4 else 20
    im = img()
    size = len(im.mem)
    f = path.open("rb")
    m = mmap.mmap(f.fileno(), 0, access=mmap.ACCESS_READ)
    base = struct.unpack_from("<Q", m, 8)[0]
    hid, stack_id, o = None, None, 32
    chains = collections.Counter()
    ncalls = 0
    while o + 8 <= len(m):
        typ, ln = struct.unpack_from("<II", m, o)
        p = o + 8
        if typ == HOOKDEF:
            h, _, _ = struct.unpack_from("<IQB", m, p)
            q = p + 13
            (n,) = struct.unpack_from("<H", m, q)
            name = bytes(m[q + 2:q + 2 + n]).decode()
            q += 2 + n
            (nd,) = struct.unpack_from("<H", m, q)
            q += 2
            for _ in range(nd):
                did, phase, kind, sz = struct.unpack_from("<HBBI", m, q)
                q += 8
                (n,) = struct.unpack_from("<H", m, q)
                label = bytes(m[q + 2:q + 2 + n]).decode()
                q += 2 + n
                (n,) = struct.unpack_from("<H", m, q)
                q += 2 + n
                if name == hook and label == "stack" and phase == 0:
                    hid, stack_id = h, did
        elif typ == CALL and hid is not None:
            h, phase = struct.unpack_from("<IB", m, p)
            if h == hid and phase == 0:
                (nd,) = struct.unpack_from("<H", m, p + 36)
                q = p + 38
                for _ in range(nd):
                    did, ok, kind, ln2, addr = struct.unpack_from("<HBBIQ", m, q)
                    q += 16
                    if did == stack_id and ok:
                        words = struct.unpack_from(f"<{ln2 // 8}Q", m, q)
                        rets = [w - base for w in words if base <= w < base + size and after_call(im, w - base)]
                        chains[tuple(rets[:depth])] += 1
                        ncalls += 1
                    q += ln2
        o = p + ln
    print(f"{hook}: {ncalls} stack dumps")
    for c, k in chains.most_common(top):
        print(f"{k:6d}  " + " < ".join(f"{r:x}({(im.func_of(r) or (0,))[0]:x})" for r in c))


if __name__ == "__main__":
    main()
