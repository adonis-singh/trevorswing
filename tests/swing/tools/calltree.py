#!/usr/bin/env python3
"""Recursive-descent call tree of a function in Spider-Man2.exe, for planning oracle stubs.

  calltree.py <rva> [--stop rva,rva,...] [--depth N]

Prints each reachable function once with: size in bytes, direct callees, indirect calls (call [reg+x]),
IAT calls, gs: uses. Functions in --stop are listed but not descended into.
"""
import argparse
import os
import sys

sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), "../../../re"))
import capstone  # noqa: E402
from capstone import x86  # noqa: E402
from msm2 import BASE, img  # noqa: E402

im = img()
md = capstone.Cs(capstone.CS_ARCH_X86, capstone.CS_MODE_64)
md.detail = True


def iat_name(rva):
    return None


def walk(start):
    """Recursive descent within one function. Returns dict of info."""
    seen = {}
    todo = [start]
    calls, icalls, iat, gs, tails = set(), [], [], [], set()
    while todo:
        a = todo.pop()
        while a not in seen:
            code = im.bytes(a, 16)
            ins = next(md.disasm(code, BASE + a), None)
            if ins is None:
                break
            seen[a] = ins
            nxt = a + ins.size
            m = ins.mnemonic
            if "gs" in ins.op_str:
                gs.append((a, ins.mnemonic + " " + ins.op_str))
            if m == "call":
                op = ins.operands[0]
                if op.type == x86.X86_OP_IMM:
                    calls.add(op.imm - BASE)
                elif op.type == x86.X86_OP_MEM and op.mem.base == x86.X86_REG_RIP:
                    iat.append((a, nxt + op.mem.disp))
                else:
                    icalls.append((a, ins.op_str))
            elif m == "jmp":
                op = ins.operands[0]
                if op.type == x86.X86_OP_IMM:
                    t = op.imm - BASE
                    f = im.func_of(t)
                    if f and f[0] == t and t != start:
                        tails.add(t)
                    else:
                        todo.append(t)
                elif op.type == x86.X86_OP_MEM and op.mem.base == x86.X86_REG_RIP:
                    iat.append((a, nxt + op.mem.disp))
                else:
                    icalls.append((a, "jmp " + ins.op_str))
                break
            elif m.startswith("j"):
                todo.append(ins.operands[0].imm - BASE)
            elif m in ("ret", "int3", "ud2"):
                break
            a = nxt
    size = sum(i.size for i in seen.values())
    return dict(size=size, calls=calls | tails, icalls=icalls, iat=iat, gs=gs)


def thunk_target(rva):
    ins = next(md.disasm(im.bytes(rva, 16), BASE + rva), None)
    if ins and ins.mnemonic == "jmp" and ins.operands[0].type == x86.X86_OP_MEM:
        return rva + ins.size + ins.operands[0].mem.disp
    return None


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("rva")
    ap.add_argument("--stop", default="")
    ap.add_argument("--depth", type=int, default=99)
    a = ap.parse_args()
    stop = {int(x, 16) for x in a.stop.split(",") if x}
    root = int(a.rva, 16)
    order, info, depth = [], {}, {root: 0}
    q = [root]
    while q:
        f = q.pop(0)
        if f in info:
            continue
        th = thunk_target(f)
        if th is not None:
            info[f] = dict(size=0, calls=set(), icalls=[], iat=[(f, th)], gs=[])
            order.append(f)
            continue
        info[f] = walk(f)
        order.append(f)
        if f in stop or depth[f] >= a.depth:
            info[f]["stopped"] = True
            continue
        for c in sorted(info[f]["calls"]):
            if c not in depth:
                depth[c] = depth[f] + 1
                q.append(c)
    import disasm
    for f in order:
        i = info[f]
        s = " STOP" if i.get("stopped") else ""
        print(f"{disasm.label(f)} size={i['size']} d={depth[f]}{s}")
        if i["calls"] and not i.get("stopped"):
            print("   calls: " + " ".join(f"{c:x}" for c in sorted(i["calls"])))
        for x, t in i["icalls"]:
            print(f"   indirect @{x:x}: {t}")
        for x, t in i["iat"]:
            print(f"   IAT @{x:x}: slot {t:x}")
        for x, t in i["gs"]:
            print(f"   GS @{x:x}: {t}")


if __name__ == "__main__":
    main()
