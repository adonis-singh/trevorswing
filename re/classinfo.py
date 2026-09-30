"""Insomniac ComponentClassInfo extraction.

Each Component class has a static registration function that references the class-name string and
fills a ComponentClassInfo in .data with function pointers. Known field meanings (from HeroStateSwing
and HeroStateSwingLocal, see docs/re/swing-state-machine.md):
  +0x00 batch update A   void(Component** list, int n, float dt)   -> per-instance motion update
  +0x18 batch update B   void(Component** list, int n, float dt)   -> per-instance update
  +0x60 class-name string, +0x78 instance size, +0x80 parent ClassInfo, +0xd0 constructor
Usage:
  python3 re/classinfo.py <exact class name string> [...]
  python3 re/classinfo.py --index        # write data/re/classinfo.tsv (ClassInfo rva -> class name)
  python3 re/classinfo.py -r <rva> [...] # class name of a ClassInfo address (needs --index first)
"""
import os
import re
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import capstone.x86 as x86  # noqa: E402
from msm2 import BASE, img  # noqa: E402
import xref  # noqa: E402
from disasm import label  # noqa: E402

FIELDS = {0x00: "batchUpdateA", 0x18: "batchUpdateB", 0xd0: "construct"}


def registration(name):
    im = img()
    out = []
    for srva, _, s in xref.strings("^" + re.escape(name) + "$"):
        for p, _, _ in xref.code_refs(srva):
            f = im.func_of(p)
            if f:
                out.append(f[0])
    return sorted(set(out))


def parse(func):
    """Return [(dest_rva, value)] for rip-relative stores of lea'd addresses or immediates."""
    im = img()
    md = xref._disasm()
    regs = {}
    stores = []
    for b, e in im.chunks(func):
        for ins in md.disasm(im.bytes(b, e - b), BASE + b):
            ops = ins.operands
            if ins.mnemonic == "lea" and ops[1].type == x86.X86_OP_MEM and ops[1].mem.base == x86.X86_REG_RIP:
                regs[ops[0].reg] = ins.address + ins.size + ops[1].mem.disp - BASE
            elif ins.mnemonic == "mov" and len(ops) == 2 and ops[0].type == x86.X86_OP_MEM and \
                    ops[0].mem.base == x86.X86_REG_RIP:
                dst = ins.address + ins.size + ops[0].mem.disp - BASE
                if ops[1].type == x86.X86_OP_REG and ops[1].reg in regs:
                    stores.append((dst, regs[ops[1].reg]))
                elif ops[1].type == x86.X86_OP_IMM:
                    stores.append((dst, ("imm", ops[1].imm)))
    return stores


def classinfo_of(name, func, stores, srvas=None):
    """ClassInfo address = destination of the class-name pointer store - 0x60."""
    if srvas is None:
        srvas = {srva for srva, _, _ in xref.strings("^" + re.escape(name) + "$")}
    for d, v in stores:
        if not isinstance(v, tuple) and v in srvas:
            return d - 0x60
    return None


INDEX = os.path.join(os.path.dirname(os.path.dirname(os.path.abspath(__file__))), "data", "re", "classinfo.tsv")


def build_index():
    import rtti
    names = set()
    with open(rtti.RTTI_TSV) as fh:
        next(fh)
        for line in fh:
            names.add(line.split("\t")[7].split("::")[-1])
    by_text = {}
    with open(xref.STR_TSV) as fh:
        for line in fh:
            rva, _, text = line.rstrip("\n").split("\t", 2)
            if text in names:
                by_text.setdefault(text, set()).add(int(rva, 16))
    im = img()
    rows = []
    for name, srvas in sorted(by_text.items()):
        funcs = set()
        for srva in srvas:
            for p, _, _ in xref.code_refs(srva):
                f = im.func_of(p)
                if f:
                    funcs.add(f[0])
        for f in sorted(funcs):
            ci = classinfo_of(name, f, parse(f), srvas)
            if ci is not None:
                rows.append((ci, name, f))
    with open(INDEX, "w") as fh:
        fh.write("# classinfo_rva\tname\tregistration_fn\n")
        for ci, name, f in sorted(rows):
            fh.write(f"{ci:x}\t{name}\t{f:x}\n")
    print(f"{len(rows)} ClassInfos -> {INDEX}")


def lookup():
    out = {}
    for line in open(INDEX):
        if not line.startswith("#"):
            ci, name, _ = line.rstrip("\n").split("\t")
            out[int(ci, 16)] = name
    return out


def main():
    im = img()
    if sys.argv[1] == "--index":
        build_index()
        return
    if sys.argv[1] == "-r":
        idx = lookup()
        for a in sys.argv[2:]:
            print(f"0x{int(a, 16):x}\t{idx.get(int(a, 16), '?')}")
        return
    for name in sys.argv[1:]:
        for f in registration(name):
            stores = parse(f)
            ci = classinfo_of(name, f, stores)
            if ci is None:
                continue
            print(f"== {name}: registration fn 0x{f:x}, ClassInfo ~0x{ci:x} (VA 0x{BASE + ci:x})")
            for d, v in sorted(stores):
                if isinstance(v, tuple):
                    print(f"   [0x{d:x}] = imm 0x{v[1]:x}")
                else:
                    sec = im.section_of(v)
                    extra = f" {label(v)}" if sec == ".text" else f" ({sec} 0x{v:x})"
                    print(f"   [0x{d:x}] ={extra}")


if __name__ == "__main__":
    main()
