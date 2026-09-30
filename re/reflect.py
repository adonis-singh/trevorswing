"""Insomniac reflection (config type) descriptors: member names, offsets, types and descriptions.

Descriptor D in .data (found by scanning):
  D+0x00 name*, D+0x08 u32 type hash, D+0x14 u32 size, D+0x18 u16 member count,
  D+0x40 display name* (often the name again), then pointers to parallel per-member arrays:
  Member count 0 = dynamic array (data pointer, then u32 count at +8); shown as Type[].
  D+0x58 u32 name hash, D+0x60 name*, D+0x68 u8 type code, D+0x70 (layout varies, not used),
  D+0x80 u32 array count, D+0x88 u32 offset, D+0x90 u32 member type hash, D+0x98 description*.
Type codes: 0x08 float, 0x0d struct (member type hash = the nested type's hash), 0x10 asset
reference, 0x0a string. Type hash 0x1137bd50 = float.

  python3 re/reflect.py build                 # write data/re/reflect.tsv
  python3 re/reflect.py <type regex> [-f]     # members; -f flattens nested structs with absolute offsets
"""
import os
import re
import sys

from msm2 import BASE, DATA, img

TSV = os.path.join(DATA, "reflect.tsv")
CODES = {0x8: "float", 0xa: "string", 0x10: "asset-ref", 0xd: "struct?"}
IDENT = re.compile(r"^[A-Za-z_0-9:\[\] ]*$")
STR_TSV = os.path.join(DATA, "strings.tsv")


def _strings():
    out = {}
    with open(STR_TSV) as fh:
        for line in fh:
            rva, _, text = line.rstrip("\n").split("\t", 2)
            out[int(rva, 16)] = text
    return out


def build():
    im = img()
    strs = _strings()
    dva, dsize = im.section(".data")
    rva_, rsize = im.section(".rdata")

    def in_rdata(a):
        return rva_ <= a < rva_ + rsize

    types = []
    for d in range(dva, dva + dsize - 0xa0, 8):
        q = im.u64(d) - BASE
        if q not in strs or im.u64(d + 0x40) - BASE not in strs:
            continue
        n = im.u32(d + 0x18) & 0xffff
        arr = [im.u64(d + 0x40 + 8 * i) - BASE for i in range(12)]
        if not (1 <= n <= 4000 and all(in_rdata(arr[k]) for k in (3, 4, 5, 8, 9, 10))):
            continue
        name_ptrs = [im.u64(arr[4] + 8 * i) - BASE for i in range(n)]
        if not all(in_rdata(p) for p in name_ptrs):
            continue
        names = [im.cstr(p, 128) for p in name_ptrs]
        if not all(IDENT.match(x) for x in names):
            continue
        members = []
        for i in range(n):
            name = names[i]
            desc_p = im.u64(arr[11] + 8 * i) - BASE if in_rdata(arr[11]) else 0
            sub_p = im.u64(arr[6] + 8 * i) - BASE if in_rdata(arr[6]) else 0
            members.append(dict(
                name=name, off=im.u32(arr[9] + 4 * i), code=im.u8(arr[5] + i),
                count=im.u32(arr[8] + 4 * i), thash=im.u32(arr[10] + 4 * i),
                sub=strs.get(sub_p, ""), desc=strs.get(desc_p, "").replace("\t", " ").replace("\n", " ")))
        types.append(dict(name=strs[q], hash=im.u32(d + 8), size=im.u32(d + 0x14), desc=d, members=members))
    with open(TSV, "w") as fh:
        fh.write("# type\ttype_hash\tsize\tdescriptor\tmember\toffset\tcode\tcount\tmember_type_hash\tsubtype\tdescription\n")
        for t in types:
            for m in t["members"]:
                fh.write(f"{t['name']}\t{t['hash']:x}\t{t['size']:x}\t{t['desc']:x}\t{m['name']}\t{m['off']:x}\t"
                         f"{m['code']:x}\t{m['count']}\t{m['thash']:x}\t{m['sub']}\t{m['desc']}\n")
    print(f"{len(types)} types, {sum(len(t['members']) for t in types)} members -> {TSV}")


def load():
    types = {}
    by_hash = {}
    with open(TSV) as fh:
        next(fh)
        for line in fh:
            p = line.rstrip("\n").split("\t")
            t = types.setdefault(p[0], dict(name=p[0], hash=int(p[1], 16), size=int(p[2], 16), members=[]))
            by_hash.setdefault(t["hash"], p[0])
            t["members"].append(dict(name=p[4], off=int(p[5], 16), code=int(p[6], 16), count=int(p[7]),
                                     thash=int(p[8], 16), sub=p[9], desc=p[10]))
    return types, by_hash


def show(t, types, by_hash, flat, base=0, prefix="", depth=0):
    for m in t["members"]:
        nested = by_hash.get(m["thash"]) if m["code"] == 0xd else None
        tn = CODES.get(m["code"], f"code{m['code']:x}") if nested is None else nested
        cnt = "" if m["count"] == 1 else f"[{m['count'] or ''}]"
        print(f"  {base + m['off']:#07x}  {prefix}{m['name']}  : {tn}{cnt}   {m['desc']}")
        if flat and nested and nested in types and depth < 8 and m["count"] == 1:
            show(types[nested], types, by_hash, flat, base + m["off"], prefix + m["name"] + ".", depth + 1)


def main(argv):
    if argv[0] == "build":
        build()
        return
    types, by_hash = load()
    flat = "-f" in argv
    pat = re.compile(argv[0])
    for name, t in types.items():
        if pat.search(name):
            print(f"== {name} size {t['size']:#x} hash {t['hash']:08x}")
            show(t, types, by_hash, flat)


if __name__ == "__main__":
    main(sys.argv[1:])
