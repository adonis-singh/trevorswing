"""Resolve Insomniac CRC32 name hashes (input actions, anim driver classes, events) to strings.

  python3 re/hashname.py build             # data/re/hashnames.tsv from exe strings + animset class/clip names
  python3 re/hashname.py <hex> [...]       # names for hashes
  python3 re/hashname.py -f <rva> [...]    # every 32-bit immediate in a function that resolves to a name

Sources: identifier-like exe strings (`data/re/strings.tsv`), animset driver class and clip names
(`data/msm2/anim/<hero>/animset_classes.json`). Hash: `assets/msm2lib/core.crc32_name`.
"""
import json
import os
import re
import sys

REPO = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
sys.path.insert(0, os.path.join(REPO, "assets"))
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))

OUT = os.path.join(REPO, "data", "re", "hashnames.tsv")


def build():
    from msm2lib.core import crc32_name
    names = set()
    with open(os.path.join(REPO, "data", "re", "strings.tsv")) as fh:
        for line in fh:
            s = line.rstrip("\n").split("\t", 2)[2]
            if len(s) < 64 and re.fullmatch(r"[A-Za-z_][A-Za-z0-9_ .-]*", s):
                names.add(s)
    for hero in ("peter", "miles"):
        p = os.path.join(REPO, "data", "msm2", "anim", hero, "animset_classes.json")
        for cls, v in json.load(open(p)).items():
            names.add(cls)
            names.update(v["clips"])
            names.update(v["classes"])
    with open(OUT, "w") as fh:
        for n in sorted(names):
            fh.write(f"{crc32_name(n):08x}\t{n}\n")
    print(f"{len(names)} names -> {OUT}")


def table():
    out = {}
    with open(OUT) as fh:
        for line in fh:
            h, n = line.rstrip("\n").split("\t", 1)
            out.setdefault(int(h, 16), []).append(n)
    return out


def func_imms(rva):
    import capstone.x86 as x86
    from msm2 import BASE, img
    import statedump
    import xref
    md = xref._disasm()
    for b, e in statedump.chunks(rva):
        for ins in md.disasm(img().bytes(b, e - b), BASE + b):
            for op in ins.operands:
                if op.type == x86.X86_OP_IMM and op.size == 4:
                    yield ins.address - BASE, op.imm & 0xffffffff


def main(argv):
    if argv[0] == "build":
        build()
        return
    t = table()
    if argv[0] == "-f":
        for a in argv[1:]:
            for at, v in func_imms(int(a, 16)):
                if v in t:
                    print(f"0x{at:x}\t0x{v:08x}\t{', '.join(t[v])}")
        return
    for a in argv:
        v = int(a, 16)
        print(f"0x{v:08x}\t{', '.join(t.get(v, ['?']))}")


if __name__ == "__main__":
    main(sys.argv[1:])
