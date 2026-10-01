"""access_paths.py ACCESS_FILE [--spec]: pointer paths from the ped to every heap address the first call of the access
file read first (outside the root objects). Breadth first over 8-byte fields: an object is reached at a pointer value
p, and an address A belongs to it when p <= A < p + 0x400. --spec prints hook spec pre dumps (rcx = the ped) for
those objects and for the .data addresses read."""
import collections, sys

pages = {}
first = None
reads = []
for line in open(sys.argv[1]):
    f = line.split()
    if f[0] == "P":
        pages[int(f[1], 16)] = bytes.fromhex(f[2])
    elif f[0] == "call":
        if first is not None:
            break
        first = dict(zip(f[2::2], f[3::2]))
    elif f[0] == "R":
        reads.append((int(f[1], 16), int(f[2], 16)))
base = int(first["base"], 16)


def q(a):
    p = pages.get(a & ~0xfff)
    if p is None or (a & 0xfff) > 0xff8:
        return None
    return int.from_bytes(p[a & 0xfff:(a & 0xfff) + 8], "little")


SIZE = {"ped": 0x1a00, "p50": 0x100, "col": 0x400, "inst": 0x200, "arch": 0x100, "bound": 0x100, "task": 0x400}
roots = {k: int(first[k], 16) for k in SIZE}
inRoot = lambda a: any(r <= a < r + SIZE[k] for k, r in roots.items())
heapReads = [(a, rip) for a, rip in reads if not inRoot(a) and not (base <= a < base + 0x6000000)]
want = sorted({a for a, _ in heapReads})
rip_of = collections.defaultdict(set)
for a, rip in heapReads:
    rip_of[a].add(rip)
# BFS
seen = {roots["ped"]: "ped"}
frontier = [(roots["ped"], "ped", 0x1a00)]
paths = {}
for depth in range(5):
    nxt = []
    for o, path, size in frontier:
        for off in range(0, size, 8):
            p = q(o + off)
            if p is None or p < 0x10000 or p >= 0x7ff000000000 or (p in seen):
                continue
            if q(p) is None:
                continue
            name = f"[{path}+{off:#x}]"
            seen[p] = name
            nxt.append((p, name, 0x400))
            for a in want:
                if a not in paths and p <= a < p + 0x400:
                    paths[a] = (name, a - p)
    frontier = nxt
    if all(a in paths for a in want):
        break
by = collections.defaultdict(list)
for a in want:
    n, d = paths.get(a, ("?", a))
    by[n].append(d)
for n, ds in sorted(by.items(), key=lambda x: (len(x[0]), x[0])):
    print(f"{n}: " + " ".join(f"{d:#x}" for d in sorted(ds)))
for a in want:
    if a not in paths:
        print(f"unreached {a:x} rips {' '.join(f'{r:x}' for r in sorted(rip_of[a]))}")
if "--spec" in sys.argv:
    for n, ds in sorted(by.items(), key=lambda x: (len(x[0]), x[0])):
        if n == "?":
            continue
        label = "pp_" + n.replace("[", "").replace("]", "").replace("ped+", "").replace("+0x", "_").replace("0x", "")
        size = (max(ds) + 0x10 + 0xf) & ~0xf
        print(f"  pre {label} {n.replace('ped', 'rcx')} {size:#x}")
    data = sorted({a - base for a, _ in reads if base <= a < base + 0x6000000})
    runs = []
    for r in data:
        if runs and r - runs[-1][1] <= 0x10:
            runs[-1][1] = r
        else:
            runs.append([r, r])
    for lo, hi in runs:
        lo &= ~0xf
        print(f"  pre g{lo:x} img+{lo:#x} {((hi + 4 - lo) + 0xf) & ~0xf:#x}")
