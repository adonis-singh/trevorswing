"""Annotated disassembly of a function (by any RVA inside it).

Usage:
  python3 gta-re/disasm.py <rva> [<rva> ...]      # whole .pdata function(s) containing rva
  python3 gta-re/disasm.py <rva> -n 80            # first 80 instructions starting exactly at rva
  python3 gta-re/disasm.py -r <rva> <end_rva>     # raw range
  python3 gta-re/disasm.py -a <rva> [...]          # all chained .pdata chunks of the function

Annotations: our names (gta-re/names.tsv), vtable slots (Class::vf<slot>, if data/gta-re/vtables.tsv exists),
strings, float constants.
"""
import os
import re
import struct
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from gta5 import BASE, DATA, REPO, img  # noqa: E402
import xref  # noqa: E402

NAMES_TSV = os.path.join(REPO, "gta-re", "names.tsv")

_names = None


def names():
    """rva -> name. Our names first, then 'Class::vf<slot>' from vtables."""
    global _names
    if _names is None:
        _names = {}
        vt_names = {}
        vt_path = os.path.join(DATA, "vtables.tsv")
        for line in (open(vt_path).readlines()[1:] if os.path.exists(vt_path) else []):
            if True:
                vt, slot, fn, cls, off = line.rstrip("\n").split("\t")
                fn = int(fn, 16)
                vt_names.setdefault(fn, []).append(f"{cls}::vf{slot}" + (f"@{off}" if off != "0" else ""))
        for fn, l in vt_names.items():
            _names[fn] = l[0] if len(l) == 1 else f"{l[0]} (+{len(l) - 1} more)"
        if os.path.exists(NAMES_TSV):
            with open(NAMES_TSV) as f:
                for line in f:
                    if line.startswith("#") or not line.strip():
                        continue
                    rva, name = line.rstrip("\n").split("\t")[:2]
                    _names[int(rva, 16)] = name
    return _names


def label(rva):
    n = names().get(rva)
    return f"{n} (0x{rva:x})" if n else f"fn_{rva:x}"


def annotate(ins):
    import capstone.x86 as x86
    im = img()
    notes = []
    for op in ins.operands:
        if op.type == x86.X86_OP_MEM and op.mem.base == x86.X86_REG_RIP:
            t = ins.address + ins.size + op.mem.disp - BASE
            sec = im.section_of(t)
            if t in names():
                notes.append(label(t))
            elif sec in (".rdata", ".data", "_RDATA"):
                s = im.cstr(t, 120)
                if len(s) >= 3 and all(32 <= ord(c) < 127 for c in s):
                    notes.append(repr(s))
                else:
                    raw = im.bytes(t, 16)
                    f = struct.unpack("<4f", raw)
                    q = im.u64(t)
                    if BASE <= q < BASE + len(im.mem) and (q - BASE) in names():
                        notes.append("-> " + label(q - BASE))
                    elif op.size in (4, 16, 32) or ins.mnemonic.endswith(("ss", "ps")):
                        notes.append(f"{sec}:0x{t:x} f32{[float(f'{x:.6g}') for x in f]}")
                    elif ins.mnemonic.endswith(("sd", "pd")):
                        notes.append(f"{sec}:0x{t:x} f64 {struct.unpack('<d', raw[:8])[0]:.9g}")
                    else:
                        notes.append(f"{sec}:0x{t:x}")
        elif op.type == x86.X86_OP_IMM and ins.mnemonic in ("call", "jmp") or \
                (op.type == x86.X86_OP_IMM and ins.mnemonic.startswith("j")):
            t = op.imm - BASE
            if ins.mnemonic == "call" or t in names():
                notes.append(label(t))
    return "  ; " + ", ".join(notes) if notes else ""


def dis_range(start, end, limit=None):
    md = xref._disasm()
    im = img()
    n = 0
    for ins in md.disasm(im.bytes(start, end - start), BASE + start):
        print(f"  {ins.address - BASE:8x}: {ins.bytes.hex():<24} {ins.mnemonic} {ins.op_str}{annotate(ins)}")
        n += 1
        if limit and n >= limit:
            break


def dis_leaf(start):
    """Leaf function without .pdata: disassemble until int3 padding or the next .pdata range."""
    import numpy as np
    im = img()
    nxt = int(im.pdata[np.searchsorted(im._pbegin, start, side="right"), 0])
    for ins in xref._disasm().disasm(im.bytes(start, nxt - start), BASE + start):
        if ins.mnemonic == "int3":
            break
        print(f"  {ins.address - BASE:8x}: {ins.bytes.hex():<24} {ins.mnemonic} {ins.op_str}{annotate(ins)}")


def main():
    im = img()
    args = sys.argv[1:]
    if args[0] == "-r":
        dis_range(int(args[1], 16), int(args[2], 16))
        return
    if args[0] == "-a":
        for a in args[1:]:
            r = int(a, 16)
            print(f"== {label(im.func_of(r)[0])} (all chunks)")
            for b, e in im.chunks(r):
                print(f" -- chunk 0x{b:x}-0x{e:x}")
                dis_range(b, e)
        return
    if len(args) >= 3 and args[1] == "-n":
        s = int(args[0], 16)
        dis_range(s, s + 16 * int(args[2]), int(args[2]))
        return
    for a in args:
        r = int(a, 16)
        root = im.func_of(r)
        own = im.func_of(r, root=False)
        if root is None:
            print(f"== {label(r)} (leaf, no .pdata) VA 0x{BASE + r:x}")
            dis_leaf(r)
            continue
        print(f"== {label(root[0])} range 0x{own[0]:x}-0x{own[1]:x} (VA 0x{BASE + own[0]:x})")
        dis_range(*own)


if __name__ == "__main__":
    main()
