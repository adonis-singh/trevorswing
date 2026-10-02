#!/usr/bin/env python3
"""The pages of a placed .ybn resource in a GTA memory dump, for tse_bound_place_oracle: finds the level's bounds
(phLevelNew [img+0x44696b8], objects +0x50, 0x30 bytes each, +0x20 instance; instance +0x10 archetype, archetype
+0x20 bound) whose bounding box (+0x20..+0x3c) equals a bound of the file (the root, or a child of a composite root:
children +0x70, count u16 +0xa0), then the other pages from the pointers in the pages found. Writes
"TSBP0001", u64 live image base, u64 page count, then per page in file order {u64 file address, u64 size, u64 live
address, the live bytes}.

  python3 engine/tools/bound_pages.py <memory.bin> <ybn (decompressed resource)> <system flags hex> <out>
"""
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from gta_memory import GtaMemory  # noqa: E402

LEVEL, OBJECTS, OBJECT_SIZE = 0x44696b8, 0x50, 0x30


def pages(flags):
    base = 0x200 << (flags & 0xF)
    counts = [(flags >> 4) & 1, (flags >> 5) & 3, (flags >> 7) & 0xF, (flags >> 11) & 0x3F, (flags >> 17) & 0x7F,
              (flags >> 24) & 1, (flags >> 25) & 1, (flags >> 26) & 1, (flags >> 27) & 1]
    out, o = [], 0
    for i, c in enumerate(counts):
        for _ in range(c):
            out.append((o, base << (8 - i)))
            o += base << (8 - i)
    return out


def main(memory, ybn, flags, out):
    m = GtaMemory(memory)
    f = Path(ybn).read_bytes()

    def q(a, fmt="<Q"):
        p = m.page(a & ~0xFFF)
        return None if p is None else struct.unpack_from(fmt, p, a & 0xFFF)[0]

    def read(a, n):
        b = b""
        while n:
            k = min(n, 0x1000 - (a & 0xFFF))
            b += m.page(a & ~0xFFF)[a & 0xFFF:(a & 0xFFF) + k]
            a += k
            n -= k
        return b

    fq = lambda o: struct.unpack_from("<Q", f, o)[0]  # noqa: E731
    bounds = [0]
    if f[0x10] == 10:
        bounds += [fq(fq(0x70) - 0x50000000 + 8 * i) - 0x50000000 for i in range(struct.unpack_from("<H", f, 0xA0)[0])]
    boxes = {f[b + 0x20:b + 0x3C]: b for b in bounds}
    pg = pages(flags)
    live = {}
    objects = q(q(m.image_base + LEVEL) + OBJECTS)
    for i in range(0x10000):
        inst = q(objects + OBJECT_SIZE * i + 0x20)
        if inst is None:
            break
        arch = q((inst & ~3) + 0x10) if inst else None
        bound = q(arch + 0x20) if arch else None
        box = read(bound + 0x20, 0x1C) if bound and q(bound) is not None else None
        if box in boxes:
            b = boxes[box]
            for a, s in pg:
                if a <= b < a + s:
                    live[a] = bound - (b - a)
    if not live:
        sys.exit(f"{ybn}: none of its bounds is in the level of {memory}")
    found = True
    while found:
        found = False
        for a, s in pg:
            if a not in live:
                continue
            for o in range(0, s, 8):
                t = fq(a + o) - 0x50000000
                if 0 <= t < len(f):
                    for b, sz in pg:
                        if b <= t < b + sz and b not in live:
                            live[b] = q(live[a] + o) - (t - b)
                            found = True
    missing = [hex(a) for a, _ in pg if a not in live]
    if missing:
        sys.exit(f"{ybn}: pages {missing} not reached from the bounds in the level")
    with open(out, "wb") as o:
        o.write(b"TSBP0001" + struct.pack("<QQ", m.image_base, len(pg)))
        for a, s in pg:
            o.write(struct.pack("<QQQ", 0x50000000 + a, s, live[a]) + read(live[a], s))
    print(f"{ybn}: {len(pg)} pages, at " + " ".join(f"{live[a]:#x}" for a, _ in pg))


if __name__ == "__main__":
    if len(sys.argv) != 5:
        sys.exit(__doc__)
    main(sys.argv[1], sys.argv[2], int(sys.argv[3], 16), sys.argv[4])
