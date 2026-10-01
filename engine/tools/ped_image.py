#!/usr/bin/env python3
"""ped_image.py GTA5_Enhanced.exe [--emit OUT] ACCESS_FILE...: the GTA-layout object graph the ped physics translations read, from
tse_ped_dump_trace --loop --access logs of recordings of one session (heap addresses are that game process's); the
vehicle's from tse_vehphys_replay --loop --access logs.

Objects: the call's roots (ped, mover p50, collider, instance, archetype, bound, motion task, the thread's TLS
block; for a vehicle veh and its wheels w0..w3) and every heap address a pointer field read first holds. A read address belongs to the nearest object at or
below it (within 0x1a00). Per
object, per field read first in some call: 'obj <path>+off' (heap pointer), 'img <rva>' (pointer into the image), the
value when every call read the same 4 bytes, or the number of distinct values. .data words read first: whether the
exe file's .data (what tse::mapGtaImage maps) already holds the runtime value.
"""
import collections
import struct
import sys

LIVE_BASE_SPAN = 0x6000000
ROOT_SIZE = {"ped": 0x1a00, "p50": 0x100, "col": 0x400, "inst": 0x200, "arch": 0x100, "bound": 0x100, "task": 0x400,
             "tls": 0x15ce8, "veh": 0x2000, "w0": 0x300, "w1": 0x300, "w2": 0x300, "w3": 0x300}


def exe_data(path):
    """(va, raw bytes, vsize) of the exe's .data section."""
    b = open(path, "rb").read()
    pe = struct.unpack_from("<I", b, 0x3c)[0]
    nsec = struct.unpack_from("<H", b, pe + 6)[0]
    opt = struct.unpack_from("<H", b, pe + 20)[0]
    for i in range(nsec):
        s = pe + 24 + opt + 40 * i
        name = b[s:s + 8].rstrip(b"\0").decode()
        vsize, va, rsize, rptr = struct.unpack_from("<IIII", b, s + 8)
        if name == ".data":
            return va, b[rptr:rptr + min(rsize, vsize)], vsize
    sys.exit("no .data section")


def main():
    args = sys.argv[1:]
    emit = None
    if "--emit" in args:
        i = args.index("--emit")
        emit = args[i + 1]
        del args[i:i + 2]
    exe = args[0]
    pages, vals, rips, roots = {}, collections.defaultdict(collections.Counter), collections.defaultdict(set), {}
    calls = 0
    base = None
    for fn in args[1:]:
        for line in open(fn):
            f = line.split()
            if f[0] == "call":
                calls += 1
                kv = dict(zip(f[2::2], f[3::2]))
                base = int(kv["base"], 16)
                for k in ROOT_SIZE.keys() & kv.keys():
                    roots.setdefault(k, collections.Counter())[int(kv[k], 16)] += 1
            elif f[0] == "P":
                pages.setdefault(int(f[1], 16), bytes.fromhex(f[2]))
            elif f[0] == "R":
                a = int(f[1], 16)
                vals[a][int(f[3], 16)] += 1
                rips[a].add(int(f[2], 16))

    def q(a):
        p = pages.get(a & ~0xfff)
        if p is None or (a & 0xfff) > 0xff8:
            return None
        return struct.unpack_from("<Q", p, a & 0xfff)[0]

    in_image = lambda a: base <= a < base + LIVE_BASE_SPAN
    heap_ptr = lambda v: v is not None and v % 8 == 0 and not in_image(v) and (v & ~0xfff) in pages
    starts = {}
    root_at = {}
    for k, c in roots.items():
        for i, (a, n) in enumerate(c.most_common()):
            if a == 0:
                continue
            starts.setdefault(a, k if len(c) == 1 else f"{k}{i}")
            root_at[a] = ROOT_SIZE[k]
    inside_root = lambda v: any(r < v < r + s for r, s in root_at.items())
    heap_reads = sorted(a for a in vals if not in_image(a))
    # pointer fields: 8-byte aligned reads whose value is 8-byte aligned and points into a touched heap page
    ptr_of = {a: q(a) for a in heap_reads if a % 8 == 0 and heap_ptr(q(a))}
    for a, v in ptr_of.items():
        if not inside_root(v):
            starts.setdefault(v, None)
    order = sorted(starts)

    def owner(a):
        import bisect
        i = bisect.bisect_right(order, a) - 1
        if i < 0 or a - order[i] >= root_at.get(order[i], 0x4000):
            return None
        return order[i]

    # names: breadth first from the roots over pointer fields
    names = {a: k for a, k in starts.items() if k}
    frontier = list(names)
    while frontier:
        nxt = []
        for o in frontier:
            for a, v in sorted(ptr_of.items()):
                if owner(a) == o and v not in names:
                    names[v] = f"[{names[o]}+{a - o:#x}]"
                    nxt.append(v)
        frontier = nxt
    fields = collections.defaultdict(list)
    for a in heap_reads:
        o = owner(a)
        fields[o].append(a)
    print(f"# {calls} calls, {len(pages)} pages, {len(heap_reads)} heap addresses read first, {len(fields)} objects")
    for o in sorted(fields, key=lambda o: (o is None, len(names.get(o, "~")), names.get(o, "~"))):
        if o is None:
            print("unowned: " + " ".join(f"{a:x}" for a in fields[o]))
            continue
        out = []
        for a in fields[o]:
            c = vals[a]
            if a in ptr_of:
                v = ptr_of[a]
                r = next((r for r, s in root_at.items() if r < v < r + s), None)
                t = names.get(v) or (f"{starts[r]}+{v - r:#x}" if r else f"{v:#x}")
                out.append(f"+{a - o:x}=obj {t}")
            elif a % 8 == 0 and q(a) is not None and in_image(q(a)):
                out.append(f"+{a - o:x}=img {q(a) - base:#x}")
            elif len(c) == 1:
                out.append(f"+{a - o:x}={next(iter(c)):08x}")
            else:
                out.append(f"+{a - o:x}:{len(c)}v")
        print(f"{names.get(o, f'{o:#x}')} @{o:#x}: {len(out)} fields")
        print("   " + " ".join(out))
    dva, draw, dvsize = exe_data(exe)
    same, differ = [], []
    for a in sorted(a for a in vals if in_image(a)):
        rva = a - base
        if not dva <= rva < dva + dvsize:
            continue
        o = rva - dva
        filev = struct.unpack_from("<I", draw + bytes(4), o)[0] if o + 4 <= len(draw) else 0
        c = vals[a]
        if len(c) == 1 and next(iter(c)) == filev:
            same.append(rva)
        else:
            differ.append((rva, filev, c))
    # a logged read is the first 4 bytes of an access up to 16 bytes wide (0x1b62699 reads the mask word +8 of
    # .data 0x481dfd0 with an 8-byte load at +4): the rest of the access from the page bytes before the call
    logged = set(vals)
    for a in sorted(a for a in logged if in_image(a)):
        for w in range(a + 4, a + 16, 4):
            rva, p = w - base, pages.get(w & ~0xfff)
            o = rva - dva
            if w in logged or p is None or not 0 <= o < dvsize or (w & 0xfff) > 0xffc:
                continue
            logged.add(w)
            filev = struct.unpack_from("<I", draw + bytes(4), o)[0] if o + 4 <= len(draw) else 0
            pv = struct.unpack_from("<I", p, w & 0xfff)[0]
            if pv != filev:
                differ.append((rva, filev, collections.Counter({pv: 1})))
    differ.sort(key=lambda d: d[0])
    print(f".data words read first: {len(same) + len(differ)}, {len(same)} hold the exe file's value in every call")
    for rva, filev, c in differ:
        vs = " ".join(f"{v:08x}" for v, _ in c.most_common(3))
        print(f"  {rva:#x}: file {filev:08x}, runtime {len(c)} values: {vs}")
    if emit:
        write_image(emit, pages, base, in_image, differ, q, starts)


def write_image(path, pages, base, in_image, data_words, q, starts):
    """The capture engine/src/physics/gta_capture.cpp loads (format there): every run of contiguous recorded heap pages as
    one block (layout inside a block is kept), qwords that point into a block or into the image as relocations, the
    roots' block offsets, and the .data words whose runtime value is not the exe file's (most common value; heap and
    image pointers relocated)."""
    heap = sorted(p for p in pages if not in_image(p))
    # array bases: a pointer with recorded pages up to 256 KB above it (level entries [level+0x50] + index * 0x30)
    # gets every page from its base up to the highest of them, zero where unrecorded, so base + index lands in the
    # same block
    lows = []
    for p in list(pages):
        for k in range(0, 0x1000, 8):
            v = struct.unpack_from("<Q", pages[p], k)[0]
            if v % 8 or in_image(v):
                continue
            above = [h for h in heap if v < h <= v + 0x40000]
            if above:
                lows.append((v & ~0xfff, max(above)))
    for lo, hi in lows:
        for p in range(lo, hi, 0x1000):
            pages.setdefault(p, bytes(0x1000))
    heap = sorted(p for p in pages if not in_image(p))
    runs = []
    for p in heap:
        if runs and runs[-1][1] == p:
            runs[-1][1] = p + 0x1000
        else:
            runs.append([p, p + 0x1000])

    def target(v):
        for i, (lo, hi) in enumerate(runs):
            if lo <= v < hi:
                return i, v - lo
        return None

    relocs = []
    for i, (lo, hi) in enumerate(runs):
        for a in range(lo, hi, 8):
            v = q(a)
            if in_image(v):
                relocs.append((i, a - lo, 1, 0, v - base))
            elif (t := target(v)):
                relocs.append((i, a - lo, 0, t[0], t[1]))
    data = []
    for rva, _, c in data_words:
        a = base + rva
        v = q(a) if a % 8 == 0 else None
        if v is not None and in_image(v):
            data.append((rva, 2, 0, v - base))
        elif v is not None and (t := target(v)):
            data.append((rva, 1, t[0], t[1]))
        else:
            data.append((rva, 0, 0, c.most_common(1)[0][0]))
    roots = [(k, target(a)) for a, k in sorted(starts.items(), key=lambda x: str(x[1])) if k]
    with open(path, "wb") as f:
        f.write(b"TSCAP001" + struct.pack("<QIIII", base, len(runs), len(relocs), len(data), len(roots)))
        for lo, hi in runs:
            f.write(struct.pack("<QQ", lo, hi - lo) + b"".join(pages[p] for p in range(lo, hi, 0x1000)))
        for r in relocs:
            f.write(struct.pack("<IIIIQ", *r))
        for rva, kind, obj, v in data:
            f.write(struct.pack("<IIIIQ", rva, kind, obj, 0, v))
        for k, (blk, off) in roots:
            f.write(k.encode().ljust(16, b"\0") + struct.pack("<IIQ", blk, 0, off))
    print(f"wrote {path}: {len(runs)} blocks ({sum(h - l for l, h in runs) // 0x1000} pages), {len(relocs)} relocations, "
          f"{len(data)} .data words, roots " + " ".join(k for k, _ in roots))


if __name__ == "__main__":
    main()
