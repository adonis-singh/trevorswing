"""Enum value tables of Spider-Man2.exe for config values stored by name (assets, node graphs), by enum type hash (the
member type hash of enum members in data/re/reflect.tsv), as the config loader 0x30a3510 converts them.

  python3 re/enums.py build        # write data/re/enums.tsv (needs data/re/reflect.tsv)

A reflect descriptor's per-member type-info array ([D+0x50], reflect.py's arr[2]) points, for enum members (code 0xb)
and flag members (code 0xc), at the enum's descriptor:
  plain (0xb)  the link points at a pointer to the enum descriptor E (0x30a3510: **(info + 8 i)): u32 type hash at E+8,
               u32 count at E+0xc, name crc32s at [E+0x20], name pointers at [E+0x28]; the loader's value is the index
               of the name's crc32 (0x30bcfd0), 0xffffffff for a name not in the enum.
  flags (0xc)  the link points at F: u32 count at F+0, u32 bit values at [F+0x18], name pointers at [F+0x20], name crc32s at [F+0x28];
               the loader ORs the values of the names it finds (0x30bd4f0) and ignores the others.
Rows: kind, enum type hash, index, name, value.
"""
import os
import struct
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from msm2 import BASE, DATA, img  # noqa: E402

TSV = os.path.join(DATA, "enums.tsv")


def rva(va):
    if not BASE < va < BASE + 0x10000000:
        raise ValueError(f"{va:#x} is not in the image")
    return va - BASE


def build():
    im = img()
    members = {}  # descriptor rva -> [(code, type hash)] in member order
    with open(os.path.join(DATA, "reflect.tsv")) as fh:
        for line in fh:
            if line.startswith("#"):
                continue
            f = line.rstrip("\n").split("\t")
            members.setdefault(int(f[3], 16), []).append((int(f[6], 16), int(f[8], 16)))
    rows, skipped = set(), 0
    for d, ms in members.items():
        info = im.u64(d + 0x50) - BASE
        if not 0 < info < 0x10000000:
            skipped += 1
            continue
        for i, (code, thash) in enumerate(ms):
            if code not in (0xB, 0xC):
                continue
            e = im.u64(info + 8 * i) - BASE
            if not 0 < e < 0x10000000:
                skipped += 1
                continue
            try:
                if code == 0xB:
                    d = rva(im.u64(e))
                    cnt = im.u32(d + 0xC)
                    names = [im.cstr(rva(im.u64(rva(im.u64(d + 0x28)) + 8 * k)), 128) for k in range(cnt)]
                    rows |= {("plain", thash, k, n, k) for k, n in enumerate(names)}
                else:
                    cnt = im.u32(e)
                    vals = [im.u32(rva(im.u64(e + 0x18)) + 4 * k) for k in range(cnt)]
                    names = [im.cstr(rva(im.u64(rva(im.u64(e + 0x20)) + 8 * k)), 128) for k in range(cnt)]
                    rows |= {("flags", thash, k, n, v) for k, (n, v) in enumerate(zip(names, vals))}
            except ValueError:
                skipped += 1
    with open(TSV, "w") as fh:
        fh.write("# kind\ttype_hash\tindex\tname\tvalue\n")
        for k, h, i, n, v in sorted(rows):
            fh.write(f"{k}\t{h:x}\t{i}\t{n}\t{v}\n")
    print(f"{len(rows)} rows -> {TSV}, {skipped} members or types without type info")


if __name__ == "__main__":
    if sys.argv[1:] == ["build"]:
        build()
    else:
        sys.exit(__doc__)
