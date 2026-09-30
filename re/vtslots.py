"""Resolve vtable byte offsets of a class to functions and summarize what each references.

  python3 re/vtslots.py <class regex> <offset> [<offset> ...]    # offsets in hex bytes, e.g. 5c8 4a0

For each slot: the function, the ClassInfo names it references (needs `classinfo.py --index`), the strings
it references, and its size. Direct callees are followed one level for ClassInfo references.
"""
import os
import re
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import capstone.x86 as x86  # noqa: E402
from msm2 import BASE, img  # noqa: E402
import classinfo  # noqa: E402
import rtti  # noqa: E402
import xref  # noqa: E402


def rip_targets(func):
    im = img()
    md = xref._disasm()
    out = []
    for b, e in im.chunks(func):
        for ins in md.disasm(im.bytes(b, e - b), BASE + b):
            for op in ins.operands:
                if op.type == x86.X86_OP_MEM and op.mem.base == x86.X86_REG_RIP:
                    out.append(ins.address + ins.size + op.mem.disp - BASE)
    return out


def summarize(func, cis, strs):
    names = []
    texts = []
    for t in rip_targets(func):
        if t in cis:
            names.append(cis[t])
        elif t in strs:
            texts.append(strs[t])
    return names, texts


def main(argv):
    im = img()
    cis = classinfo.lookup()
    strs = {}
    with open(xref.STR_TSV) as fh:
        for line in fh:
            rva, _, text = line.rstrip("\n").split("\t", 2)
            strs[int(rva, 16)] = text
    rows = [r for r in rtti.load() if r["offset"] == 0 and re.search(argv[0], r["dem"])]
    cls, vt = rows[0]["dem"], rows[0]["vt"]
    print(f"== {cls} vtable 0x{vt:x}")
    for a in argv[1:]:
        off = int(a, 16)
        fn = im.u64(vt + off) - BASE
        f = im.func_of(fn)
        size = f[1] - f[0] if f else 0
        names, texts = summarize(fn, cis, strs)
        sub = []
        for _, t, _ in xref.callees(fn):
            n2, _ = summarize(t, cis, strs)
            sub += n2
        print(f"+0x{off:x} (slot {off // 8}) fn 0x{fn:x} size {size}")
        if names:
            print(f"    ClassInfo: {', '.join(dict.fromkeys(names))}")
        if sub:
            print(f"    callees' ClassInfo: {', '.join(dict.fromkeys(sub))}")
        if texts:
            print(f"    strings: {', '.join(repr(t) for t in dict.fromkeys(texts))}")


if __name__ == "__main__":
    main(sys.argv[1:])
