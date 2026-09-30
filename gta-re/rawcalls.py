"""Raw E8/E9 rel32 call/jmp sites to arbitrary targets, including leaf functions and import thunks that
have no .pdata entry (xref.py callers only indexes .pdata starts).

  python3 gta-re/rawcalls.py <target_rva> [...]            # sites and containing functions
  python3 gta-re/rawcalls.py -m                            # UCRT math import thunks and their caller counts
"""
import os
import sys

import numpy as np

from gta5 import img

def _targets():
    srcs, tgts = [], []
    for va, size in img().all_sections(".text"):
        buf = np.frombuffer(img().bytes(va, size), dtype=np.uint8)
        op = np.nonzero((buf[:-5] == 0xE8) | (buf[:-5] == 0xE9))[0]
        rel = (buf[op + 1].astype(np.int64) | (buf[op + 2].astype(np.int64) << 8)
               | (buf[op + 3].astype(np.int64) << 16) | (buf[op + 4].astype(np.int64) << 24))
        rel = np.where(rel >= 2**31, rel - 2**32, rel)
        srcs.append(op + va)
        tgts.append(op + va + 5 + rel)
    return np.concatenate(srcs), np.concatenate(tgts)


def sites_to(targets):
    src, tgt = _targets()
    return {t: src[tgt == t].tolist() for t in targets}


def math_thunks():
    import pefile
    from gta5 import BASE, DATA
    pe = pefile.PE(img().path, fast_load=True)
    pe.parse_data_directories(directories=[pefile.DIRECTORY_ENTRY["IMAGE_DIRECTORY_ENTRY_IMPORT"]])
    iat = {}
    for e in pe.DIRECTORY_ENTRY_IMPORT:
        if b"crt-math" in e.dll:
            iat.update({i.address - BASE: i.name.decode() for i in e.imports if i.name})
    rr = np.load(os.path.join(DATA, "riprel.npz"))
    out = {}
    for a, name in iat.items():
        for p in rr["pos"][rr["tgt"] == a].tolist():
            if img().bytes(p - 2, 2) == b"\xff\x25":
                out[p - 2] = name
    return out


def main(argv):
    im = img()
    if argv and argv[0] == "-m":
        th = math_thunks()
        res = sites_to(list(th))
        for t, name in sorted(th.items(), key=lambda kv: kv[1]):
            print(f"{name:10s} thunk 0x{t:x}  {len(res[t])} call sites")
        return
    res = sites_to([int(a, 16) for a in argv])
    for t, sites in res.items():
        print(f"== 0x{t:x}: {len(sites)} sites")
        for s in sites:
            f = im.func_of(s)
            print(f"  0x{s:x} in fn_{f[0]:x}" if f else f"  0x{s:x} (no .pdata)")


if __name__ == "__main__":
    main(sys.argv[1:])
