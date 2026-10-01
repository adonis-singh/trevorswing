#!/usr/bin/env python3
"""Pointer paths from an argument register (rcx, rdx, r8, r9 at entry) or a .data slot (img+rva) to the heap pages a hook's calls read from the
snapshot (tse_vehphys_replay --touched, source snapshot), so they can become per-call dumps that hold in any session.

  python3 engine/tools/vehicle/page_paths.py <recording name> <touched file> [hook (veh_physics)] [calls (130,200,300)]

Memory of a call: snap.bin with the call's pre dumps over it. Breadth first from the roots through the 8-byte fields at
object offsets 0..0x1000 for the first two hops, 0..0x400 after (depth 5), to pointers into the target page or the
page before it. Prints per target page the shortest path that gives the same address in every listed call (of the first 30 found) as a spec expression and the
pointer's offset from the page start ("moves": none of the 30 does). The stable ones go to
data/engine/vehicles/<recording>.paths.spec as pre dumps of the same 4 KB relative to the pointer.
"""
import mmap
import struct
import sys
from collections import deque
from pathlib import Path

import numpy as np

REPO = Path(__file__).resolve().parents[3]
HOOKDEF, CALL = 1, 3
name, touched = sys.argv[1], Path(sys.argv[2])
hook = sys.argv[3] if len(sys.argv) > 3 else "veh_physics"
want = [int(x) for x in (sys.argv[4] if len(sys.argv) > 4 else "130,200,300").split(",")]
rec = REPO / "data/recordings/gta" / name

f = (rec / "rec.bin").open("rb")
b = mmap.mmap(f.fileno(), 0, access=mmap.ACCESS_READ)
base = struct.unpack_from("<Q", b, 8)[0]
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

snap = {}
s = (rec / "snap.bin").read_bytes()
for q in range(0, len(s), 4112):
    page, bad = struct.unpack_from("<QQ", s, q)
    if not bad:
        snap[page] = s[q + 16:q + 4112]
targets = {int(l.split()[0], 16) for l in touched.read_text().splitlines() if l.split()[3] == "snapshot"}


def memory(p):
    mem = {k: bytearray(v) for k, v in snap.items()}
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


def search(mem, regs):
    roots = [(v, r) for r, v in regs.items()]
    for pg, words in mem.items():
        if base <= pg < base + 0x6000000:
            for i in np.nonzero(words)[0]:
                roots.append((int(words[i]), f"[img+{pg + 8 * int(i) - base:#x}]"))
    seen, found = set(), {}
    queue = deque((v, e, 1) for v, e in roots)
    while queue:
        v, e, d = queue.popleft()
        if v in seen or (v & ~0xfff) not in mem or v & 7:
            continue
        seen.add(v)
        for pg in ((v & ~0xfff), (v & ~0xfff) + 0x1000):
            if pg in targets and len(found.setdefault(pg, [])) < 30:
                found[pg].append((e, v - pg))
        if d == 5 or base <= v < base + 0x6000000:
            continue
        for k in range(0, 0x1000 if d <= 2 else 0x400, 8):
            w = read(mem, v + k)
            if w and (w & ~0xfff) in mem and w not in seen:
                queue.append((w, f"[{e}+{k:#x}]", d + 1))
    return found


def evaluate(mem, regs, e):
    stack = []
    i = 0
    val = None
    toks = e.replace("[", " [ ").replace("]", " ] ").replace("+", " + ").split()
    for t in toks:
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
        elif t.startswith("img"):
            val = base
        else:
            val = (val or 0) + int(t, 16)
        i += 1
    return val


mems = [memory(calls[i]) for i in want]
lines = []
found = search(*mems[0])
for pg in sorted(targets):
    if pg not in found:
        print(f"{pg:x} no path")
        continue
    stable = [(e, off) for e, off in found[pg] if all(evaluate(m, r, e) == pg + off for m, r in mems[1:])]
    e, off = (stable or found[pg])[0]
    print(f"{pg:x} {'stable' if stable else 'moves '} {off:+#x} {e}")
    if stable:
        lines.append(f"  pre s{len(lines)} {e}{-off:+#x} 0x1000\n")
(REPO / "data/engine/vehicles" / f"{name}.paths.spec").write_text("".join(lines))
