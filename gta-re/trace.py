#!/usr/bin/env python3
"""Deobfuscating disassembler for GTA5_Enhanced.exe: follows the protection's jmp-chained code chunks.

Many functions (all native handlers, and code the protection moved into the second .text) are split into chunks
joined by unconditional `jmp rel32`, and return with `lea rsp,[rsp+8]; jmp qword ptr [rsp-8]` instead of `ret`.
This tool walks a function from its entry: unconditional jmps are followed inline (printed as `-> target`),
conditional branch targets are queued as new blocks, calls are annotated and not followed. Output is one
listing of basic blocks in discovery order.

  python3 gta-re/trace.py <rva> [-n max_instructions] [--calls]     (--calls: also trace direct call targets, depth 1)
"""
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from gta5 import BASE, img  # noqa: E402
import disasm  # noqa: E402
import xref  # noqa: E402


def insn(rva):
    return next(xref._disasm().disasm(img().bytes(rva, 16), BASE + rva), None)


def is_fake_ret(i, rva):
    """lea rsp,[rsp+8] followed by jmp [rsp-8]."""
    if i.mnemonic != "lea" or i.op_str != "rsp, [rsp + 8]":
        return False
    j = insn(rva + i.size)
    return j is not None and j.mnemonic == "jmp" and j.op_str == "qword ptr [rsp - 8]"


def push_xchg_jump(i, rva):
    """push R; lea R,[rip+d]; xchg qword ptr [rsp],R; ret (or the lea/jmp fake ret)  ==  jmp rip+d (R preserved).
    Returns the target or None."""
    if i.mnemonic != "push" or len(i.operands) != 1 or i.operands[0].type != 1:  # reg
        return None
    reg = i.reg_name(i.operands[0].reg)
    lea = insn(rva + i.size)
    if lea is None or lea.mnemonic != "lea" or not lea.op_str.startswith(reg + ", [rip"):
        return None
    xchg = insn(lea.address - BASE + lea.size)
    if xchg is None or xchg.mnemonic != "xchg" or xchg.op_str != f"qword ptr [rsp], {reg}":
        return None
    after = xchg.address - BASE + xchg.size
    ret = insn(after)
    if ret is None or not (ret.mnemonic == "ret" or is_fake_ret(ret, after)):
        return None
    return lea.address + lea.size + lea.operands[1].mem.disp - BASE


def trace(entry, limit=4000):
    """Returns [(block_start, [(rva, text), ...]), ...] and the set of direct call targets."""
    blocks, queue, seen, calls = [], [entry], set(), set()
    n = 0
    while queue and n < limit:
        start = queue.pop(0)
        if start in seen:
            continue
        lines = []
        rva = start
        while n < limit:
            if rva in seen:
                lines.append((rva, f"-> joins block 0x{rva:x}"))
                break
            seen.add(rva)
            i = insn(rva)
            if i is None:
                lines.append((rva, "<undecodable>"))
                break
            n += 1
            if is_fake_ret(i, rva):
                lines.append((rva, "ret  (lea rsp,[rsp+8]; jmp [rsp-8])"))
                break
            pj = push_xchg_jump(i, rva)
            if pj is not None:
                lines.append((rva, f"-> 0x{pj:x}  (push/lea/xchg/ret)"))
                rva = pj
                continue
            if i.mnemonic == "jmp" and i.operands and i.operands[0].type == 2:  # imm
                t = i.operands[0].imm - BASE
                lines.append((rva, f"-> 0x{t:x}"))
                rva = t
                continue
            lines.append((rva, f"{i.bytes.hex():<24} {i.mnemonic} {i.op_str}{disasm.annotate(i)}"))
            if i.mnemonic in ("ret", "int3", "ud2") or (i.mnemonic == "jmp"):
                break
            if i.mnemonic.startswith("j") and i.operands and i.operands[0].type == 2:
                queue.append(i.operands[0].imm - BASE)
            if i.mnemonic == "call" and i.operands and i.operands[0].type == 2:
                calls.add(i.operands[0].imm - BASE)
            rva += i.size
        blocks.append((start, lines))
    return blocks, calls


def show(entry, limit):
    blocks, calls = trace(entry, limit)
    print(f"== trace {disasm.label(entry)}")
    for start, lines in blocks:
        print(f" -- block 0x{start:x}")
        for rva, text in lines:
            print(f"  {rva:8x}: {text}")
    return calls


def main():
    args = sys.argv[1:]
    limit = 4000
    if "-n" in args:
        k = args.index("-n")
        limit = int(args[k + 1])
        del args[k:k + 2]
    follow = "--calls" in args
    args = [a for a in args if a != "--calls"]
    for a in args:
        calls = show(int(a, 16), limit)
        if follow:
            for c in sorted(calls):
                show(c, limit)


if __name__ == "__main__":
    main()
