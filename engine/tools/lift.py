#!/usr/bin/env python3
"""Mechanical translation of one GTA5_Enhanced function (x86-64, SSE subset) into C++ with SSE intrinsics.

  python3 engine/tools/lift.py <rva> <c++ name> <signature> [--call RVA=STMT ...] [--icall SLOT_RVA=STMT ...]
      [--global RVA=EXPR ...] [--site CALL_INSN_RVA=STMT ...] > out.inc

Every instruction of the function's .pdata range becomes one statement over a register file (x[16] __m128,
g[16] uint64_t in rax rcx rdx rbx rsp rbp rsi rdi r8-r15 order, flags), with a label per jump target, so the
translation does what the machine code does, operation for operation. rip-relative operands become copies of the
image's constant data. Direct calls and indirect calls through import slots are replaced by the given statements
(C++ over x[] and g[]); rip operands outside .rdata (game state) must be given an address with --global RVA=EXPR.
Any other call, jump table or unsupported instruction aborts the translation.

<signature>: comma-separated parameters and return, e.g. 'rcx:ptr,rdx:ptr,xmm2:f32,xmm3:f32,s28:f32,s30:f32,s38:ptr->al'
(sNN: stack argument at [entry rsp + 0xNN]; return al, eax, rax, xmm0 or void).
"""
import os
import re
import sys

sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..", "gta-re"))
import capstone  # noqa: E402
from capstone import x86  # noqa: E402
from gta5 import BASE, img  # noqa: E402

GPR64 = ["rax", "rcx", "rdx", "rbx", "rsp", "rbp", "rsi", "rdi"] + [f"r{i}" for i in range(8, 16)]
GPR = {}
for i, n in enumerate(GPR64):
    GPR[n] = (i, 64)
for i, n in enumerate(["eax", "ecx", "edx", "ebx", "esp", "ebp", "esi", "edi"]):
    GPR[n] = (i, 32)
for i, n in enumerate(["ax", "cx", "dx", "bx", "sp", "bp", "si", "di"]):
    GPR[n] = (i, 16)
for i, n in enumerate(["al", "cl", "dl", "bl", "spl", "bpl", "sil", "dil"]):
    GPR[n] = (i, 8)
for i in range(8, 16):
    GPR[f"r{i}d"], GPR[f"r{i}w"], GPR[f"r{i}b"] = (i, 32), (i, 16), (i, 8)
HIGH8 = {"ah": 0, "ch": 1, "dh": 2, "bh": 3}
MASK = {8: "0xffull", 16: "0xffffull", 32: "0xffffffffull", 64: "~0ull"}
UTYPE = {8: "uint8_t", 16: "uint16_t", 32: "uint32_t", 64: "uint64_t"}
STYPE = {8: "int8_t", 16: "int16_t", 32: "int32_t", 64: "int64_t"}


def function_insns(im, md, rva):
    """The function's instructions: its .pdata range, or for a leaf without unwind data the instructions reachable
    from rva through jumps that stay below the next .pdata function start."""
    fi = im.func_index(rva)
    if fi is not None:
        b, e = im.func_of(rva, root=False)
        if b != rva:
            raise SystemExit(f"0x{rva:x} is not a function start (range 0x{b:x}-0x{e:x})")
        return list(md.disasm(im.bytes(b, e - b), BASE + b))
    seen, todo = {}, [rva]
    while todo:
        a = todo.pop()
        while a not in seen:
            i = next(md.disasm(im.bytes(a, 16), BASE + a))
            seen[a] = i
            if i.group(capstone.CS_GRP_JUMP):
                op = i.operands[0]
                if op.type != x86.X86_OP_IMM:
                    raise SystemExit(f"indirect jump at 0x{a:x}")
                todo.append(op.imm - BASE)
                if i.mnemonic == "jmp":
                    break
            if i.mnemonic in ("ret", "int3", "ud2"):
                break
            a += i.size
    return [seen[a] for a in sorted(seen)]


class Lifter:
    def __init__(self, prog, rva):
        self.prog, self.im, self.md = prog, prog.im, prog.md
        self.insns = function_insns(self.im, self.md, rva)
        self.calls, self.icalls, self.globals, self.sites = prog.calls, prog.icalls, prog.globals, prog.sites
        self.out = []

    def const(self, rva, size):
        return self.prog.const(rva, size)

    def reg(self, r):
        return self.md.reg_name(r)

    def addr(self, i, op):
        m = op.mem
        if m.base == x86.X86_REG_RIP:
            target = i.address + i.size + m.disp - BASE
            if target in self.globals:
                return f"reinterpret_cast<uint64_t>({self.globals[target]})"
            if self.im.section_of(target) != ".rdata":
                raise SystemExit(f"rip operand 0x{target:x} ({self.im.section_of(target)}) at 0x{i.address - BASE:x} has no --global")
            return f"reinterpret_cast<uint64_t>({self.const(target, op.size)})"
        parts = []
        if m.base:
            parts.append(f"g[{GPR[self.reg(m.base)][0]}]")
        if m.index:
            parts.append(f"g[{GPR[self.reg(m.index)][0]}] * {m.scale}")
        if m.disp:
            parts.append(f"{m.disp & 0xffffffffffffffff:#x}ull")
        if m.segment:
            raise SystemExit(f"segment operand at 0x{i.address - BASE:x}")
        return "(" + " + ".join(parts or ["0"]) + ")"

    # integer operand read (zero-extended) / write
    def iread(self, i, op):
        if op.type == x86.X86_OP_IMM:
            return f"static_cast<uint64_t>({op.imm & 0xffffffffffffffff:#x}ull)"
        if op.type == x86.X86_OP_REG:
            n = self.reg(op.reg)
            if n in HIGH8:
                return f"((g[{HIGH8[n]}] >> 8) & 0xffull)"
            idx, bits = GPR[n]
            return f"(g[{idx}] & {MASK[bits]})"
        return f"static_cast<uint64_t>(rd<{UTYPE[op.size * 8]}>({self.addr(i, op)}))"

    def iwrite(self, i, op, val):
        if op.type == x86.X86_OP_REG:
            n = self.reg(op.reg)
            if n in HIGH8:
                k = HIGH8[n]
                return f"g[{k}] = (g[{k}] & ~0xff00ull) | (({val}) & 0xffull) << 8;"
            idx, bits = GPR[n]
            if bits == 64:
                return f"g[{idx}] = {val};"
            if bits == 32:
                return f"g[{idx}] = ({val}) & 0xffffffffull;"
            return f"g[{idx}] = (g[{idx}] & ~{MASK[bits]}) | (({val}) & {MASK[bits]});"
        return f"wr<{UTYPE[op.size * 8]}>({self.addr(i, op)}, static_cast<{UTYPE[op.size * 8]}>({val}));"

    def xreg(self, op):
        n = self.reg(op.reg)
        if not n.startswith("xmm"):
            raise SystemExit(f"expected xmm, got {n}")
        return f"x[{int(n[3:])}]"

    def xsrc128(self, i, op):
        return self.xreg(op) if op.type == x86.X86_OP_REG else f"ld128({self.addr(i, op)})"

    def xsrc32(self, i, op):
        return self.xreg(op) if op.type == x86.X86_OP_REG else f"_mm_load_ss(reinterpret_cast<const float*>(P({self.addr(i, op)})))"

    def flags_logic(self, res, bits):
        r = f"(({res}) & {MASK[bits]})"
        return (f"zf = {r} == 0; sf = ({r} >> {bits - 1}) & 1; pf = parity8(static_cast<uint8_t>({r}));")

    def emit(self, s):
        self.out.append("    " + s)

    def lift(self):
        targets = set()
        inside = {i.address for i in self.insns}
        self.tails = set()
        for i in self.insns:
            if i.group(capstone.CS_GRP_JUMP):
                op = i.operands[0]
                if op.type != x86.X86_OP_IMM:
                    raise SystemExit(f"indirect jump at 0x{i.address - BASE:x}")
                if op.imm not in inside:
                    if i.mnemonic != "jmp" or not self.prog.follow:
                        raise SystemExit(f"jump out of the function at 0x{i.address - BASE:x} to 0x{op.imm - BASE:x}")
                    self.tails.add(i.address)
                    continue
                targets.add(op.imm)
        for i in self.insns:
            if i.address in targets:
                self.out.append(f"L{i.address - BASE:x}:")
            self.out.append(f"    // {i.address - BASE:x}: {i.mnemonic} {i.op_str}")
            self.one(i)
        return self.out

    def one(self, i):
        m, ops = i.mnemonic, i.operands
        E = self.emit
        rva = i.address - BASE
        if m in ("nop",) or m.startswith("nop"):
            return
        if m in ("movaps", "movups", "movdqa", "movdqu"):
            d, s = ops
            if d.type == x86.X86_OP_REG:
                E(f"{self.xreg(d)} = {self.xsrc128(i, s)};")
            else:
                E(f"st128({self.addr(i, d)}, {self.xreg(s)});")
            return
        if m == "movss":
            d, s = ops
            if d.type == x86.X86_OP_REG and s.type == x86.X86_OP_REG:
                E(f"{self.xreg(d)} = _mm_move_ss({self.xreg(d)}, {self.xreg(s)});")
            elif d.type == x86.X86_OP_REG:
                E(f"{self.xreg(d)} = {self.xsrc32(i, s)};")
            else:
                E(f"_mm_store_ss(reinterpret_cast<float*>(P({self.addr(i, d)})), {self.xreg(s)});")
            return
        packed = {"mulps": "_mm_mul_ps", "addps": "_mm_add_ps", "subps": "_mm_sub_ps", "xorps": "_mm_xor_ps",
                  "andps": "_mm_and_ps", "orps": "_mm_or_ps", "andnps": "_mm_andnot_ps", "divps": "_mm_div_ps",
                  "minps": "_mm_min_ps", "maxps": "_mm_max_ps", "pxor": "_mm_xor_ps", "cmpltps": "_mm_cmplt_ps",
                  "cmpleps": "_mm_cmple_ps", "cmpeqps": "_mm_cmpeq_ps", "unpcklps": "_mm_unpacklo_ps",
                  "unpckhps": "_mm_unpackhi_ps", "movlhps": "_mm_movelh_ps", "movhlps": "_mm_movehl_ps"}
        if m in packed:
            d, s = ops
            if m == "pxor" and d.type == x86.X86_OP_REG and s.type == x86.X86_OP_REG and d.reg == s.reg:
                E(f"{self.xreg(d)} = _mm_setzero_ps();")
                return
            if m == "xorps" and s.type == x86.X86_OP_REG and d.reg == s.reg:
                E(f"{self.xreg(d)} = _mm_setzero_ps();")
                return
            E(f"{self.xreg(d)} = {packed[m]}({self.xreg(d)}, {self.xsrc128(i, s)});")
            return
        scalar = {"mulss": "_mm_mul_ss", "addss": "_mm_add_ss", "subss": "_mm_sub_ss", "divss": "_mm_div_ss",
                  "minss": "_mm_min_ss", "maxss": "_mm_max_ss", "cmpltss": "_mm_cmplt_ss", "cmpless": "_mm_cmple_ss",
                  "cmpeqss": "_mm_cmpeq_ss", "sqrtss": "_mm_sqrt_ss", "rsqrtss": "_mm_rsqrt_ss", "rcpss": "_mm_rcp_ss"}
        if m in scalar:
            d, s = ops
            if m in ("sqrtss", "rsqrtss", "rcpss"):
                E(f"{self.xreg(d)} = _mm_move_ss({self.xreg(d)}, {scalar[m]}({self.xsrc32(i, s)}));")
            else:
                E(f"{self.xreg(d)} = {scalar[m]}({self.xreg(d)}, {self.xsrc32(i, s)});")
            return
        if m in ("pcmpeqd", "pandn", "pand", "por", "paddd", "psubd"):
            d, s_ = ops
            fn = {"pcmpeqd": "_mm_cmpeq_epi32", "pandn": "_mm_andnot_si128", "pand": "_mm_and_si128",
                  "por": "_mm_or_si128", "paddd": "_mm_add_epi32", "psubd": "_mm_sub_epi32"}[m]
            E(f"{self.xreg(d)} = _mm_castsi128_ps({fn}(_mm_castps_si128({self.xreg(d)}), _mm_castps_si128({self.xsrc128(i, s_)})));")
            return
        if m == "blendvps":
            d, s_ = ops[0], ops[1]
            E(f"{self.xreg(d)} = _mm_blendv_ps({self.xreg(d)}, {self.xsrc128(i, s_)}, x[0]);")
            return
        if m in ("rsqrtps", "rcpps", "sqrtps"):
            d, s = ops
            fn = {"rsqrtps": "_mm_rsqrt_ps", "rcpps": "_mm_rcp_ps", "sqrtps": "_mm_sqrt_ps"}[m]
            E(f"{self.xreg(d)} = {fn}({self.xsrc128(i, s)});")
            return
        if m == "shufps":
            d, s, k = ops
            E(f"{self.xreg(d)} = _mm_shuffle_ps({self.xreg(d)}, {self.xsrc128(i, s)}, {k.imm});")
            return
        if m == "pshufd":
            d, s, k = ops
            E(f"{self.xreg(d)} = _mm_castsi128_ps(_mm_shuffle_epi32(_mm_castps_si128({self.xsrc128(i, s)}), {k.imm}));")
            return
        if m == "pblendw":
            d, s, k = ops
            E(f"{self.xreg(d)} = _mm_castsi128_ps(_mm_blend_epi16(_mm_castps_si128({self.xreg(d)}), _mm_castps_si128({self.xsrc128(i, s)}), {k.imm}));")
            return
        if m in ("movshdup", "movsldup", "cvtdq2ps", "cvttps2dq"):
            d, s = ops
            v = self.xsrc128(i, s)
            E(f"{self.xreg(d)} = " + {"movshdup": f"_mm_movehdup_ps({v})", "movsldup": f"_mm_moveldup_ps({v})",
                                      "cvtdq2ps": f"_mm_cvtepi32_ps(_mm_castps_si128({v}))",
                                      "cvttps2dq": f"_mm_castsi128_ps(_mm_cvttps_epi32({v}))"}[m] + ";")
            return
        if m in ("movlps", "movhps"):
            d, s = ops
            lo = m == "movlps"
            if d.type == x86.X86_OP_REG:
                fn = "_mm_loadl_pi" if lo else "_mm_loadh_pi"
                E(f"{self.xreg(d)} = {fn}({self.xreg(d)}, reinterpret_cast<const __m64*>(P({self.addr(i, s)})));")
            else:
                fn = "_mm_storel_pi" if lo else "_mm_storeh_pi"
                E(f"{fn}(reinterpret_cast<__m64*>(P({self.addr(i, d)})), {self.xreg(s)});")
            return
        if m in ("movq", "movd"):
            d, s = ops
            bits = 64 if m == "movq" else 32
            dx = d.type == x86.X86_OP_REG and self.reg(d.reg).startswith("xmm")
            sx = s.type == x86.X86_OP_REG and self.reg(s.reg).startswith("xmm")
            if dx and sx:
                E(f"{self.xreg(d)} = _mm_castsi128_ps(_mm_move_epi64(_mm_castps_si128({self.xreg(s)})));")
            elif dx:
                E(f"{self.xreg(d)} = _mm_castsi128_ps(_mm_cvtsi64_si128(static_cast<int64_t>({self.iread(i, s)})));")
            else:
                E(self.iwrite(i, d, f"static_cast<uint64_t>(_mm_cvtsi128_si64(_mm_castps_si128({self.xreg(s)}))) & {MASK[bits]}"))
            return
        if m == "blendps":
            d, s, k = ops
            E(f"{self.xreg(d)} = _mm_blend_ps({self.xreg(d)}, {self.xsrc128(i, s)}, {k.imm});")
            return
        if m == "insertps":
            d, s, k = ops
            if s.type == x86.X86_OP_REG:
                E(f"{self.xreg(d)} = _mm_insert_ps({self.xreg(d)}, {self.xreg(s)}, {k.imm});")
            else:
                E(f"{self.xreg(d)} = _mm_insert_ps({self.xreg(d)}, {self.xsrc32(i, s)}, {k.imm & 0x3f});")
            return
        if m == "extractps":
            d, s, k = ops
            E(self.iwrite(i, d, f"static_cast<uint32_t>(_mm_extract_ps({self.xreg(s)}, {k.imm}))"))
            return
        if m == "roundss":
            d, s, k = ops
            E(f"{self.xreg(d)} = _mm_round_ss({self.xreg(d)}, {self.xsrc32(i, s)}, {k.imm});")
            return
        if m == "ucomiss" or m == "comiss":
            a, b = ops
            E(f"{{ float a = lane0({self.xreg(a)}), b = lane0({self.xsrc32(i, b)}); bool un = a != a || b != b;"
              f" zf = un || a == b; pf = un; cf = un || a < b; of = sf = false; }}")
            return
        if m in ("cvttss2si", "cvtss2si"):
            d, s = ops
            bits = GPR[self.reg(d.reg)][1]
            fn = ("_mm_cvttss_si" if m == "cvttss2si" else "_mm_cvtss_si") + ("64" if bits == 64 else "32")
            E(self.iwrite(i, d, f"static_cast<uint64_t>({fn}({self.xsrc32(i, s)}))"))
            return
        if m == "cvtsi2ss":
            d, s = ops
            bits = s.size * 8
            v = f"static_cast<{STYPE[bits]}>({self.iread(i, s)})"
            fn = "_mm_cvtsi64_ss" if bits == 64 else "_mm_cvtsi32_ss"
            E(f"{self.xreg(d)} = {fn}({self.xreg(d)}, {v});")
            return
        if m in ("mov", "movzx", "movabs"):
            d, s = ops
            E(self.iwrite(i, d, self.iread(i, s)))
            return
        if m in ("movsx", "movsxd"):
            d, s = ops
            E(self.iwrite(i, d, f"static_cast<uint64_t>(static_cast<int64_t>(static_cast<{STYPE[s.size * 8]}>({self.iread(i, s)})))"))
            return
        if m == "lea":
            d, s = ops
            E(self.iwrite(i, d, self.addr(i, s)))
            return
        if m in ("add", "sub", "cmp", "and", "or", "xor", "test"):
            d, s = ops
            bits = d.size * 8
            a, b = self.iread(i, d), self.iread(i, s)
            if s.type == x86.X86_OP_IMM:
                b = f"(static_cast<uint64_t>(static_cast<int64_t>({s.imm})) & {MASK[bits]})"
            op = {"add": "+", "sub": "-", "cmp": "-", "and": "&", "or": "|", "xor": "^", "test": "&"}[m]
            E(f"{{ uint64_t a = {a}, b = {b}, r = (a {op} b) & {MASK[bits]}; {self.flags_logic('r', bits)}")
            if m in ("add",):
                E(f"  cf = r < a; of = ((~(a ^ b) & (a ^ r)) >> {bits - 1}) & 1;")
            elif m in ("sub", "cmp"):
                E(f"  cf = a < b; of = (((a ^ b) & (a ^ r)) >> {bits - 1}) & 1;")
            else:
                E("  cf = of = false;")
            if m not in ("cmp", "test"):
                E("  " + self.iwrite(i, d, "r"))
            E("}")
            return
        if m in ("inc", "dec", "neg", "not"):
            (d,) = ops
            bits = d.size * 8
            expr = {"inc": "a + 1", "dec": "a - 1", "neg": "0 - a", "not": "~a"}[m]
            E(f"{{ uint64_t a = {self.iread(i, d)}, r = ({expr}) & {MASK[bits]};")
            if m != "not":
                E(f"  {self.flags_logic('r', bits)}")
                if m == "neg":
                    E(f"  cf = a != 0; of = r == (1ull << {bits - 1});")
                elif m == "inc":
                    E(f"  of = r == (1ull << {bits - 1});")
                else:
                    E(f"  of = a == (1ull << {bits - 1});")
            E("  " + self.iwrite(i, d, "r"))
            E("}")
            return
        if m in ("shl", "shr", "sar"):
            d, s = ops
            bits = d.size * 8
            cnt = f"({self.iread(i, s)} & {63 if bits == 64 else 31})"
            a = self.iread(i, d)
            if m == "shl":
                expr = f"(a << c)"
            elif m == "shr":
                expr = f"(a >> c)"
            else:
                expr = f"static_cast<uint64_t>(static_cast<int64_t>(static_cast<{STYPE[bits]}>(a)) >> c)"
            E(f"{{ uint64_t a = {a}, c = {cnt}; if (c) {{ uint64_t r = {expr} & {MASK[bits]}; {self.flags_logic('r', bits)}")
            E("  " + self.iwrite(i, d, "r") + " } }")
            return
        if m == "imul":
            if len(ops) == 2:
                d, s = ops
                a, b = self.iread(i, d), self.iread(i, s)
            elif len(ops) == 3:
                d, s, k = ops
                a, b = self.iread(i, s), f"static_cast<uint64_t>(static_cast<int64_t>({k.imm}))"
            else:
                raise SystemExit(f"one-operand imul at 0x{rva:x}")
            bits = d.size * 8
            E(self.iwrite(i, d, f"static_cast<uint64_t>(static_cast<{STYPE[bits]}>({a}) * static_cast<{STYPE[bits]}>({b}))"))
            return
        if m in ("div", "idiv"):
            (s,) = ops
            bits = s.size * 8
            if bits != 32:
                raise SystemExit(f"{m} {bits} at 0x{rva:x}")
            if m == "div":
                E(f"{{ uint64_t n = (g[2] & 0xffffffffull) << 32 | (g[0] & 0xffffffffull), dv = {self.iread(i, s)};"
                  f" g[0] = (n / dv) & 0xffffffffull; g[2] = (n % dv) & 0xffffffffull; }}")
            else:
                E(f"{{ int64_t n = static_cast<int64_t>((g[2] & 0xffffffffull) << 32 | (g[0] & 0xffffffffull));"
                  f" int64_t dv = static_cast<int32_t>({self.iread(i, s)});"
                  f" g[0] = static_cast<uint64_t>(n / dv) & 0xffffffffull; g[2] = static_cast<uint64_t>(n % dv) & 0xffffffffull; }}")
            return
        if m == "cdq":
            E("g[2] = (g[0] & 0x80000000ull) ? 0xffffffffull : 0;")
            return
        if m.startswith("cmov") or m.startswith("set"):
            cond = self.cond(m[4:] if m.startswith("cmov") else m[3:], rva)
            if m.startswith("cmov"):
                d, s = ops
                bits = d.size * 8
                # a 32-bit cmov zero-extends its destination even when the condition is false
                E(self.iwrite(i, d, f"({cond}) ? {self.iread(i, s)} : {self.iread(i, d)}"))
            else:
                (d,) = ops
                E(self.iwrite(i, d, f"({cond}) ? 1ull : 0ull"))
            return
        if m == "push":
            (s,) = ops
            E(f"{{ uint64_t v = {self.iread(i, s)}; g[4] -= 8; wr<uint64_t>(g[4], v); }}")
            return
        if m == "pop":
            (d,) = ops
            E(f"{{ uint64_t v = rd<uint64_t>(g[4]); g[4] += 8; {self.iwrite(i, d, 'v')} }}")
            return
        if m == "jmp":
            if i.address in self.tails:
                E(self.callee(ops[0].imm - BASE, rva, tail=True))
                return
            E(f"goto L{ops[0].imm - BASE:x};")
            return
        if m.startswith("j"):
            E(f"if ({self.cond(m[1:], rva)}) goto L{ops[0].imm - BASE:x};")
            return
        if m == "call":
            op = ops[0]
            if rva in self.sites:
                E(self.sites[rva])
                return
            if op.type == x86.X86_OP_IMM:
                E(self.callee(op.imm - BASE, rva))
                return
            if op.type == x86.X86_OP_MEM and op.mem.base == x86.X86_REG_RIP:
                slot = i.address + i.size + op.mem.disp - BASE
                if slot not in self.icalls:
                    raise SystemExit(f"indirect call through 0x{slot:x} at 0x{rva:x} has no --icall statement")
                E(self.icalls[slot])
                return
            raise SystemExit(f"indirect call at 0x{rva:x} has no --site statement")
        if m == "ret":
            E("goto Lret;")
            return
        raise SystemExit(f"unsupported instruction at 0x{rva:x}: {m} {i.op_str}")

    def callee(self, t, rva, tail=False):
        """Direct call (or tail jump) to t: its --call statement, or with --follow the lifted function on the
        shared register file (the call pushes its return address, the callee's ret pops it)."""
        if t in self.calls:
            return self.calls[t] + (" goto Lret;" if tail else "")
        if not self.prog.follow:
            raise SystemExit(f"call to 0x{t:x} at 0x{rva:x} has no --call statement")
        self.prog.need(t)
        return f"f{t:x}(c); goto Lret;" if tail else f"g[4] -= 8; f{t:x}(c); g[4] += 8;"

    def cond(self, c, rva):
        table = {"e": "zf", "z": "zf", "ne": "!zf", "nz": "!zf", "be": "cf || zf", "a": "!cf && !zf", "b": "cf",
                 "ae": "!cf", "nb": "!cf", "p": "pf", "np": "!pf", "s": "sf", "ns": "!sf", "l": "sf != of",
                 "ge": "sf == of", "le": "zf || sf != of", "g": "!zf && sf == of"}
        if c not in table:
            raise SystemExit(f"condition {c} at 0x{rva:x}")
        return table[c]


def main():
    args = sys.argv[1:]
    rva, name, sig = int(args[0], 16), args[1], args[2]
    prog = Program()
    k = 3
    while k < len(args):
        flag = args[k]
        if flag == "--follow":
            prog.follow = True
            k += 1
            continue
        a, stmt = args[k + 1].split("=", 1)
        {"--call": prog.calls, "--icall": prog.icalls, "--global": prog.globals, "--site": prog.sites}[flag][int(a, 16)] = stmt
        k += 2
    params, ret = sig.split("->")
    prog.need(rva)
    bodies = prog.lift_all()
    cty = {"ptr": "const void*", "f32": "float", "u64": "uint64_t", "u32": "uint32_t"}
    plist, init = [], []
    for p in params.split(","):
        where, ty = p.split(":")
        nm = f"a_{where}"
        plist.append(f"{cty[ty]} {nm}")
        if where.startswith("xmm"):
            init.append(f"x[{int(where[3:])}] = _mm_set_ss({nm});")
        elif where.startswith("s"):
            off = int(where[1:], 16)
            store = f"wr<float>(g[4] + {off:#x}, {nm});" if ty == "f32" else f"wr<uint64_t>(g[4] + {off:#x}, reinterpret_cast<uint64_t>({nm}));"
            init.append(store)
        else:
            v = f"reinterpret_cast<uint64_t>({nm})" if ty == "ptr" else f"static_cast<uint64_t>({nm})"
            init.append(f"g[{GPR[where][0]}] = {v};")
    rty = {"al": "uint8_t", "eax": "uint32_t", "rax": "uint64_t", "xmm0": "float", "void": "void"}[ret]
    rexpr = {"al": "static_cast<uint8_t>(g[0])", "eax": "static_cast<uint32_t>(g[0])", "rax": "g[0]",
             "xmm0": "lane0(x[0])", "void": ""}[ret]
    print(f"// Generated by engine/tools/lift.py from GTA5_Enhanced 0x{rva:x}; regenerate, do not edit.")
    print(f"// {' '.join(sys.argv[1:4])}" + (f" --follow: {len(bodies)} functions" if prog.follow else ""))
    print(f"namespace f{rva:x} {{")
    print("struct Cpu {\n    __m128 x[16];\n    uint64_t g[16];\n};")
    for crva, (cname, size) in sorted(prog.consts.items()):
        data = prog.im.bytes(crva, size)
        print(f"alignas(16) static const uint8_t {cname}[{size}] = {{{', '.join(f'0x{b:02x}' for b in data)}}};")
    for f in bodies:
        print(f"static void f{f:x}(Cpu& c);")
    for f, body in bodies.items():
        print(f"static void f{f:x}(Cpu& c) {{")
        print("    __m128* x = c.x;")
        print("    uint64_t* g = c.g;")
        print("    bool zf = false, sf = false, cf = false, of = false, pf = false;")
        for line in body:
            print(line)
        print("Lret:")
        print("    (void)x, (void)g, (void)zf, (void)sf, (void)cf, (void)of, (void)pf;")
        print("}")
    print(f"{rty} {name}({', '.join(plist)}) {{")
    print("    Cpu c{};")
    print("    __m128* x = c.x;")
    print("    uint64_t* g = c.g;")
    print("    alignas(16) uint8_t stack[0x2000];")
    print("    liftHostRange(stack, sizeof stack);")
    for crva, (cname, size) in sorted(prog.consts.items()):
        print(f"    liftHostRange({cname}, sizeof {cname});")
    print("    g[4] = reinterpret_cast<uint64_t>(stack) + 0x1000 + 8;  // entry rsp: return address slot")
    for s in init:
        print("    " + s)
    print(f"    f{rva:x}(c);")
    print("    (void)x;")
    if ret != "void":
        print(f"    return {rexpr};")
    print("}")
    print(f"}}  // namespace f{rva:x}")


class Program:
    """The functions of one translation: the root and, with --follow, every direct callee without a --call."""

    def __init__(self):
        self.im = img()
        self.md = capstone.Cs(capstone.CS_ARCH_X86, capstone.CS_MODE_64)
        self.md.detail = True
        self.follow = False
        self.calls, self.icalls, self.globals, self.sites = {}, {}, {}, {}
        self.consts = {}  # rva -> (name, size)
        self.todo, self.order = [], []

    def const(self, rva, size):
        if rva not in self.consts:
            self.consts[rva] = (f"k{rva:x}", max(size, 16))
        return self.consts[rva][0]

    def need(self, rva):
        if rva not in self.order:
            self.order.append(rva)
            self.todo.append(rva)

    def lift_all(self):
        bodies = {}
        while self.todo:
            f = self.todo.pop(0)
            try:
                bodies[f] = Lifter(self, f).lift()
            except SystemExit as e:
                raise SystemExit(f"in 0x{f:x}: {e}")
        return {f: bodies[f] for f in self.order}


if __name__ == "__main__":
    main()
