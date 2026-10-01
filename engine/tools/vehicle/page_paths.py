#!/usr/bin/env python3
"""Pointer paths from an argument register (rcx, rdx, r8, r9 at entry) or a .data slot (img+rva) to the heap pages a
hook's calls read from the snapshot (tse_vehphys_replay --touched, source snapshot), so they can become per-call
dumps. A path must hold in every given recording (different game sessions, so heap layouts differ): it is kept only
if, in three calls of each, it points into or just before the page that the same first-reading instruction read
from that recording's snapshot.

  python3 engine/tools/vehicle/page_paths.py <hook> <recording>:<touched file> [<recording>:<touched file> ...]

Memory of a call: snap.bin with the call's pre dumps over it. Breadth first from the roots of the first recording
through the 8-byte fields at object offsets 0..0x1000 for the first two hops, 0..0x400 after (depth 5), keeping up
to 200 candidates per target. Prints per first-reading instruction the shortest path that holds everywhere and the
pointer's offset from the page start in the first recording; data/engine/vehicles/<hook>.paths.spec gets them as
pre dumps of the 4 KB at that offset relative to the pointer.
"""
import mmap
import struct
import sys
from collections import deque
from pathlib import Path

import numpy as np

REPO = Path(__file__).resolve().parents[3]
HOOKDEF, CALL = 1, 3
hook = sys.argv[1]


class Rec:
    def __init__(self, arg):
        name, touched = arg.split(":")
        rec = REPO / "data/recordings/gta" / name
        self.f = (rec / "rec.bin").open("rb")
        self.b = b = mmap.mmap(self.f.fileno(), 0, access=mmap.ACCESS_READ)
        self.base = struct.unpack_from("<Q", b, 8)[0]
        hid, calls, o = None, [], 32
        while o + 8 <= len(b):
            typ, ln = struct.unpack_from("<II", b, o)
            if typ == HOOKDEF:
                h = struct.unpack_from("<I", b, o + 8)[0]
                (n,) = struct.unpack_from("<H", b, o + 8 + 13)
                if bytes(b[o + 8 + 15:o + 8 + 15 + n]).decode() == hook:
                    hid = h
            elif typ == CALL:
                h, phase = struct.unpack_from("<IB", b, o + 8)
                if h == hid and phase == 0:
                    calls.append(o + 8)
            o += 8 + ln
        self.snap = {}
        s = (rec / "snap.bin").read_bytes()
        for q in range(0, len(s), 4112):
            page, bad = struct.unpack_from("<QQ", s, q)
            if not bad:
                self.snap[page] = s[q + 16:q + 4112]
        self.targets = {}  # first-reading instruction RVA -> page
        for l in Path(touched).read_text().splitlines():
            page, _, rip, source = l.split()
            if source == "snapshot":
                self.targets[int(rip, 16)] = int(page, 16)
        self.mems = [self.memory(calls[i]) for i in (len(calls) // 4, len(calls) // 2, 3 * len(calls) // 4)]

    def memory(self, p):
        b = self.b
        mem = {k: bytearray(v) for k, v in self.snap.items()}
        regs = None
        (nd,) = struct.unpack_from("<H", b, p + 36)
        q = p + 38
        for _ in range(nd):
            _, ok, _, ln2, addr = struct.unpack_from("<HBBIQ", b, q)
            q += 16
            data = b[q:q + ln2]
            if ok and ln2 == 400 and regs is None:
                gpr = struct.unpack_from("<16Q", data, 256)
                regs = {"rcx": gpr[1], "rdx": gpr[2], "r8": gpr[8], "r9": gpr[9]}
            if ok:
                a = addr
                while a < addr + ln2:
                    pg = a & ~0xfff
                    n = min(pg + 0x1000, addr + ln2) - a
                    mem.setdefault(pg, bytearray(0x1000))[a - pg:a - pg + n] = data[a - addr:a - addr + n]
                    a += n
            q += ln2
        return {k: np.frombuffer(bytes(v), "<u8") for k, v in mem.items()}, regs


def read(mem, a):
    pg = mem.get(a & ~0xfff)
    return None if pg is None or a & 7 else int(pg[(a & 0xfff) >> 3])


def search(r, mem, regs):
    roots = [(v, n) for n, v in regs.items()]
    for pg, words in mem.items():
        if r.base <= pg < r.base + 0x6000000:
            for i in np.nonzero(words)[0]:
                roots.append((int(words[i]), f"[img+{pg + 8 * int(i) - r.base:#x}]"))
    by_page = {}
    for rip, pg in r.targets.items():
        by_page.setdefault(pg, []).append(rip)
    seen, found = set(), {}
    queue = deque((v, e, 1) for v, e in roots)
    while queue:
        v, e, d = queue.popleft()
        if v in seen or (v & ~0xfff) not in mem or v & 7:
            continue
        seen.add(v)
        for pg in ((v & ~0xfff), (v & ~0xfff) + 0x1000):
            for rip in by_page.get(pg, ()):
                if len(found.setdefault(rip, [])) < 200:
                    found[rip].append((e, v - pg))
        if d == 5 or r.base <= v < r.base + 0x6000000:
            continue
        for k in range(0, 0x1000 if d <= 2 else 0x400, 8):
            w = read(mem, v + k)
            if w and (w & ~0xfff) in mem and w not in seen:
                queue.append((w, f"[{e}+{k:#x}]", d + 1))
    return found


def evaluate(r, mem, regs, e):
    stack, val = [], None
    for t in e.replace("[", " [ ").replace("]", " ] ").replace("+", " + ").split():
        if t == "[":
            stack.append(val)
            val = None
        elif t == "]":
            val = read(mem, val) if val is not None else None
            if val is None:
                return None
            prev = stack.pop()
            val = val if prev is None else prev + val
        elif t == "+":
            continue
        elif t in regs:
            val = regs[t]
        elif t == "img":
            val = r.base
        else:
            val = (val or 0) + int(t, 16)
    return val


def holds(r, rip, e):
    pg = r.targets.get(rip)
    if pg is None:
        return True  # that recording's dumps already cover what this instruction reads
    for mem, regs in r.mems:
        v = evaluate(r, mem, regs, e)
        if v is None or not (pg - 0x1000 < v < pg + 0x1000):
            return False
    return True


recs = [Rec(a) for a in sys.argv[2:]]
first = recs[0]
found = search(first, *first.mems[0])
lines = []
for rip, pg in sorted(first.targets.items(), key=lambda t: t[1]):
    good = [(e, off) for e, off in found.get(rip, []) if all(holds(r, rip, e) for r in recs)]
    if not good:
        print(f"{rip:x} {pg:x} no path")
        continue
    e, off = good[0]
    print(f"{rip:x} {pg:x} {off:+#x} {e}")
    lines.append(f"  pre q{rip:x} {e}{-off:+#x} 0x1000\n")
(REPO / "data/engine/vehicles" / f"{hook}.paths.spec").write_text("".join(lines))
