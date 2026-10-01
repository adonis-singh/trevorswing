#!/usr/bin/env python3
"""Size of a GTA5_Enhanced call tree for machine translation (engine/tools/lift.py): follows direct calls and jumps
to other functions from the roots, and counts functions, instructions, mnemonics lift.py does not translate yet,
indirect calls (virtual / function pointer), jump tables, .data/.bss operands and import calls.

  python3 engine/tools/lift_survey.py <root rva> [...] [--stop rva,...] [--depth N]
"""
import collections
import os
import sys

sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..", "gta-re"))
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import capstone  # noqa: E402
from capstone import x86  # noqa: E402
from gta5 import BASE, img  # noqa: E402

SUPPORTED = set("""movaps movups movdqa movdqu movss mulps addps subps xorps andps orps andnps divps minps maxps pxor
cmpltps cmpleps cmpeqps unpcklps unpckhps movlhps movhlps mulss addss subss divss minss maxss cmpltss cmpless cmpeqss
sqrtss rsqrtss rcpss rsqrtps rcpps sqrtps pcmpeqd pandn pand por paddd psubd blendvps shufps blendps insertps extractps
roundss ucomiss comiss cvttss2si cvtss2si cvtsi2ss mov movzx movabs movsx movsxd lea add sub cmp and or xor test inc
dec neg not shl shr sar imul div idiv cdq push pop jmp call ret nop""".split())
JCC = {"je", "jne", "jbe", "ja", "jb", "jae", "jp", "jnp", "js", "jns", "jl", "jge", "jle", "jg"}


def main():
    args = sys.argv[1:]
    stop, depth = set(), 99
    roots = []
    k = 0
    while k < len(args):
        if args[k] == "--stop":
            stop = {int(x, 16) for x in args[k + 1].split(",")}
            k += 2
        elif args[k] == "--depth":
            depth = int(args[k + 1])
            k += 2
        else:
            roots.append(int(args[k], 16))
            k += 1
    im = img()
    md = capstone.Cs(capstone.CS_ARCH_X86, capstone.CS_MODE_64)
    md.detail = True
    seen, queue = {}, [(r, 0) for r in roots]
    unsupported, icalls, imports, globals_, jtables, leaf = (collections.Counter(), collections.Counter(),
                                                             collections.Counter(), set(), 0, 0)
    insns = 0
    while queue:
        f, d = queue.pop()
        if f in seen or f in stop:
            continue
        rng = im.func_of(f, root=False)
        if rng is None:
            seen[f] = 0
            leaf += 1
            continue
        b, e = rng
        n = 0
        for i in md.disasm(im.bytes(b, e - b), BASE + b):
            n += 1
            m = i.mnemonic
            if m.startswith("cmov") or m.startswith("set"):
                pass
            elif m not in SUPPORTED and m not in JCC and not m.startswith("nop"):
                unsupported[m] += 1
            for op in i.operands:
                if op.type == x86.X86_OP_MEM and op.mem.base == x86.X86_REG_RIP:
                    t = i.address + i.size + op.mem.disp - BASE
                    sec = im.section_of(t)
                    if m == "call":
                        imports[t] += 1
                    elif sec != ".rdata" and sec != ".text":
                        globals_.add(t)
            if m == "call":
                op = i.operands[0]
                if op.type == x86.X86_OP_IMM:
                    if d < depth:
                        queue.append((op.imm - BASE, d + 1))
                elif not (op.type == x86.X86_OP_MEM and op.mem.base == x86.X86_REG_RIP):
                    icalls[f] += 1
            elif m == "jmp":
                op = i.operands[0]
                if op.type == x86.X86_OP_IMM:
                    t = op.imm - BASE
                    if not (b <= t < e) and d < depth:
                        queue.append((t, d + 1))
                elif op.type == x86.X86_OP_MEM and op.mem.base == x86.X86_REG_RIP:
                    imports[i.address + i.size + op.mem.disp - BASE] += 1
                else:
                    jtables += 1
        seen[f] = n
        insns += n
    print(f"functions {len(seen)} (no .pdata: {leaf}), instructions {insns}, indirect calls {sum(icalls.values())} "
          f"in {len(icalls)} functions, jump tables {jtables}, .data/.bss operands {len(globals_)}, import slots {len(imports)}")
    print("unsupported mnemonics:", ", ".join(f"{m} {c}" for m, c in unsupported.most_common()))
    big = sorted(((n, f) for f, n in seen.items()), reverse=True)[:15]
    print("largest:", " ".join(f"{f:x}:{n}" for n, f in big))


if __name__ == "__main__":
    main()
