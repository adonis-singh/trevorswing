"""access_summary.py ACCESS_FILE: classify tse_ped_dump_trace --access output. Each address goes to the nearest
root object below it (ped 0x1a00, p50 0x100, col 0x400, inst 0x200, arch 0x100, bound 0x100, task 0x400) or to
.data by RVA; the rest is 'heap'. Prints, per object, the offsets read before any write in some call (the inputs)
and those only written."""
import collections, sys

SIZE = {"ped": 0x1a00, "p50": 0x100, "col": 0x400, "inst": 0x200, "arch": 0x100, "bound": 0x100, "task": 0x400}
reads = collections.defaultdict(collections.Counter)
writes = collections.defaultdict(collections.Counter)
rips = collections.defaultdict(set)
heap = collections.Counter()
heapW = collections.Counter()
heapRip = collections.defaultdict(set)
calls = 0
roots = {}
base = 0
for line in open(sys.argv[1]):
    f = line.split()
    if f[0] == "call":
        calls += 1
        kv = dict(zip(f[2::2], f[3::2]))
        base = int(kv["base"], 16)
        roots = {k: int(kv[k], 16) for k in SIZE}
        continue
    if f[0] not in ("R", "W"):
        continue
    w, a, rip = f[0] == "W", int(f[1], 16), int(f[2], 16)
    obj = None
    for k, r in roots.items():
        if r <= a < r + SIZE[k]:
            obj, off = k, a - r
            break
    if obj is None and base <= a < base + 0x6000000:
        obj, off = "data", a - base
    if obj is None:
        if w:
            heapW[a & ~0xfff] += 1
        else:
            heap[a & ~0xfff] += 1
            heapRip[a & ~0xfff].add(rip)
        continue
    (writes if w else reads)[obj][off] += 1
    rips[(obj, off)].add(rip)
print(f"{calls} calls")
for obj in list(SIZE) + ["data"]:
    r = reads[obj]
    print(f"== {obj}: {len(r)} offsets read first, {len(set(writes[obj]) - set(r))} only written first")
    print("  read: " + " ".join(f"{o:x}" for o in sorted(r)))
print(f"== heap pages outside the roots read first: {len(heap)} (only written first: {len(set(heapW) - set(heap))})")
for p, k in heap.most_common(40):
    print(f"  {p:x}: {k / calls:.1f} reads per call, rips {' '.join(f'{x:x}' for x in sorted(heapRip[p])[:8])}")
