"""Compares vehicles.tsc (tsimport --vehicles) with CHandlingData read from the running game (live_handling.py).

  python3 engine/tools/vehicle/handling_check.py data/engine/vehicles/cache/vehicles.tsc data/engine/vehicles/live_handling.bin
Every byte is compared except pointer slots (vtable, +0x148, +0x150 AI handling, +0x158 sub array; car +0x40 advanced
array), CHandlingData +0x140 (written later at runtime) and weapon handling bodies (not imported).
"""
import collections
import struct
import sys

tsc_path, live_path = sys.argv[1:3]

t = open(tsc_path, "rb").read()
assert t[:8] == b"TSECACHE"
nsec, = struct.unpack_from("<I", t, 12)
sec = {}
for i in range(nsec):
    name, off, size, count, es = struct.unpack_from("<24sQQQQ", t, 16 + i * 56)
    sec[name.rstrip(b"\0").decode()] = (off, size, count, es)
hs, ss = sec["handling"], sec["subhandling"]
mine = {}
for i in range(hs[2]):
    h = t[hs[0] + i * 0x170:hs[0] + (i + 1) * 0x170]
    first, = struct.unpack_from("<Q", h, 0x158)
    n, = struct.unpack_from("<H", h, 0x160)
    mine[struct.unpack_from("<I", h, 8)[0]] = (h, [t[ss[0] + k * 0x100:ss[0] + (k + 1) * 0x100] for k in range(first, first + n)])

b = open(live_path, "rb").read()
cnt, = struct.unpack_from("<I", b, 0)
o = 4
live = {}
for i in range(cnt):
    h = b[o + 8:o + 8 + 0x170]
    o += 8 + 0x170
    sc, = struct.unpack_from("<I", b, o)
    o += 4
    subs = []
    for k in range(sc):
        sa, = struct.unpack_from("<Q", b, o)
        subs.append(b[o + 8:o + 8 + 0x100] if sa else None)
        o += 8 + 0x100
    live[struct.unpack_from("<I", h, 8)[0]] = (h, subs)

SKIP = set(range(0, 8)) | set(range(0x140, 0x160))
# sub type -> bytes compared (class size from the parser member tables, capped by the dump)
SIZE = {-1: 0x8, 0: 0x60, 1: 0xd0, 2: 0xd0, 3: 0xb0, 4: 0x40, 5: 0x40, 7: 0x30, 8: 0x50, 10: 0xc0}
print(f"tsc {len(mine)} handling, live {len(live)}; names only in tsc {len(mine.keys() - live.keys())}, only live {len(live.keys() - mine.keys())}")
exact = 0
fields = collections.Counter()
sub_exact = sub_total = 0
sub_bad = collections.Counter()
vt = collections.defaultdict(set)
for k in sorted(mine.keys() & live.keys()):
    (mh, msub), (lh, lsub) = mine[k], live[k]
    d = [i for i in range(0, 0x170, 4) if i not in SKIP and mh[i:i + 4] != lh[i:i + 4]]
    exact += not d
    fields.update(d)
    if len(msub) != len(lsub):
        sub_bad["count"] += 1
        continue
    for ms, ls in zip(msub, lsub):
        typ, = struct.unpack_from("<i", ms, 0)
        sub_total += 1
        if typ == -2 or ls is None:
            ok = typ == -2 and ls is None
        elif typ == 9:
            vt[typ].add(ls[:8])
            ok = True
        else:
            vt[typ].add(ls[:8])
            n = SIZE[typ]
            ok = all(ms[i:i + 4] == ls[i:i + 4] for i in range(8, n, 4) if not (typ == 8 and 0x40 <= i < 0x48))
            if not ok:
                sub_bad[typ] += 1
        sub_exact += ok
print(f"CHandlingData: {exact}/{len(mine.keys() & live.keys())} exact; differing words: " +
      ", ".join(f"+{i:#x} x{n}" for i, n in sorted(fields.items())))
print(f"sub handling: {sub_exact}/{sub_total} exact (weapon bodies not compared); bad by type {dict(sub_bad)}")
print("one live vtable per type:", all(len(v) == 1 for v in vt.values()))

if "-v" in sys.argv:
    names = {}
    import glob, re as _re
    for f in glob.glob("data/engine/vehicles/raw/*handling.meta"):
        for m in _re.finditer(r"<handlingName>\s*([^<\s]+)", open(f, errors="replace").read()):
            from_name = m.group(1)
            h = 0
            for c in from_name.lower().encode():
                h = (h + c) & 0xffffffff; h = (h + (h << 10)) & 0xffffffff; h ^= h >> 6
            h = (h + (h << 3)) & 0xffffffff; h ^= h >> 11; h = (h + (h << 15)) & 0xffffffff
            names[h] = from_name
    for k in sorted(mine.keys() & live.keys()):
        (mh, msub), (lh, lsub) = mine[k], live[k]
        d = [hex(i) for i in range(0, 0x170, 4) if i not in SKIP and mh[i:i + 4] != lh[i:i + 4]]
        sd = []
        if len(msub) == len(lsub):
            for j, (ms, ls) in enumerate(zip(msub, lsub)):
                typ, = struct.unpack_from("<i", ms, 0)
                if ls is not None and typ not in (-2, 9):
                    sd += [(j, typ, hex(i), ms[i:i + 4].hex(), ls[i:i + 4].hex()) for i in range(8, SIZE[typ], 4) if ms[i:i + 4] != ls[i:i + 4] and not (typ == 8 and 0x40 <= i < 0x48)]
        else:
            sd = [("count", len(msub), len(lsub), [struct.unpack_from("<i", m, 0)[0] for m in msub], [l is not None for l in lsub])]
        if d or sd:
            print(names.get(k), d, sd[:6])
