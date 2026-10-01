#!/usr/bin/env python3
"""Pointer paths to the heap pages a hook's calls read from the snapshot (tse_traffic_replay --touched), for hooks
whose calls run on different objects (one vehicle per call), so the pages differ per call; engine/tools/vehicle/
page_paths.py is the version for calls on the same objects.

  python3 engine/tools/traffic/snap_paths.py <hook> <recording> <touched file> [--calls N] [--faulted]

Memory of a call: snap.bin with the call's pre dumps over it (as the replay maps it). Per sampled call (N, default
60, spread over the calls that touched pages; --faulted: only calls that faulted), breadth first from rcx/rdx/r8/r9
at entry through the 8-byte fields at object offsets 0..0x1000 for the first two hops, 0..0x400 after (depth 4),
and from the image's .data words (depth 3, once, on the snapshot): a path reaches a target when its pointer is in
the touched page or the page before it. Paths are ranked by the touched (call, page) pairs they reach, greedily:
each printed line is the path that reaches the most pairs not reached by the lines above, with the pointer's offset
range from its page start and the first-reading instructions.
"""
import mmap
import struct
import sys
from collections import defaultdict, deque
from pathlib import Path

import numpy as np

REPO = Path(__file__).resolve().parents[3]
HOOKDEF, CALL = 1, 3
IMAGE_SIZE = 0x6000000

args = sys.argv[1:]
hook, recname, touched_path = args[:3]
n_calls = int(args[args.index("--calls") + 1]) if "--calls" in args else 60
faulted_only = "--faulted" in args

rec = REPO / "data/recordings/gta" / recname
f = (rec / "rec.bin").open("rb")
b = mmap.mmap(f.fileno(), 0, access=mmap.ACCESS_READ)
base = struct.unpack_from("<Q", b, 8)[0]

# record layout as in page_paths.py: HOOKDEF (id, name at +15), CALL (hook id, phase, dumps from +36)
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
        snap[page] = np.frombuffer(s[q + 16:q + 4112], "<u8")

targets = defaultdict(dict)  # call index -> page -> first-reading RVA
for line in Path(touched_path).read_text().splitlines():
    c, page, rip, faulted = line.split()
    if faulted_only and faulted != "1":
        continue
    targets[int(c)][int(page, 16)] = int(rip, 16)


def memory(p):
    mem = dict(snap)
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
                pg = a & ~0xFFF
                n = min(pg + 0x1000, addr + ln2) - a
                page = bytearray(mem[pg].tobytes()) if pg in mem else bytearray(0x1000)
                page[a - pg:a - pg + n] = data[a - addr:a - addr + n]
                mem[pg] = np.frombuffer(bytes(page), "<u8")
                a += n
        q += ln2
    return mem, regs


def walk(mem, roots, depth):
    """value -> shortest path expression, breadth first."""
    seen = {}
    queue = deque((v, e, 1) for v, e in roots)
    while queue:
        v, e, d = queue.popleft()
        if v in seen or v & 7 or (v & ~0xFFF) not in mem:
            continue
        seen[v] = e
        if d == depth or base <= v < base + IMAGE_SIZE:
            continue
        span = 0x1000 if d <= 2 else 0x400
        for k in range(0, span, 8):
            a = v + k
            pg = mem.get(a & ~0xFFF)
            if pg is None:
                break
            w = int(pg[(a & 0xFFF) >> 3])
            if w and not w & 7 and (w & ~0xFFF) in mem and w not in seen:
                queue.append((w, f"[{e}+{k:#x}]", d + 1))
    return seen


image_roots = []
for pg, words in snap.items():
    if base <= pg < base + IMAGE_SIZE:
        for i in np.nonzero(words)[0]:
            w = int(words[i])
            if not base <= w < base + IMAGE_SIZE:
                image_roots.append((w, f"[img+{pg + 8 * int(i) - base:#x}]"))
image_paths = walk(snap, image_roots, 3)
by_page_img = defaultdict(list)
for v, e in image_paths.items():
    for pg in (v & ~0xFFF, (v & ~0xFFF) + 0x1000):
        by_page_img[pg].append((e, v & 0xFFF))

touched_calls = sorted(targets)
step = max(1, len(touched_calls) // n_calls)
sample = touched_calls[::step][:n_calls]
reach = defaultdict(set)  # path -> {(call, page)}
offsets = defaultdict(set)
rips = defaultdict(set)
pairs = set()
for c in sample:
    mem, regs = memory(calls[c])
    paths = walk(mem, [(v, n) for n, v in regs.items()], 4)
    by_page = defaultdict(list)
    for v, e in paths.items():
        for pg in (v & ~0xFFF, (v & ~0xFFF) + 0x1000):
            by_page[pg].append((e, v & 0xFFF))
    for pg, rip in targets[c].items():
        pairs.add((c, pg))
        for e, off in by_page.get(pg, []) + by_page_img.get(pg, []):
            reach[e].add((c, pg))
            offsets[e].add(off if (pg & ~0xFFF) == pg and off else off)
            rips[e].add(rip)

print(f"{len(sample)} calls, {len(pairs)} touched (call, page) pairs, {len(reach)} paths")
left = set(pairs)
while left:
    e = max(reach, key=lambda k: len(reach[k] & left), default=None)
    if e is None or not reach[e] & left:
        break
    got = reach[e] & left
    left -= got
    offs = sorted(offsets[e])
    print(f"{len(got):5d} {e}  off {offs[0]:#x}..{offs[-1]:#x}  first readers "
          + ",".join(f"{r:x}" for r in sorted(rips[e])[:6]))
print(f"{len(left)} pairs without a path")
