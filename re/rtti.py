"""MSVC x64 RTTI index: type descriptors -> complete object locators -> vtables.

Usage:
  python3 re/rtti.py build                 # scan image, write data/re/rtti.tsv and data/re/vtables.tsv
  python3 re/rtti.py find <regex>          # list classes whose mangled/demangled name matches
  python3 re/rtti.py vt <regex> [-n N]     # print vtables (slot, function RVA) of matching classes
  python3 re/rtti.py bases <regex>         # print base class list of matching classes

Layouts (x64, all "rva" fields are image-relative int32):
  TypeDescriptor           { u64 pVFTable; u64 spare; char name[] }
  CompleteObjectLocator    { u32 sig=1; u32 offset; u32 cdOffset; rva pTD; rva pCHD; rva pSelf }
  ClassHierarchyDescriptor { u32 sig; u32 attr; u32 numBases; rva pBaseArray }
  BaseClassDescriptor      { rva pTD; u32 numContained; i32 mdisp, pdisp, vdisp; u32 attr; rva pCHD }
  vtable[-1] = absolute pointer to the COL.
"""
import os
import re
import sys

import numpy as np

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from msm2 import BASE, DATA, img  # noqa: E402

RTTI_TSV = os.path.join(DATA, "rtti.tsv")
VT_TSV = os.path.join(DATA, "vtables.tsv")


def demangle_td(name):
    """'.?AVFoo@Bar@@' -> 'Bar::Foo' (good enough for plain and nested class names)."""
    s = name
    if s.startswith(".?AV") or s.startswith(".?AU"):
        s = s[4:]
    if s.endswith("@@"):
        s = s[:-2]
    if "?$" in s or "?" in s:
        return name  # templates etc.: keep mangled
    return "::".join(reversed(s.split("@")))


def build():
    im = img()
    mem = np.asarray(im.mem)
    # 1. Type descriptors: ".?AV"/".?AU" strings; TD begins 16 bytes before.
    tds = {}
    for sec in (".data", ".rdata"):
        va, vs = im.section(sec)
        blob = im.bytes(va, vs)
        for m in re.finditer(rb"\.\?A[VU][\x21-\x7e]+?@@\x00", blob):
            srva = va + m.start()
            tds[srva - 16] = m.group()[:-1].decode()
    print("type descriptors", len(tds))

    # 2. COLs: u32 sig==1 at 4-aligned rva with pSelf == own rva, in .rdata.
    va, vs = im.section(".rdata")
    u = np.frombuffer(im.bytes(va, vs - vs % 4), dtype="<u4")
    idx = np.nonzero(u[:-6] == 1)[0]
    self_ok = u[idx + 5] == (va + idx * 4)
    cols = va + idx[self_ok] * 4
    td_set = np.array(sorted(tds), dtype=np.int64)
    col_td = u[(cols - va) // 4 + 3].astype(np.int64)
    good = np.isin(col_td, td_set)
    cols = cols[good]
    print("COLs", len(cols))

    # 3. vtables: 8-aligned qwords in .rdata equal to BASE+col.
    q = np.frombuffer(im.bytes(va, vs - vs % 8), dtype="<u8")
    col_abs = (cols.astype(np.uint64) + np.uint64(BASE))
    hit = np.nonzero(np.isin(q, col_abs))[0]
    text_va, text_vs = im.section(".text")
    lo, hi = np.uint64(BASE + text_va), np.uint64(BASE + text_va + text_vs)
    col_to_vt = {}
    for h in hit:
        col = int(q[h]) - BASE
        vt = va + (h + 1) * 8
        n = 0
        while h + 1 + n < len(q) and lo <= q[h + 1 + n] < hi:
            n += 1
        col_to_vt.setdefault(col, []).append((vt, n))

    with open(RTTI_TSV, "w") as f, open(VT_TSV, "w") as g:
        f.write("col_rva\ttd_rva\toffset\tchd_rva\tvtable_rva\tnslots\tname\tdemangled\tbases\n")
        g.write("vtable_rva\tslot\tfunc_rva\tclass\toffset\n")
        for col in cols:
            col = int(col)
            off = im.u32(col + 4)
            td = im.u32(col + 12)
            chd = im.u32(col + 16)
            name = tds[td]
            nb = im.u32(chd + 8)
            barr = im.u32(chd + 12)
            bases = []
            for i in range(min(nb, 256)):
                bcd = im.u32(barr + 4 * i)
                btd = im.u32(bcd)
                mdisp = im.i32(bcd + 8)
                bases.append(f"{demangle_td(tds.get(btd, '?'))}@{mdisp}")
            for vt, n in col_to_vt.get(col, [(0, 0)]):
                f.write(f"{col:x}\t{td:x}\t{off}\t{chd:x}\t{vt:x}\t{n}\t{name}\t{demangle_td(name)}\t"
                        f"{';'.join(bases)}\n")
                for s in range(n):
                    fn = im.u64(vt + 8 * s) - BASE
                    g.write(f"{vt:x}\t{s}\t{fn:x}\t{demangle_td(name)}\t{off}\n")
    print("wrote", RTTI_TSV, VT_TSV)


def load():
    rows = []
    with open(RTTI_TSV) as f:
        next(f)
        for line in f:
            p = line.rstrip("\n").split("\t")
            rows.append(dict(col=int(p[0], 16), td=int(p[1], 16), offset=int(p[2]), chd=int(p[3], 16),
                             vt=int(p[4], 16), nslots=int(p[5]), name=p[6], dem=p[7],
                             bases=p[8].split(";") if p[8] else []))
    return rows


def vtable(vt, n):
    im = img()
    return [im.u64(vt + 8 * s) - BASE for s in range(n)]


def main():
    cmd = sys.argv[1]
    if cmd == "build":
        build()
        return
    pat = re.compile(sys.argv[2])
    rows = [r for r in load() if pat.search(r["dem"]) or pat.search(r["name"])]
    if cmd == "find":
        for r in rows:
            print(f"{r['dem']}\tcol={r['col']:x}\toff={r['offset']}\tvt={r['vt']:x}\tn={r['nslots']}")
    elif cmd == "vt":
        nmax = int(sys.argv[4]) if len(sys.argv) > 4 and sys.argv[3] == "-n" else 10**9
        for r in rows:
            print(f"== {r['dem']} off={r['offset']} vt=0x{r['vt']:x} (VA 0x{BASE + r['vt']:x}) n={r['nslots']}")
            for s, fn in enumerate(vtable(r["vt"], min(r["nslots"], nmax))):
                print(f"  [{s:3d}] +0x{8 * s:03x}  0x{fn:x}")
    elif cmd == "bases":
        for r in rows:
            print(f"{r['dem']} off={r['offset']}: {' <- '.join(r['bases'])}")


def cmp_main(classes):
    """Side-by-side vtables of exact class names (offset-0 vtable); '.' = same as left column."""
    byname = {r["dem"]: r for r in load() if r["offset"] == 0}
    cols = [byname[c] for c in classes]
    vts = [vtable(r["vt"], r["nslots"]) for r in cols]
    n = max(len(v) for v in vts)
    print("slot  " + "  ".join(f"{c[-24:]:>24}" for c in classes))
    for s in range(n):
        cells = []
        for k, v in enumerate(vts):
            if s >= len(v):
                cells.append(f"{'':>24}")
            elif k > 0 and s < len(vts[k - 1]) and vts[k - 1][s] == v[s]:
                cells.append(f"{'.':>24}")
            else:
                cells.append(f"{v[s]:>24x}")
        print(f"{s:4d}  " + "  ".join(cells))


if __name__ == "__main__" and sys.argv[1] == "cmp":
    cmp_main(sys.argv[2:])
    sys.exit(0)


if __name__ == "__main__":
    main()
