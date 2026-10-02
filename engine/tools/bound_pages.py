#!/usr/bin/env python3
"""The pages of the placed .ybn resources in a GTA memory dump, for tse_bound_place_oracle. For each resource of
collision.tsc ("ybnresources", "ybndata"), finds the level's bounds (phLevelNew [img+0x44696b8], objects +0x50, 0x30
bytes each, +0x20 instance; instance +0x10 archetype, archetype +0x20 bound) whose bounding box (+0x20..+0x3c) equals
a bound of the resource (the root, or a child of a composite root: children +0x70, count u16 +0xa0), then its other
pages from the pointers in the pages found. Writes <out>/<resource index>.tsbp for each resource with every page
found: "TSBP0001", u64 live image base, u64 resource index, u64 page count, then per page in file order
{u64 file address, u64 size, u64 live address, the live bytes}.

  python3 engine/tools/bound_pages.py <memory.bin> <collision.tsc> <out dir>
"""
import collections
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from gta_memory import GtaMemory  # noqa: E402
import tsc  # noqa: E402

LEVEL, OBJECTS, OBJECT_SIZE = 0x44696b8, 0x50, 0x30


def pages(flags, file):
    base = 0x200 << (flags & 0xF)
    counts = [(flags >> 4) & 1, (flags >> 5) & 3, (flags >> 7) & 0xF, (flags >> 11) & 0x3F, (flags >> 17) & 0x7F,
              (flags >> 24) & 1, (flags >> 25) & 1, (flags >> 26) & 1, (flags >> 27) & 1]
    out = []
    for i, c in enumerate(counts):
        for _ in range(c):
            out.append((file, base << (8 - i)))
            file += base << (8 - i)
    return out


def main(memory, cache, out):
    m = GtaMemory(memory)
    col = tsc.Cache(cache)
    res, data = col["ybnresources"], col["ybndata"]
    out = Path(out)
    out.mkdir(parents=True, exist_ok=True)

    def q(a):
        p = m.page(a & ~0xFFF)
        return None if p is None else struct.unpack_from("<Q", p, a & 0xFFF)[0]

    def read(a, n):
        b = b""
        while n:
            k = min(n, 0x1000 - (a & 0xFFF))
            b += m.page(a & ~0xFFF)[a & 0xFFF:(a & 0xFFF) + k]
            a += k
            n -= k
        return b

    level = []
    objects = q(q(m.image_base + LEVEL) + OBJECTS)
    for i in range(0x10000):
        inst = q(objects + OBJECT_SIZE * i + 0x20)
        if inst is None:
            break
        # +0x20 holds instance | state in a used entry (phInsts are 16-aligned), other values in a free one
        arch = q((inst & ~3) + 0x10) if inst & ~3 and not inst & 0xC else None
        bound = q(arch + 0x20) if arch else None
        if bound and q(bound) is not None:
            level.append((read(bound + 0x20, 0x1C), bound))
    candidates = []
    for r in range(len(res)):
        f = bytes(data[int(res[r]["offset"]):int(res[r]["offset"] + res[r]["size"])])
        fq = lambda o: struct.unpack_from("<Q", f, o)[0]  # noqa: E731
        bounds = [0]
        if f[0x10] == 10:
            bounds += [fq(fq(0x70) - 0x50000000 + 8 * i) - 0x50000000
                       for i in range(struct.unpack_from("<H", f, 0xA0)[0])]
        boxes = {f[b + 0x20:b + 0x3C]: b for b in bounds}
        if pages(int(res[r]["graphicsFlags"]), 0):
            sys.exit(f"resource {r} has graphics pages")
        pg = pages(int(res[r]["systemFlags"]), 0)
        live = {}
        for box, bound in level:
            if box in boxes:
                b = boxes[box]
                for a, s in pg:
                    if a <= b < a + s:
                        live[a] = bound - (b - a)
        if not live:
            continue
        # a page's address: the one most of the game's pointers into it say (the game changes a few after placement)
        while True:
            votes = collections.defaultdict(collections.Counter)
            for a, s in pg:
                if a not in live:
                    continue
                for o in range(0, s, 8):
                    t = fq(a + o) - 0x50000000
                    if 0 <= t < len(f):
                        for b, sz in pg:
                            if b <= t < b + sz and b not in live and q(live[a] + o) is not None:
                                votes[b][q(live[a] + o) - (t - b)] += 1
            if not votes:
                break
            for b, v in votes.items():
                live[b] = v.most_common(1)[0][0]
        missing = [hex(a) for a, _ in pg if a not in live]
        name = col.s(col["bounds"][int(res[r]["bound"])]["name"])
        if missing:
            print(f"resource {r} {name}: pages {missing} not reached from its bounds in the level")
            continue
        root_vtable = q(live[0])
        if root_vtable is None or not m.image_base <= root_vtable < m.image_base + 0x6000000:
            print(f"resource {r} {name}: its root holds no vtable (streamed out before the dump)")
            continue
        undumped = [hex(live[a]) for a, s in pg if any(m.page(p) is None for p in range(live[a] & ~0xFFF, live[a] + s, 0x1000))]
        if undumped:
            print(f"resource {r} {name}: pages at {undumped} not in the dump")
            continue
        spans = sorted((live[a], live[a] + s) for a, s in pg)
        if any(lo < prev_hi for (_, prev_hi), (lo, _) in zip(spans, spans[1:])):
            print(f"resource {r} {name}: its pages overlap in memory (the live bounds are another resource's)")
            continue
        same = sum(f[a + o:a + o + 8] == read(live[a] + o, 8) for a, s in pg for o in range(0, s, 8))
        candidates.append((same / sum(s // 8 for _, s in pg), r, name, pg, live))
    # resources with equal boxes (hei_ / hi@ variants of one area) match the same live bounds: the live pages go to
    # the resource whose words they equal most
    taken, found = set(), 0
    for score, r, name, pg, live in sorted(candidates, key=lambda c: -c[0]):
        if taken & set(live.values()):
            print(f"resource {r} {name}: its live pages are another resource's (words equal {score:.3f})")
            continue
        taken |= set(live.values())
        with open(out / f"{r}.tsbp", "wb") as o:
            o.write(b"TSBP0001" + struct.pack("<QQQ", m.image_base, r, len(pg)))
            for a, s in pg:
                o.write(struct.pack("<QQQ", 0x50000000 + a, s, live[a]) + read(live[a], s))
        found += 1
    print(f"{found} of {len(res)} resources have their pages in {memory}")


if __name__ == "__main__":
    if len(sys.argv) != 4:
        sys.exit(__doc__)
    main(*sys.argv[1:])
