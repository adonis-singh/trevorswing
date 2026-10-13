#!/usr/bin/env python3
"""Places in the exe image (data/re/image.npy), each with the function holding it (data/re/pdata_roots.npy). Run from
the repo root through tools/capped.sh.

  re/image_find.py imm <hex> ...        a 32-bit constant (an event key, a type hash, a field name hash)
  re/image_find.py bytes "<pattern>"    a byte pattern, '??' any byte, 'c?' a high nibble: "c7 4? 28 15 00 00 00"
  re/image_find.py rel32 <hex rva> ...  a rip-relative displacement to an address (the operand ends the instruction, or
                                        1 or 4 immediate bytes follow): references the tables in data/re do not hold

An address nothing refers to is not proven dead: handlers are also reached through tables built at run time."""
import bisect
import re
import struct
import sys

import numpy as np

buf = bytes(np.load("data/re/image.npy", mmap_mode="r"))
roots = np.sort(np.load("data/re/pdata_roots.npy"))


def fn(a):
    k = bisect.bisect_right(roots, a) - 1
    return int(roots[k]) if k >= 0 else 0


def show(hits):
    for at, note in hits[:200]:
        print(f"  {at:x} in fn {fn(at):x} (+0x{at - fn(at):x}){note}")
    print(len(hits), "places")


cmd, args = sys.argv[1], sys.argv[2:]
if cmd == "imm":
    for h in args:
        pat, i, hits = struct.pack("<I", int(h, 16)), 0, []
        while (i := buf.find(pat, i)) >= 0:
            hits.append((i, ""))
            i += 1
        print(h)
        show(hits)
elif cmd == "bytes":
    pat = b"".join(b"." if t == "??" else (b"[\\x%s0-\\x%sf]" % (t[0].encode(), t[0].encode()) if t[1] == "?" else
                                          re.escape(bytes.fromhex(t))) for t in args[0].split())
    show([(m.start(), "  " + buf[m.start():m.start() + 10].hex()) for m in re.finditer(pat, buf, re.S)])
elif cmd == "rel32":
    raw, n = np.frombuffer(buf, dtype=np.uint8), len(buf) - 8
    for h in args:
        t, hits = int(h, 16), []
        for off in range(4):
            v = np.frombuffer(raw[off:off + (n - off) // 4 * 4].tobytes(), dtype="<i4").astype(np.int64)
            pos = np.arange(len(v), dtype=np.int64) * 4 + off
            for tail in (4, 5, 8):
                hits += [(int(p), f"  the instruction ends {tail} bytes on; before: {buf[p - 3:p].hex()}") for p in pos[v + pos + tail == t]]
        print(h)
        show(sorted(hits))
else:
    sys.exit(__doc__)
