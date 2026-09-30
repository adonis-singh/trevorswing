#!/usr/bin/env python3
"""Symbolic execution of straight-line scalar/packed float code in Spider-Man2.exe, for bit-exact porting.

Walks the instructions in [start, end) in address order (jumps are printed, not followed) and prints every
memory store, compare/branch and call as a fully parenthesised expression over the inputs. Registers start as
their own names (xmm1 = "xmm1", rcx = "rcx"); --reg NAME=EXPR renames an input (e.g. --reg rcx=p
--reg xmm1=dt). Constants from .rdata are printed as float literals (hex float when not exact in decimal).

Usage: python3 anim/tools/symx.py <start_rva> <end_rva> [--reg r=expr ...] [--take rva=1,rva=0] [--all]
Unconditional jumps are followed, conditional jumps only when listed with =1 in --take; the walk stops at ret
or when it leaves [start, end). --all prints the xmm state at the end.
"""
import re
import struct

import numpy as np
import sys
from pathlib import Path

REPO = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(REPO / "re"))
import capstone  # noqa: E402
from capstone import x86  # noqa: E402
from msm2 import BASE, img  # noqa: E402
import disasm  # noqa: E402

GPRS64 = ["rax", "rbx", "rcx", "rdx", "rsi", "rdi", "rbp", "rsp"] + [f"r{i}" for i in range(8, 16)]


def gpr64(name):
    m = {"eax": "rax", "ebx": "rbx", "ecx": "rcx", "edx": "rdx", "esi": "rsi", "edi": "rdi", "ebp": "rbp",
         "esp": "rsp", "al": "rax", "bl": "rbx", "cl": "rcx", "dl": "rdx", "sil": "rsi", "dil": "rdi", "bpl": "rbp"}
    if name in m:
        return m[name]
    mm = re.match(r"(r\d+)[dwb]?$", name)
    return mm.group(1) if mm else name


def flit(bits):
    f = np.frombuffer(struct.pack("<I", bits), np.float32)[0]
    s = np.format_float_positional(f, unique=True, trim="0") if 1e-4 <= abs(f) < 1e7 or f == 0 else \
        np.format_float_scientific(f, unique=True, trim="0")
    if f == f and abs(f) != np.inf and np.frombuffer(np.float32(float(s)).tobytes(), np.uint32)[0] == bits:
        return s + "f"
    if bits == 0x7FFFFFFF:
        return "ABSMASK"
    if bits == 0x80000000:
        return "SIGNMASK"
    return f"bits(0x{bits:08x})"


def dlit(bits):
    d = struct.unpack("<d", struct.pack("<Q", bits))[0]
    return repr(d)


class Sym:
    n = 0

    def t(self, e, rva):
        """Names long expressions: prints `tN = expr` once and returns tN."""
        if len(e) <= 48:
            return e
        Sym.n += 1
        print(f"  {rva:x}:   t{Sym.n} = {e}")
        return f"t{Sym.n}"

    def __init__(self, regs):
        self.x = {f"xmm{i}": [f"xmm{i}"] + [f"xmm{i}[{j}]" for j in range(1, 8)] for i in range(16)}
        self.g = {r: r for r in GPRS64}
        self.mem = {}
        self.cmp = None
        for k, v in regs.items():
            if k.startswith("xmm"):
                self.x[k][0] = v
            else:
                self.g[k] = v
        self.im = img()

    def addr(self, ins, op):
        m = op.mem
        if m.base == x86.X86_REG_RIP:
            return ("rip", ins.address + ins.size + m.disp - BASE)
        base = self.g[gpr64(ins.reg_name(m.base))] if m.base else ""
        s = base
        if m.index:
            s += f"+{self.g[gpr64(ins.reg_name(m.index))]}*{m.scale}"
        if m.disp:
            s += f"{m.disp:+#x}"
        return ("m", s)

    def load(self, ins, op, n, dbl=False):
        kind, a = self.addr(ins, op)
        if kind == "rip":
            if dbl:
                return [dlit(struct.unpack("<Q", self.im.bytes(a + 8 * i, 8))[0]) for i in range(n)]
            return [flit(self.im.u32(a + 4 * i)) for i in range(n)]
        out = []
        for i in range(n):
            key = self.off(a, (8 if dbl else 4) * i)
            out.append(self.mem.get(key, f"[{key}]"))
        return out

    @staticmethod
    def off(a, k):
        if k == 0:
            return a
        mm = re.match(r"(.*?)([+-]0x[0-9a-f]+)$", a)
        if mm:
            return f"{mm.group(1)}{int(mm.group(2), 16) + k:+#x}"
        return f"{a}+{k:#x}"

    def store(self, ins, op, vals, dbl=False):
        kind, a = self.addr(ins, op)
        for i, v in enumerate(vals):
            key = self.off(a, (8 if dbl else 4) * i)
            self.mem[key] = v
            print(f"  {ins.address - BASE:x}: [{key}] = {v}")

    def src(self, ins, op, n=1, dbl=False):
        if op.type == x86.X86_OP_REG:
            return self.x[ins.reg_name(op.reg).replace("ymm", "xmm")][:n]
        return self.load(ins, op, n, dbl)


def run(start, end, regs, show_all, take):
    im = img()
    md = capstone.Cs(capstone.CS_ARCH_X86, capstone.CS_MODE_64)
    md.detail = True
    s = Sym(regs)
    pc = start
    steps = 0
    while start <= pc < end and steps < 5000:
        steps += 1
        ins = next(md.disasm(im.bytes(pc, 16), BASE + pc))
        pc += ins.size
        rva = ins.address - BASE
        mn, ops = ins.mnemonic, ins.operands
        rn = [ins.reg_name(o.reg) if o.type == x86.X86_OP_REG else None for o in ops]
        X = s.x

        def xr(i):
            return rn[i].replace("ymm", "xmm")

        scalar = {"vaddss": "+", "vsubss": "-", "vmulss": "*", "vdivss": "/",
                  "vaddsd": "+", "vsubsd": "-", "vmulsd": "*", "vdivsd": "/"}
        packed = {"vaddps": "+", "vsubps": "-", "vmulps": "*", "vdivps": "/"}
        try:
            if mn in scalar:
                a = X[xr(1)][0]
                b = s.src(ins, ops[2], 1, mn.endswith("sd"))[0]
                X[xr(0)] = [s.t(f"({a} {scalar[mn]} {b})", rva)] + X[xr(1)][1:]
            elif mn in packed:
                n = 8 if rn[0].startswith("y") else 4
                a = X[xr(1)][:n]
                b = s.src(ins, ops[2], n)
                X[xr(0)] = [f"({p} {packed[mn]} {q})" for p, q in zip(a, b)] + X[xr(0)][n:]
            elif mn in ("vmaxss", "vminss", "vmaxsd", "vminsd"):
                a = X[xr(1)][0]
                b = s.src(ins, ops[2], 1, mn.endswith("sd"))[0]
                f = "fmax_sse" if "max" in mn else "fmin_sse"
                X[xr(0)] = [s.t(f"{f}({a}, {b})", rva)] + X[xr(1)][1:]
            elif mn in ("vsqrtss", "vsqrtsd"):
                b = s.src(ins, ops[2], 1)[0]
                X[xr(0)] = [s.t(f"sqrt_ss({b})", rva)] + X[xr(1)][1:]
            elif mn in ("vandps", "vandnps", "vxorps", "vorps"):
                if mn == "vxorps" and rn[1] == rn[2]:
                    X[xr(0)] = ["0.0f"] * 8
                else:
                    a = X[xr(1)][:4]
                    b = s.src(ins, ops[2], 4)
                    out = []
                    for p, q in zip(a, b):
                        if mn == "vandps" and q == "ABSMASK":
                            out.append(f"fabs_bits({p})")
                        elif mn == "vxorps" and q == "SIGNMASK":
                            out.append(f"(-{p})")
                        else:
                            out.append(f"{mn[1:-2]}({p}, {q})")
                    X[xr(0)] = out + X[xr(0)][4:]
            elif mn in ("vmovss", "vmovsd"):
                dbl = mn == "vmovsd"
                if ops[0].type == x86.X86_OP_MEM:
                    s.store(ins, ops[0], [X[xr(1)][0]], dbl)
                elif len(ops) == 2:
                    X[xr(0)] = [s.load(ins, ops[1], 1, dbl)[0]] + ["0.0f"] * 7
                else:
                    X[xr(0)] = [X[xr(2)][0]] + X[xr(1)][1:]
            elif mn in ("vmovaps", "vmovups", "vmovdqa", "vmovdqu", "vmovapd", "vmovupd"):
                n = 8 if (rn[0] or rn[1] or "").startswith("y") or (ops[0].type == x86.X86_OP_MEM and ops[0].size == 32) \
                    or (len(ops) > 1 and ops[1].type == x86.X86_OP_MEM and ops[1].size == 32) else 4
                if ops[0].type == x86.X86_OP_MEM:
                    s.store(ins, ops[0], X[xr(1)][:n])
                else:
                    X[xr(0)] = s.src(ins, ops[1], n) + (["0.0f"] * (8 - n))
            elif mn == "vbroadcastss":
                v = s.src(ins, ops[1], 1)[0]
                X[xr(0)] = [v] * 8
            elif mn in ("vcomiss", "vucomiss", "vcomisd", "vucomisd"):
                s.cmp = (X[xr(0)][0], s.src(ins, ops[1], 1)[0])
            elif mn.startswith("j") and mn != "jmp":
                a, b = s.cmp if s.cmp else ("?", "?")
                rel = {"jae": ">=", "jb": "<", "ja": ">", "jbe": "<=", "je": "==", "jne": "!=", "jp": "unordered",
                       "jnp": "ordered"}.get(mn, mn)
                taken = take.get(rva, 0)
                print(f"  {rva:x}: if ({a} {rel} {b}) goto {ins.op_str}   [{mn}] -> {'taken' if taken else 'not taken'}")
                if taken:
                    pc = ops[0].imm - BASE
            elif mn in ("seta", "setae", "setb", "setbe", "sete", "setne"):
                a, b = s.cmp if s.cmp else ("?", "?")
                rel = {"seta": ">", "setae": ">=", "setb": "<", "setbe": "<=", "sete": "==", "setne": "!="}[mn]
                s.g[gpr64(rn[0])] = f"({a} {rel} {b})"
            elif mn == "jmp":
                print(f"  {rva:x}: goto {ins.op_str}")
                pc = ops[0].imm - BASE
            elif mn == "vcmpss":
                imm = ops[3].imm
                pred = {0: "==", 1: "<", 2: "<=", 4: "!=", 5: "!<", 6: "!<=", 13: ">=", 14: ">", 17: "<", 18: "<="}.get(imm, f"cmp{imm}")
                a = X[xr(1)][0]
                b = s.src(ins, ops[2], 1)[0]
                X[xr(0)] = [f"({a} {pred} {b})"] + X[xr(1)][1:]
            elif re.match(r"vcmp(eq|lt|le|neq|nlt|nle|unord|ord)ss$", mn):
                pred = {"eq": "==", "lt": "<", "le": "<=", "neq": "!=", "nlt": "!<", "nle": "!<=", "unord": "unord",
                        "ord": "ord"}[mn[4:-2]]
                a = X[xr(1)][0]
                b = s.src(ins, ops[2], 1)[0]
                X[xr(0)] = [f"({a} {pred} {b})"] + X[xr(1)][1:]
            elif mn == "vextractf128":
                v = X[xr(1)][4 * ops[2].imm:4 * ops[2].imm + 4]
                if ops[0].type == x86.X86_OP_MEM:
                    s.store(ins, ops[0], v)
                else:
                    X[xr(0)] = v + ["0.0f"] * 4
            elif mn == "vinsertf128":
                out = list(X[xr(1)])
                out[4 * ops[3].imm:4 * ops[3].imm + 4] = s.src(ins, ops[2], 4)
                X[xr(0)] = out
            elif mn == "vblendvps":
                a, b, m = X[xr(1)], s.src(ins, ops[2], 4), X[xr(3)]
                X[xr(0)] = [s.t(f"({m[i]} ? {b[i]} : {a[i]})", rva) for i in range(4)] + X[xr(0)][4:]
            elif mn == "vroundss":
                X[xr(0)] = [f"round{ops[3].imm}({s.src(ins, ops[2], 1)[0]})"] + X[xr(1)][1:]
            elif mn in ("vcvtss2sd", "vcvtsd2ss"):
                f = "widen" if mn == "vcvtss2sd" else "narrow"
                X[xr(0)] = [f"{f}({s.src(ins, ops[2], 1)[0]})"] + X[xr(1)][1:]
            elif mn in ("vcvtsi2ss", "vcvtsi2sd"):
                X[xr(0)] = [f"(float)({s.g.get(gpr64(rn[2] or ''), '?')})"] + X[xr(1)][1:]
            elif mn == "vshufps":
                imm = ops[3].imm
                a, b = X[xr(1)], s.src(ins, ops[2], 4)
                X[xr(0)] = [a[imm & 3], a[(imm >> 2) & 3], b[(imm >> 4) & 3], b[(imm >> 6) & 3]] + ["0.0f"] * 4
            elif mn == "vextractps":
                v = X[xr(1)][ops[2].imm]
                if ops[0].type == x86.X86_OP_MEM:
                    s.store(ins, ops[0], [v])
                else:
                    s.g[gpr64(rn[0])] = v
            elif mn == "vinsertps":
                imm = ops[3].imm
                src = s.src(ins, ops[2], 4)
                v = src[(imm >> 6) & 3] if ops[2].type == x86.X86_OP_REG else src[0]
                out = list(X[xr(1)][:4])
                out[(imm >> 4) & 3] = v
                for i in range(4):
                    if imm & (1 << i):
                        out[i] = "0.0f"
                X[xr(0)] = out + ["0.0f"] * 4
            elif mn in ("vunpcklps",):
                a, b = X[xr(1)], s.src(ins, ops[2], 4)
                X[xr(0)] = [a[0], b[0], a[1], b[1]] + ["0.0f"] * 4
            elif mn in ("vmovlhps",):
                a, b = X[xr(1)], X[xr(2)]
                X[xr(0)] = [a[0], a[1], b[0], b[1]] + ["0.0f"] * 4
            elif mn in ("vmovd",):
                if ops[0].type == x86.X86_OP_REG and rn[0].startswith("xmm"):
                    X[xr(0)] = [f"asfloat({s.g.get(gpr64(rn[1] or ''), '?')})"] + ["0.0f"] * 7
                else:
                    s.g[gpr64(rn[0])] = f"asint({X[xr(1)][0]})"
            elif mn == "vzeroupper":
                pass
            elif mn == "lea":
                kind, a = s.addr(ins, ops[1])
                s.g[gpr64(rn[0])] = f"&[{a}]" if kind == "m" else f"&rip:{a:#x}"
            elif mn in ("mov", "movzx", "movsxd", "movsx"):
                if ops[0].type == x86.X86_OP_REG and ops[1].type == x86.X86_OP_REG:
                    s.g[gpr64(rn[0])] = s.g[gpr64(rn[1])]
                elif ops[0].type == x86.X86_OP_REG and ops[1].type == x86.X86_OP_MEM:
                    kind, a = s.addr(ins, ops[1])
                    s.g[gpr64(rn[0])] = f"*{a}" if kind == "m" else f"*rip:{a:#x}"
                elif ops[0].type == x86.X86_OP_REG:
                    s.g[gpr64(rn[0])] = f"{ops[1].imm:#x}"
                else:
                    kind, a = s.addr(ins, ops[0])
                    v = s.g[gpr64(rn[1])] if ops[1].type == x86.X86_OP_REG else f"{ops[1].imm:#x}"
                    s.mem[a] = v
                    if not a.startswith("rsp"):
                        print(f"  {rva:x}: [{a}] = {v}   (int)")
            elif mn == "call":
                t = ops[0].imm - BASE if ops[0].type == x86.X86_OP_IMM else None
                nm = names().get(t, f"fn_{t:x}") if t is not None else ins.op_str
                args = ", ".join(f"{r}={s.g[r]}" for r in ("rcx", "rdx", "r8", "r9"))
                xa = ", ".join(f"xmm{i}={X[f'xmm{i}'][0]}" for i in range(4))
                print(f"  {rva:x}: call {nm}({args}; {xa})")
                X["xmm0"] = [f"ret_{nm}"] + ["0.0f"] * 7
                s.g["rax"] = f"ret_{nm}"
            elif mn in ("cmp", "test"):
                a = s.g.get(gpr64(rn[0] or ""), rn[0]) if ops[0].type == x86.X86_OP_REG else f"[{s.addr(ins, ops[0])[1]}]"
                b = s.g.get(gpr64(rn[1] or ""), rn[1]) if ops[1].type == x86.X86_OP_REG else (
                    f"{ops[1].imm:#x}" if ops[1].type == x86.X86_OP_IMM else f"[{s.addr(ins, ops[1])[1]}]")
                s.cmp = (f"{mn}({a}", f"{b})")
            elif mn == "ret":
                print(f"  {rva:x}: ret")
                break
            elif mn in ("push", "pop", "sub", "add", "nop", "int3", "xor", "and", "or", "shr", "shl",
                        "cmove", "cmovne", "bt", "inc", "dec", "sete", "setne", "imul", "neg", "not"):
                if mn == "xor" and rn[0] and rn[0] == rn[1]:
                    s.g[gpr64(rn[0])] = "0"
                elif mn not in ("push", "pop", "ret", "nop", "int3") and ops and ops[0].type == x86.X86_OP_REG \
                        and gpr64(rn[0]) != "rsp":
                    s.g[gpr64(rn[0])] = f"{mn}({ins.op_str})"
            else:
                print(f"  {rva:x}: ?? {mn} {ins.op_str}")
        except Exception as e:  # noqa: BLE001
            print(f"  {rva:x}: !! {mn} {ins.op_str}: {e}")
    if show_all:
        for i in range(16):
            print(f"  end xmm{i} = {s.x[f'xmm{i}'][0]}")


def names():
    return disasm.names()


def main():
    a = [x for x in sys.argv[1:] if not x.startswith("--")]
    regs = {}
    for i, x in enumerate(sys.argv):
        if x == "--reg":
            k, v = sys.argv[i + 1].split("=", 1)
            regs[k] = v
    a = [x for x in a if "=" not in x]
    a = [x for x in a if not re.match(r"^[0-9a-f]+=", x)]
    take = {}
    for i, x in enumerate(sys.argv):
        if x == "--take":
            for kv in sys.argv[i + 1].split(","):
                k, v = kv.split("=")
                take[int(k, 16)] = int(v)
    run(int(a[0], 16), int(a[1], 16), regs, "--all" in sys.argv, take)


if __name__ == "__main__":
    main()
