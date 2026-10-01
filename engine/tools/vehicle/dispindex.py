"""Per-function index of [reg + disp] memory displacements in GTA5_Enhanced (runtime dump), for locating code by
the struct fields it touches.

  python3 engine/tools/vehicle/dispindex.py build                 # data/engine/vehicles/dispindex.pkl (~minutes)
  python3 engine/tools/vehicle/dispindex.py query <d1,d2,...> [min] # functions using at least min (default all) of them
Functions are .pdata roots (chained chunks merged). Reads ('r') and writes ('w') are kept apart.
"""
import os
import pickle
import sys

sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..", "..", "gta-re"))
import capstone  # noqa: E402
import capstone.x86 as x86  # noqa: E402
from gta5 import BASE, img  # noqa: E402

OUT = "data/engine/vehicles/dispindex.pkl"


def _scan(rows):
    im = img()
    md = capstone.Cs(capstone.CS_ARCH_X86, capstone.CS_MODE_64)
    md.detail = True
    idx = {}
    for b, e in rows:
        try:
            root = im.func_of(b)[0]
        except Exception:
            root = b
        d = idx.setdefault(root, {})
        for ins in md.disasm(im.bytes(b, e - b), BASE + b):
            for j, op in enumerate(ins.operands):
                if op.type == x86.X86_OP_MEM and op.mem.base not in (0, x86.X86_REG_RIP, x86.X86_REG_RSP) and op.mem.disp > 0:
                    d.setdefault(op.mem.disp, set()).add("w" if j == 0 and op.access & 2 else "r")
    return idx


def build():
    from multiprocessing import Pool
    p = img().pdata
    rows = [(int(b), int(e)) for b, e, _ in p]
    parts = [rows[i::24] for i in range(24)]
    idx = {}
    with Pool(24) as pool:
        for part in pool.imap_unordered(_scan, parts):
            for f, d in part.items():
                t = idx.setdefault(f, {})
                for k, v in d.items():
                    t.setdefault(k, set()).update(v)
    pickle.dump(idx, open(OUT, "wb"))


def query(disps, need):
    idx = pickle.load(open(OUT, "rb"))
    rows = []
    for f, d in idx.items():
        hit = [x for x in disps if x in d]
        if len(hit) >= need:
            rows.append((len(hit), f, hit, d))
    for n, f, hit, d in sorted(rows, key=lambda r: -r[0]):
        print(f"{f:#x}\t{n}\t" + " ".join(f"{x:#x}{''.join(sorted(d[x]))}" for x in hit))


if __name__ == "__main__":
    if sys.argv[1] == "build":
        build()
    else:
        ds = [int(x, 16) for x in sys.argv[2].split(",")]
        query(ds, int(sys.argv[3]) if len(sys.argv) > 3 else len(ds))
