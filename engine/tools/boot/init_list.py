"""The functions GTA's static initializers push onto the list [0x4152180] (nodes {function, next} in .data, called
in turn and the list cleared by 0xac1fb0 in GTA's init 0x509bf0): one hex RVA per function, in table order.
Usage: init_list.py <initializer RVA> ...
Each initializer pushes `lea r, [node]; mov [head], r` and stores `lea r, [fn]; mov [node], r`, the store before or
after the push; the scan follows lea constants through registers (within each run of contiguous instructions) and
rip-relative stores."""
import os
import sys

sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), ".."))
import capstone  # noqa: E402
from capstone import x86  # noqa: E402
from lift import BASE, function_insns, img  # noqa: E402

HEAD = 0x4152180

im = img()
md = capstone.Cs(capstone.CS_ARCH_X86, capstone.CS_MODE_64)
md.detail = True
out = []
for init in (int(a, 16) for a in sys.argv[1:]):
    insns = function_insns(im, md, init, open_sites=True)[0]
    regs, mem, nodes, prev = {}, {}, [], None
    for i in insns:
        if prev is not None and prev.address + prev.size != i.address:
            regs = {}
        prev = i
        ops = i.operands
        rip = [o for o in ops if o.type == x86.X86_OP_MEM and o.mem.base == x86.X86_REG_RIP]
        if i.mnemonic == "lea" and rip:
            regs[ops[0].reg] = i.address + i.size + rip[0].mem.disp - BASE
            continue
        if i.mnemonic == "mov" and len(ops) == 2 and ops[0].type == x86.X86_OP_MEM and rip and ops[1].type == x86.X86_OP_REG:
            dst = i.address + i.size + rip[0].mem.disp - BASE
            val = regs.get(ops[1].reg)
            if dst == HEAD:
                if val is None:
                    raise SystemExit(f"0x{i.address - BASE:x}: push onto [0x{HEAD:x}] of an unknown node")
                nodes.append((i.address - BASE, val))
            elif val is not None:
                mem[dst] = val
            continue
        for r in i.regs_access()[1]:
            regs.pop(r, None)
    for a, node in nodes:
        fn = mem.get(node)
        if fn is None or im.section_of(fn) != ".text":
            raise SystemExit(f"0x{a:x}: node 0x{node:x} pushed without a function")
        out.append(fn)
print(" ".join(f"{f:x}" for f in out))
