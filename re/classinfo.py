"""Insomniac ComponentClassInfo extraction.

Each Component class has a static registration function that references the class-name string and
fills a ComponentClassInfo in .data with function pointers. Known field meanings (from HeroStateSwing
and HeroStateSwingLocal, see docs/re/swing-state-machine.md):
  +0x00 batch update A   void(Component** list, int n, float dt)   -> per-instance motion update
  +0x18 batch update B   void(Component** list, int n, float dt)   -> per-instance update
  +0x60 class-name string, +0x78 instance size, +0x80 parent ClassInfo, +0xd0 constructor
Usage:
  python3 re/classinfo.py <exact class name string> [...]
"""
import os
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
    for srva, _, s in xref.strings("^" + name + "$"):
        for p, _, _ in xref.code_refs(srva):
            f = im.func_of(p)
            if f:
                out.append(f[0])
    return sorted(set(out))


def parse(func):
    """Return {classinfo_rva: {offset: value}} for stores of code pointers / immediates."""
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


def main():
    im = img()
    for name in sys.argv[1:]:
        for f in registration(name):
            stores = parse(f)
            ptrs = [(d, v) for d, v in stores if not isinstance(v, tuple) and im.section_of(v) == ".text"]
            if not ptrs:
                continue
            ci = min(d for d, _ in ptrs)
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
