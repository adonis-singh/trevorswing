#!/usr/bin/env python3
"""Mechanical translation of one GTA5_Enhanced function (x86-64, SSE and 128-bit AVX subset) into C++ with SSE intrinsics.

  python3 engine/tools/lift.py <rva> <c++ name> <signature> [--call RVA=STMT ...] [--icall SLOT_RVA=STMT ...]
      [--global RVA=EXPR ...] [--site CALL_OR_JMP_INSN_RVA=STMT|@RVA,... ...] [--follow] [--check] [--open-sites] [--gs EXPR]
      [--pause STMT]
      [--stack BYTES | --rsp-arg] [--probe FUNC_RVA ...] [--executed FILE ...] [--qsort CMP_RVA ...]
      [--entry RVA=NAME=SIGNATURE ...] [--vtables-global] [--rdata-global] [--taken RVA ...] [--stop INSN ...]
      [--export RVA ...] [--root RVA ...] [--call-entry NAME] [--import-entry NAME] [--dispatch-fallback EXPR]
      [--extern RVA ...] > out.inc

Every instruction reachable from the entry through jumps (so chunks the obfuscation scattered and chained with jmp,
and its fake return / fake jump patterns, see function_insns) becomes one statement over a register file
(x[16] simd::f32x4, g[16] uint64_t in rax rcx rdx rbx rsp rbp rsi rdi r8-r15 order, flags), with a label per jump
target, so the translation does what the machine code does, operation for operation. rip-relative .rdata operands
become copies of the image's constant data; other rip operands (game state) address --global RVA=EXPR or G(rva)
(engine/src/core/lifted/runtime.h). Direct calls (and tail jumps to another .pdata entry) become their --call
statement, or with --follow the lifted callee on the shared register file; calls through import slots become their
--icall statement or the Wine ucrtbase function (CRT); --site maps any call instruction (virtual calls) to a
statement or, as @RVA,RVA,..., to whichever of those lifted functions its target is at run time (liftCode of the
loaded code pointer; any other target is fatal). Anything else (unmapped indirect calls, jump tables, unsupported
instructions) aborts; --check lists every function of the tree that does not translate. --open-sites turns every
unmapped indirect call, and every indirect jump that is not a jump table (a virtual tail call), into liftDispatch:
the lifted function of the tree its run-time target is, or liftBadTarget, which names the target and aborts (a replay
then lists the targets to add to the tree, e.g. with --site INSN=@RVA).

--call/--icall statements may use {entry_rsp}: the native callee entry stack, g[4]-8 for CALL and g[4] for tail JMP.
--gs EXPR: gs-relative operands (TEB fields, e.g. the TLS array at gs:[0x58]) address EXPR + displacement.
--pause STMT: a pause instruction (a spin-wait for another thread) runs STMT; without it, nothing.
--stack: size of the translation's private stack (default 0x2000; entry rsp 0x1000 below its top, the top 0x1000
for stack arguments).
--hook-bits: every translated function starts by testing its bit in liftHookBits (rva >> 3, bit rva & 7; the host's
array, set at run time): a hooked function is liftHook(c, rva, entry rsp), then returns.
--rsp-arg: no private stack; the entry takes a leading uint64_t a_rsp, the entry rsp (return address slot) on a stack
the caller owns, so stack contents the code reads without writing them are the caller's.
--executed FILE: RVAs (hex, one per line) of the instructions a trace saw execute (tse_vehphys_replay / tse_ped_dump_trace
--trace); every other instruction becomes liftUnreached(rva), which the host defines as fatal, and its calls are not
followed. For trees too large to translate whole: the translation covers the recorded paths and stops elsewhere.
Repeated, the union of the files.
--export RVA: the function at RVA is lifted (a root of the tree like an entry) and is also extern "C"
lift_<rva>(LiftCpu&), for other translations' --extern.
--jobs N: translate with N worker processes (waves of the functions known so far; the same output as one).
--roots-file FILE: --root for every RVA (hex, whitespace separated) in FILE.
--root RVA: the function at RVA is lifted (a root of the tree) without an entry, for --open-sites' liftDispatch (a
virtual function the tree's code calls through an object it builds).
--call-entry NAME: an entry NAME(..., uint64_t a_rcx, uint64_t a_target) that runs the tree's function at the
run-time RVA a_target with rcx a_rcx (liftDispatch; with --open-sites), e.g. each function of an initializer table or
a thread's start routine.
--import-entry NAME: emit NAME(Cpu&, slotRVA) for existing --icall and supported CRT services at native entry RSP.
Unknown slots fail explicitly; it never executes a host import pointer.
--dispatch-fallback EXPR: boolean host expression over c/site/target, consulted only after the existing
translated dispatcher cases. True means the external translated service completed; false keeps liftBadTarget.
--extern RVA: calls to RVA go to lift_<rva> of the translation that exports it (one copy of a function shared by
several trees), which is not followed into. The exporter's --executed must include the importers' traces. An entry
that is --extern gets only its C++ entry function, calling lift_<rva>.
--probe FUNC_RVA: before every instruction of that lifted function, call extern "C" liftProbe(rva, g, x) with the
register file (differential debugging against a single-stepped original; not for engine builds).
--entry RVA=NAME=SIGNATURE: another entry of the same translation (its functions lifted once with the root's).
--vtables-global: an address taken with lea in .rdata whose first qword points into .text (a vtable the code stores
into objects; its first function may be a leaf without .pdata) is the game's address G(rva), not a copy of the constant.
--rdata-global: every .rdata address is the game's address G(rva) in the mapped player's exe (tse/gta_image.h), for
trees whose static initializers store .rdata addresses next to the exe's own. An access to a range written at run time
(RDATA_RUNTIME) does not translate.
--return-rewrites: after each call of a lifted function (direct, or through liftDispatch), a return address the callee
rewrote on the stack (GTA's protection guards) is popped and jumped to through liftDispatch, which ends the caller.
--guard-stack: retain the native ordered push/lea/xchg writes below the entry stack in disguised jumps;
registers and flags stay unchanged. Default emission remains unchanged; unsupported forms stop explicitly.
--lift-taken: --taken for every function of the tree (callbacks, thread procedures, comparators, vtables built in
code), so liftDispatch finds them.
--import-host: a call through an import slot without --icall statement that is not a translated CRT function is
liftImport(c, slot, entry_rsp), which the host defines (the platform's implementation of that import, by slot).
--text-pool: a qword the code loads from .text (the constant pools of GTA's obfuscated code) that is a code address
lifts the function there too, for liftDispatch.
--stop INSN: the function returns at the instruction INSN (not run, nor what only it reaches), for an entry run up to
a point; the frame is not popped, so its caller's rsp is not restored.
--taken RVA: a function (a .pdata entry or a leaf outside every .pdata range) whose address the function at RVA
takes with lea is lifted too, for liftDispatch (a function table RVA fills). liftDispatch runs a --call target's
statement.
--qsort CMP_RVA: a comparator the qsort import is passed (r9). Calls through the qsort import become liftQsort (Wine's
algorithm, runtime.h) comparing with whichever of these lifted functions r9 is (any other is fatal).
--dispatch TABLE_RVA=COUNT: an interpreter's opcode table (jumps through it with the index fetched as a byte and no
bound, e.g. crExpressions 0x1c6c680: 0x1c6fa90=78); the opcodes are 0..COUNT-1.

<signature>: comma-separated parameters and return, e.g. 'rcx:ptr,rdx:ptr,xmm2:f32,xmm3:f32,s28:f32,s30:f32,s38:ptr->al'
(sNN: stack argument at [entry rsp + 0xNN]; return al, eax, rax, xmm0 or void).
"""
import os
import re
import shlex
import struct
import sys
import types

sys.path.insert(0, "/home/adityas/Projects/trevorswing/gta-re")
import capstone  # noqa: E402
from capstone import x86  # noqa: E402
from gta5 import BASE, img  # noqa: E402

RDATA_WINDOW = 0x1000
# .rdata ranges where the player's GTA5_Enhanced.exe (1.0.1158.13) differs from the dump: strings the protection
# decrypts at run time, two relocated pointers, and the resolved IAT 0x283c720-0x283ddd0
RDATA_RUNTIME = [(0x247d0a0, 0x247d2e0), (0x247e140, 0x247e178), (0x2664c10, 0x2664c68), (0x267e370, 0x267e3a8),
                 (0x271e320, 0x271e330), (0x273ebb0, 0x273ebc0), (0x27beaf0, 0x27beb50), (0x283c720, 0x283ddd0),
                 (0x2869c48, 0x2869e00)]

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


class VexInsn:
    """An AVX instruction presented to Lifter.one as its SSE twin (same address, size and operands)."""

    def __init__(self, mnemonic, operands, i):
        self.mnemonic, self.operands, self.address, self.size, self.op_str = mnemonic, operands, i.address, i.size, i.op_str
        self.id = None  # never RET; Lifter.one dispatches a VexInsn by mnemonic

    def group(self, g):
        return False


class HalfOp:
    """One 128-bit half of a ymm operand: the xmm register (hi: its upper half xh[n]) or the memory half at +16."""

    def __init__(self, op, hi):
        self.type, self.hi = op.type, hi
        if op.type == x86.X86_OP_REG:
            name = None
            self.reg = op.reg
            self.size = 16
        elif op.type == x86.X86_OP_MEM:
            m = op.mem
            self.mem = types.SimpleNamespace(base=m.base, index=m.index, scale=m.scale, disp=m.disp + (16 if hi else 0),
                                             segment=m.segment)
            self.size = min(op.size, 16)
        else:
            self.imm, self.size = op.imm, op.size


# ymm operations that act on each 128-bit half independently, translated as their xmm form on the low half (x[n])
# and again on the high half (xh[n])
YMM_LANEWISE = {"mulps", "addps", "subps", "divps", "andps", "andnps", "orps", "xorps", "maxps", "minps", "sqrtps",
                "pcmpeqq", "pcmpeqd", "pcmpeqw", "pcmpeqb", "pxor", "pand", "pandn", "por", "paddd", "psubd",
                "paddq", "psubq", "cmpps", "cvtdq2ps", "cvttps2dq", "cvtps2dq", "pmulld", "paddw", "psubw",
                "packssdw", "packusdw", "packsswb", "packuswb", "pmaddwd", "pmullw", "pmulhw", "shufps", "unpcklps", "unpckhps", "blendps", "blendvps", "pminub", "pmaxub"}


# AVX compare predicates (VCMPPS imm8) by capstone's pseudo-op name; the SSE names without a suffix keep their
# own translations.
AVX_CMP = {"eq_uq": 8, "nge": 9, "ngt": 10, "false": 11, "neq_oq": 12, "ge": 13, "gt": 14, "true": 15, "eq_os": 16,
           "lt_oq": 17, "le_oq": 18, "unord_s": 19, "neq_us": 20, "nlt_uq": 21, "nle_uq": 22, "ord_s": 23, "eq_us": 24,
           "nge_uq": 25, "ngt_uq": 26, "false_os": 27, "neq_os": 28, "ge_oq": 29, "gt_oq": 30, "true_us": 31}


VEX_DEST = types.SimpleNamespace(type=x86.X86_OP_REG, reg=-1, size=16)  # Lifter.vex's copy of the vvvv source


# Wine builtin ucrtbase math (the reference runs under GE-Proton), as statements over the register file.
CRT = {n: f"x[0] = simd::set_ss(crt{n[0].upper()}{n[1:]}(lane0(x[0])));"
       for n in ("sinf", "cosf", "tanf", "tanhf", "sinhf", "coshf", "logf", "atanf", "acosf", "asinf", "expf")}
CRT.update({n: f"x[0] = simd::set_ss(crt{n[0].upper()}{n[1:]}(lane0(x[0]), lane0(x[1])));" for n in ("atan2f", "powf")})
CRT["modff"] = "x[0] = simd::set_ss(liftModff(lane0(x[0]), g[2]));"
CRT["fmodf"] = "x[0] = simd::set_ss(std::fmod(lane0(x[0]), lane0(x[1])));"
CRT["sqrtf"] = "x[0] = simd::sqrt_ss(x[0]);"
CRT["memmove"] = CRT["memcpy"] = "liftCrtMemmove(c, g[4] - 8);"
CRT["memset"] = "liftCrtMemset(c, g[4] - 8);"
CRT["strcpy"] = "g[0] = liftStrcpy(g[1], g[2]);"
CRT["strncpy"] = "g[0] = liftStrncpy(g[1], g[2], g[8]);"
CRT["strlen"] = "g[0] = liftStrlen(g[1]);"
CRT["tolower"] = "g[0] = liftTolower(g[1]);"
CRT["_stricmp"] = "g[0] = liftStricmp(g[1], g[2]);"
CRT["strstr"] = "g[0] = liftStrstr(g[1], g[2]);"
CRT["strcmp"] = "g[0] = liftStrcmp(g[1], g[2]);"
CRT["__stdio_common_vsprintf"] = "g[0] = liftVsprintf(g[2], g[8], g[9], rd<uint64_t>(g[4] + 0x28));"

_imports = None


def imports():
    """Import slot RVA -> function name of the dump's import directory."""
    global _imports
    if _imports is None:
        import pefile
        pe = pefile.PE(os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..", "data", "gta-re",
                                    "GTA5_Enhanced.dump.exe"), fast_load=True)
        pe.parse_data_directories(directories=[pefile.DIRECTORY_ENTRY["IMAGE_DIRECTORY_ENTRY_IMPORT"]])
        _imports = {imp.address - pe.OPTIONAL_HEADER.ImageBase: imp.name.decode()
                    for d in pe.DIRECTORY_ENTRY_IMPORT for imp in d.imports if imp.name}
        # the code also calls through a second resolved IAT in .rdata (0x283c720-0x283ddc8, e.g. sqrtf 0x283db60):
        # its slots hold the same DLL addresses as the import directory's (0x51212bc-0x512299c)
        im = img()
        by_address = {im.u64(slot): name for slot, name in _imports.items()}
        va, vs = im.section(".rdata")
        for k, (v,) in enumerate(struct.iter_unpack("<Q", im.bytes(va, vs - vs % 8))):
            if v in by_address:
                _imports[va + 8 * k] = by_address[v]
    return _imports


# Imports that do not return (GCC's code has no int3 after calls of them, e.g. Wine msvcp140's .cold blocks)
NORETURN_IMPORTS = {"abort", "exit", "_exit", "_Exit", "quick_exit", "terminate", "_invoke_watson"}


def noreturn_call(i):
    op = i.operands[0] if i.operands else None
    return (i.mnemonic == "call" and op is not None and op.type == x86.X86_OP_MEM and op.mem.base == x86.X86_REG_RIP
            and imports().get(i.address + i.size + op.mem.disp - BASE) in NORETURN_IMPORTS)


def is_entry(im, rva):
    i = im.func_index(rva)
    return i is not None and int(im.pdata[i, 0]) == rva


def image_relative_table(im, seen, jmp, add, before):
    """Spider-Man2.exe's switch 'cmp I32, N; ja D; ...; mov R32, dword ptr [B + I*4 + tb]; add R, B; jmp R' with B
    the image base (every 'lea B, [rip+d]' of the function points at the base; the entries are RVAs), B optionally
    restored from the stack between add and jmp (0x28b8da7). Returns jump_table's tuple, or None for another shape."""
    a = jmp.address - BASE
    jr = jmp.operands[0].reg
    restore = []
    if (add.mnemonic == "mov" and add.operands[0].type == x86.X86_OP_REG and add.operands[1].type == x86.X86_OP_MEM
            and add.operands[1].mem.base == x86.X86_REG_RSP and GPR[add.reg_name(add.operands[0].reg)][0] != GPR[
                jmp.reg_name(jr)][0]):
        restore = [add]
        add = before(add)
        if not (add.operands and add.operands[1].type == x86.X86_OP_REG and add.operands[1].reg == restore[0].operands[0].reg):
            return None
    if not (add.mnemonic == "add" and add.operands[0].type == x86.X86_OP_REG and add.operands[0].reg == jr
            and add.operands[1].type == x86.X86_OP_REG):
        return None
    mov = before(add)
    if not (mov.mnemonic == "mov" and mov.operands[1].type == x86.X86_OP_MEM and mov.operands[0].size == 4):
        return None
    mm = mov.operands[1].mem
    b = add.operands[1].reg
    if not (mm.base == b and mm.scale == 4 and mm.disp > 0 and GPR[mov.reg_name(mov.operands[0].reg)][0] == GPR[
            jmp.reg_name(jr)][0]):
        return None
    # the base's last lea before the mov, with no other write of it between them
    leas = sorted((k for k in seen.values() if k.mnemonic == "lea" and k.operands[0].reg == b and k.address < mov.address),
                  key=lambda k: k.address)
    if not leas or leas[-1].operands[1].mem.base != x86.X86_REG_RIP or (
            leas[-1].address + leas[-1].size + leas[-1].operands[1].mem.disp != BASE):
        raise SystemExit(f"indirect jump at 0x{a:x}: image-relative table base {mov.reg_name(b)} is not the image base")
    if any(leas[-1].address < k.address < mov.address and k.operands and k.operands[0].type == x86.X86_OP_REG
           and GPR.get(k.reg_name(k.operands[0].reg), (None,))[0] == GPR[k.reg_name(b)][0]
           and k.mnemonic not in ("cmp", "test", "push") for k in seen.values()):
        raise SystemExit(f"indirect jump at 0x{a:x}: the image base register is written after its lea")
    ja = before(mov)
    index = GPR[mov.reg_name(mm.index)][0]
    while ja.mnemonic != "ja":
        ops = ja.operands
        if ja.mnemonic == "cdqe" and index == 0:
            ja = before(ja)
            continue
        if ja.mnemonic == "mov" and ops[0].type == x86.X86_OP_MEM or ja is leas[-1]:
            ja = before(ja)
            continue
        # the index sign-extended from the compared register
        if (ja.mnemonic == "movsxd" and GPR[ja.reg_name(ops[0].reg)][0] == index and ops[1].type == x86.X86_OP_REG):
            index = GPR[ja.reg_name(ops[1].reg)][0]
            ja = before(ja)
            continue
        if not (ja.mnemonic in ("mov", "movzx", "lea", "movsxd") and ops[0].type == x86.X86_OP_REG
                and GPR[ja.reg_name(ops[0].reg)][0] not in (GPR[ja.reg_name(b)][0], index)
                or ja.mnemonic == "lea" and ops[0].reg == b):
            raise SystemExit(f"indirect jump at 0x{a:x} (image-relative table: 0x{ja.address - BASE:x} before it)")
        ja = before(ja)
    cmp = before(ja)
    if not (cmp.mnemonic == "cmp" and cmp.operands[0].type == x86.X86_OP_REG and cmp.operands[1].type == x86.X86_OP_IMM
            and GPR[cmp.reg_name(cmp.operands[0].reg)][0] == index):
        raise SystemExit(f"indirect jump at 0x{a:x} (image-relative table without cmp I, N; ja)")
    cases = [(k, struct.unpack("<I", im.bytes(mm.disp + 4 * k, 4))[0]) for k in range(cmp.operands[1].imm + 1)]
    return mov.address - BASE, mm.index, cases, [add, *restore, jmp], restore


def gpr(insn, reg):
    """The 64-bit register a register operand is part of (None for a non-general register)."""
    return GPR.get(insn.reg_name(reg), (None,))[0]


def relative_table(im, seen, jmp, before):
    """GCC's switch (Wine's builtin DLLs): 'lea T, [rip+tb]', 'movsxd R, dword ptr [T + I*4]', 'add R, T', 'jmp R',
    the entries signed offsets from tb, with other instructions between them (the index zero-extended with
    'movzx I, Ib', loads into other registers). The bound is the nearest 'cmp I, N' + 'ja'/'jae' on the index (or on
    the register it was extended from), in address order before the load. Returns the sorted case targets, or None
    for another shape; a value without a case at run time is the switch's liftBadTarget."""
    jr = jmp.operands[0].reg
    add = before(jmp)
    if not (add.mnemonic == "add" and add.operands[0].type == x86.X86_OP_REG and add.operands[0].reg == jr
            and add.operands[1].type == x86.X86_OP_REG):
        return None
    t = add.operands[1].reg
    k = before(add)
    for _ in range(6):
        if (k.mnemonic == "movsxd" and k.operands[0].type == x86.X86_OP_REG and gpr(k, k.operands[0].reg) == gpr(jmp, jr)
                and k.operands[1].type == x86.X86_OP_MEM):
            break
        if not (k.operands and k.operands[0].type == x86.X86_OP_REG and k.mnemonic in ("mov", "lea", "movzx", "movsxd")
                and gpr(k, k.operands[0].reg) not in (gpr(jmp, jr), gpr(add, t))):
            return None
        k = before(k)
    else:
        return None
    load = k
    mm = load.operands[1].mem
    if mm.scale != 4 or mm.disp or not mm.index or gpr(load, mm.base) != gpr(add, t):
        return None
    leas = sorted((x for x in seen.values() if x.mnemonic == "lea" and x.operands[0].type == x86.X86_OP_REG
                   and gpr(x, x.operands[0].reg) == gpr(add, t) and x.address < load.address), key=lambda x: x.address)
    if not leas or leas[-1].operands[1].mem.base != x86.X86_REG_RIP:
        return None
    tb = leas[-1].address + leas[-1].size + leas[-1].operands[1].mem.disp - BASE
    if im.section_of(tb) not in (".rdata", ".text"):
        return None
    ix = gpr(load, mm.index)
    n = None
    earlier = sorted((x for x in seen.values() if x.address < load.address), key=lambda x: x.address, reverse=True)
    for j, x in enumerate(earlier):
        if x.mnemonic in ("ja", "jae") and j + 1 < len(earlier):
            c = earlier[j + 1]
            if (c.mnemonic == "cmp" and c.address + c.size == x.address and c.operands[0].type == x86.X86_OP_REG
                    and gpr(c, c.operands[0].reg) == ix and c.operands[1].type == x86.X86_OP_IMM):
                n = (c.operands[1].imm & ((1 << (8 * c.operands[0].size)) - 1)) + (1 if x.mnemonic == "ja" else 0)
                break
        if x is leas[-1]:
            continue
        if any(gpr(x, r) == ix for r in x.regs_access()[1]):
            if (x.mnemonic in ("movzx", "mov", "movsxd") and x.operands[1].type == x86.X86_OP_REG
                    and gpr(x, x.operands[1].reg) is not None):
                ix = gpr(x, x.operands[1].reg)  # the index extended or copied from a register
                continue
            if x.mnemonic == "lea" and gpr(x, x.operands[0].reg) == ix:
                return None
            return None
    if n is None or n <= 0 or n > 4096:
        return None
    text = im.section(".text")
    targets = sorted({(tb + struct.unpack("<i", im.bytes(tb + 4 * k, 4))[0]) % 2**32 for k in range(n)})
    if any(not (text[0] <= x < text[0] + text[1]) for x in targets):
        return None
    return targets


def two_level_table(im, seen, jmp, before):
    """Spider-Man2.exe's image-relative switches in their other shapes: 'jmp R' after 'add R, B' with B the image base
    (its last 'lea B, [rip+d]' before the table load points at the base) and 'mov R32, dword ptr [B + I*4 + t2]', with
    other instructions in between (a reload of B, register moves), optionally indexed through a byte table
    'movzx I, byte ptr [B' + J + t1]' (two-level). The bound is the nearest 'cmp X, N' + 'ja' (cases 0..N) or + 'jae'
    (0..N-1) before the load. Returns the sorted case targets (RVAs, every t2[k] or t2[t1[k]]), or None for another
    shape. The instructions run as they are; the jmp becomes a switch over the computed target."""
    jr = jmp.operands[0].reg
    a = jmp.address - BASE
    k = before(jmp)
    hops = 0
    while not (k.mnemonic == "add" and k.operands[0].type == x86.X86_OP_REG and k.operands[0].reg == jr
               and k.operands[1].type == x86.X86_OP_REG):
        hops += 1
        # between add and jmp: writes of other general registers (0x1527401 'xor esi, esi', 0x367078b
        # 'lea esi, [r14 + 1]'), stores not addressed through R (0x30abd48), vector zeroing (0x2df070f)
        other = (k.mnemonic in ("mov", "pop", "add", "lea", "xor") and k.operands and k.operands[0].type == x86.X86_OP_REG
                 and GPR.get(k.reg_name(k.operands[0].reg), (None,))[0] != GPR[jmp.reg_name(jr)][0])
        store = (k.mnemonic == "mov" and k.operands[0].type == x86.X86_OP_MEM and k.operands[1].type == x86.X86_OP_REG
                 and gpr(k, k.operands[1].reg) != gpr(jmp, jr)
                 and gpr(k, k.operands[0].mem.base) != gpr(jmp, jr) and gpr(k, k.operands[0].mem.index) != gpr(jmp, jr))
        vector = k.mnemonic in ("vxorps", "xorps", "vxorpd", "xorpd") and all(
            o.type == x86.X86_OP_REG and gpr(k, o.reg) is None for o in k.operands)
        if hops > 6 or not (other or store or vector):
            return None
        k = before(k)
    add = k
    b = add.operands[1].reg
    k = before(add)
    while not (k.mnemonic == "mov" and k.operands[0].type == x86.X86_OP_REG and k.operands[1].type == x86.X86_OP_MEM
               and k.operands[0].size == 4 and GPR[k.reg_name(k.operands[0].reg)][0] == GPR[jmp.reg_name(jr)][0]):
        if not (k.mnemonic == "lea" and k.operands[0].reg == b) and not (
                k.mnemonic in ("mov", "lea", "movzx", "movsxd") and k.operands[0].type == x86.X86_OP_REG
                and gpr(k, k.operands[0].reg) not in (gpr(jmp, jr), gpr(add, b))):
            return None
        k = before(k)
    mov = k
    mm = mov.operands[1].mem
    if mm.scale != 4 or not mm.index:
        return None
    def image_base(reg, at):
        leas = [x for x in seen.values() if x.mnemonic == "lea" and x.operands[0].type == x86.X86_OP_REG
                and GPR.get(x.reg_name(x.operands[0].reg), (None,))[0] == GPR[x.reg_name(reg)][0] and x.address < at]
        leas.sort(key=lambda x: x.address)
        return bool(leas) and leas[-1].operands[1].mem.base == x86.X86_REG_RIP and (
            leas[-1].address + leas[-1].size + leas[-1].operands[1].mem.disp == BASE)
    # the base: the register the load and the add share (the table's displacement is an image RVA, so it can only be
    # the image base; 0x14b5603 loaded it long before, on another path than the function's later leas of it), or
    # two registers whose last leas point at the base (0x29cd8c7). A wrong base at run time is the switch's
    # liftBadTarget.
    if not ((mm.base == b and add.reg_name(b) == mov.reg_name(mm.base))
            or (image_base(mm.base, mov.address) and image_base(b, add.address))):
        return None
    def constant_operand(x, k):
        """The value of x's operand k: an immediate, or a register whose nearest earlier write in address order is
        'mov R32, imm' (0x2c86da9 'cmp eax, r15d' after 'mov r15d, 5')."""
        o = x.operands[k]
        if o.type == x86.X86_OP_IMM:
            return o.imm
        if o.type != x86.X86_OP_REG or gpr(x, o.reg) is None:
            return None
        r = gpr(x, o.reg)
        for w in sorted((y for y in seen.values() if y.address < x.address), key=lambda y: y.address, reverse=True):
            if any(gpr(w, q) == r for q in w.regs_access()[1]):
                if (w.mnemonic == "mov" and w.operands[0].type == x86.X86_OP_REG and w.operands[1].type == x86.X86_OP_IMM
                        and w.operands[0].size == 4):
                    return w.operands[1].imm
                return None
        return None
    t2 = mm.disp
    byte = None
    k = before(mov)
    if (k.mnemonic == "movzx" and k.operands[1].type == x86.X86_OP_MEM and k.operands[1].size == 1
            and GPR[k.reg_name(k.operands[0].reg)][0] == GPR[k.reg_name(mm.index)][0]):
        # the byte table's base: the dword table's (the same image base; 0x490ba0d's block is entered from a path
        # whose last 'lea rdx' in address order is another), as base or index (0x509a41d 'byte ptr [rax + r13 + t1]')
        bm = k.operands[1].mem
        if bm.scale != 1 or not (gpr(mov, mm.base) in (gpr(k, bm.base), gpr(k, bm.index)) or image_base(bm.base, k.address)):
            return None
        byte = bm.disp
    def scanned():
        """No bound in the code (an index the compiler knows is small: a loop counter 0x926380, a sum of flag bits
        0x45f5480, a byte table's entries 0x490b93e): the table's entries up to the first that is not an address of
        the function before the table (MSVC puts a function's tables after its code). A target past them at run time
        is the switch's liftBadTarget."""
        lo, out = min(seen), []
        while True:
            t = struct.unpack("<I", im.bytes(t2 + 4 * len(out), 4))[0]
            if not (lo <= t < t2):
                return sorted(set(out))
            out.append(t)
    # the bound: the nearest cmp + ja/jae before the load
    k = before(mov)
    n = None
    for _ in range(24):
        if k.mnemonic in ("ja", "jae"):
            c = before(k)
            bound = constant_operand(c, 1) if c.mnemonic == "cmp" else None
            if bound is None:
                return None
            n = bound + (1 if k.mnemonic == "ja" else 0)
            break
        if k.mnemonic.startswith("j") or k.mnemonic in ("call", "ret"):
            break
        k = before(k)
    if n is None:
        # an index bounded once and reused by later switches (0x31505c0's 'cmp r10d, 0xf' for 0x3150612 and
        # 0x3150739): the nearest earlier 'cmp I, N' + ja/jae on the index register, in address order, with no
        # instruction between it and the load writing the index register. A value without a case at run time is
        # the switch's liftBadTarget.
        if byte is not None:
            return scanned() or None
        ix = gpr(mov, mm.index)
        earlier = sorted((x for x in seen.values() if x.address < mov.address), key=lambda x: x.address, reverse=True)
        for j, x in enumerate(earlier):
            if (x.mnemonic in ("ja", "jae") and j + 1 < len(earlier) and earlier[j + 1].mnemonic == "cmp"
                    and earlier[j + 1].address + earlier[j + 1].size == x.address
                    and earlier[j + 1].operands[0].type == x86.X86_OP_REG
                    and gpr(earlier[j + 1], earlier[j + 1].operands[0].reg) == ix
                    and constant_operand(earlier[j + 1], 1) is not None):
                n = constant_operand(earlier[j + 1], 1) + (1 if x.mnemonic == "ja" else 0)
                break
            if any(gpr(x, r) == ix for r in x.regs_access()[1]):
                if (x.mnemonic in ("mov", "movsxd", "movzx") and x.operands[1].type == x86.X86_OP_REG
                        and gpr(x, x.operands[1].reg) is not None):
                    ix = gpr(x, x.operands[1].reg)  # a copy of the index (0x3150612 'movsxd rax, r10d')
                    continue
                return scanned() or None
        if n is None:
            return scanned() or None
    if n <= 0 or n > 4096:
        return None
    slots = range(n) if byte is None else sorted({im.bytes(byte + j, 1)[0] for j in range(n)})
    targets = sorted({struct.unpack("<I", im.bytes(t2 + 4 * j, 4))[0] for j in slots})
    text = im.section(".text")
    if any(not (text[0] <= t < text[0] + text[1]) for t in targets):
        return None
    return targets


def jump_table(im, seen, jmp, dispatch):
    """MSVC's switch 'cmp I32, N; ja D; lea T, [rip+tb]; movsxd R, dword ptr [T + I*4]; add R, T; jmp R' (the
    already decoded instructions before jmp R), optionally with 'mov reg, imm' that do not write R, stores of other
    registers to memory not addressed through R (0x1e03cef), moves between other registers (0x1c6c74a) or into them
    from memory not addressed through R (0x1c6d5ab), inc / dec of them (0x1c6e0a6), xor zeroing them (0x2121072) and
    xmm register moves (0xfb3ade) between add and jmp. dispatch: --dispatch, opcode table rva -> number of opcodes.
    Returns (movsxd rva, index register, [(case, target rva)], [add, between..., jmp], [between...]): the movsxd
    becomes a switch on the index (read before the between
    instructions, which are emitted there); add, the between instructions and jmp are not emitted at their own
    addresses."""
    a = jmp.address - BASE

    def before(x):
        for k in seen.values():
            if k.address + k.size == x.address:
                return k
        raise SystemExit(f"jump table at 0x{a:x}: no instruction before 0x{x.address - BASE:x}")

    add = before(jmp)
    between = []
    jr = jmp.operands[0].reg
    image_table = image_relative_table(im, seen, jmp, add, before)
    if image_table:
        return image_table

    def reads_jr(x):
        names = [x.reg_name(r) for r in (x.operands[1].reg, x.operands[0].mem.base, x.operands[0].mem.index) if r]
        return any(n not in GPR or GPR[n][0] == GPR[jmp.reg_name(jr)][0] for n in names)

    def other_gpr(x, r):
        return GPR[x.reg_name(r)][0] != GPR[jmp.reg_name(jr)][0]

    while ((add.mnemonic == "mov" and add.operands[1].type == x86.X86_OP_IMM and add.operands[0].type == x86.X86_OP_REG
            and add.operands[0].reg != jr)
           or (add.mnemonic == "mov" and add.operands[0].type == x86.X86_OP_MEM and add.operands[1].type == x86.X86_OP_REG
               and not reads_jr(add))
           or (add.mnemonic == "mov" and all(o.type == x86.X86_OP_REG for o in add.operands)
               and all(other_gpr(add, o.reg) for o in add.operands))
           or (add.mnemonic in ("mov", "lea") and add.operands[0].type == x86.X86_OP_REG
               and add.operands[1].type == x86.X86_OP_MEM and other_gpr(add, add.operands[0].reg)
               and all(other_gpr(add, r) for r in (add.operands[1].mem.base, add.operands[1].mem.index)
                       if r and r != x86.X86_REG_RIP))
           or (add.mnemonic in ("inc", "dec") and add.operands[0].type == x86.X86_OP_REG
               and other_gpr(add, add.operands[0].reg))
           or (add.mnemonic == "xor" and all(o.type == x86.X86_OP_REG for o in add.operands)
               and add.operands[0].reg == add.operands[1].reg and other_gpr(add, add.operands[0].reg))
           or (add.mnemonic in ("movaps", "movups") and all(o.type == x86.X86_OP_REG for o in add.operands))):
        between.insert(0, add)
        add = before(add)
    mov = before(add)
    relea = None
    if (mov.mnemonic == "lea" and add.mnemonic == "add" and add.operands[1].type == x86.X86_OP_REG
            and mov.operands[0].reg == add.operands[1].reg and mov.operands[1].mem.base == x86.X86_REG_RIP):
        relea = mov  # the table base loaded again between movsxd and add (0x1c6c8fa)
        between.insert(0, relea)
        mov = before(mov)
    if mov.mnemonic != "movsxd" or mov.operands[1].type != x86.X86_OP_MEM:
        raise SystemExit(f"indirect jump at 0x{a:x} (not a jump table)")
    mm = mov.operands[1].mem
    # between ja (which consumed the flags) and movsxd: the table base's lea, register moves, loads and leas into
    # registers other than the base and index (0xf7add2, 0x10541c2, movzx 0x1c57bde), register adds that leave the index
    # alone, immediate adds and moves to other registers (0x1054464, 0x1a678ae) and anything writing an xmm register (0x2219e6a); without a lea there, the base is the
    # function's one lea of it
    # 0x12785da also computes an unrelated pointer index with sub/shr/imul; its table base is reused before its lea.
    # or, instead of cmp / ja, the index capped by 'mov I, N; cmovCC I, R' (0x183e5d): cases 0..N, others abort
    # or masked by 'and I, 2^k - 1' (zlib's inflate block type 0x11fff1): cases 0..2^k - 1
    # or, instead of a bound, the index fetched as a byte (an interpreter's opcode, 'movzx I, byte ptr [P]; inc P'):
    # the cases are the --dispatch count of that table
    lea = None
    bound = None
    fetch = False
    ja = before(mov)
    while ja.mnemonic != "ja":
        ops = ja.operands
        if (ja.mnemonic == "movzx" and ops[1].type == x86.X86_OP_MEM and ops[1].size == 1
                and GPR[ja.reg_name(ops[0].reg)][0] == GPR[ja.reg_name(mm.index)][0]):
            fetch = True
            break
        if ja.mnemonic in ("inc", "dec") and ops[0].type == x86.X86_OP_REG and GPR[ja.reg_name(ops[0].reg)][0] not in (
                GPR[ja.reg_name(mm.base)][0], GPR[ja.reg_name(mm.index)][0]):
            ja = before(ja)
            continue
        if (ja.mnemonic == "and" and ops[0].type == x86.X86_OP_REG and ops[1].type == x86.X86_OP_IMM
                and GPR[ja.reg_name(ops[0].reg)][0] == GPR[ja.reg_name(mm.index)][0]
                and ops[1].imm > 0 and (ops[1].imm + 1) & ops[1].imm == 0):
            bound = ops[1].imm
            break
        if ja.mnemonic.startswith("cmov") and GPR[ja.reg_name(ops[0].reg)][0] == GPR[ja.reg_name(mm.index)][0]:
            cap = before(ja)
            if not (cap.mnemonic == "mov" and cap.operands[0].reg == ops[0].reg
                    and cap.operands[1].type == x86.X86_OP_IMM):
                raise SystemExit(f"indirect jump at 0x{a:x} (not a jump table)")
            bound = cap.operands[1].imm
            break
        if ja.mnemonic == "lea" and ops[0].reg == mm.base and lea is None:
            lea = ja
        elif (lea is not None and ja.mnemonic == "mov" and ops[0].type == x86.X86_OP_REG
              and GPR[ja.reg_name(ops[0].reg)][0] == GPR[ja.reg_name(mm.base)][0]):
            pass  # the base register's earlier value, before its lea (0x94f62a)
        elif not ((ja.mnemonic == "mov" and all(o.type == x86.X86_OP_REG for o in ops))
                  or (ja.mnemonic in ("mov", "movzx", "lea") and ops[0].type == x86.X86_OP_REG and ops[1].type == x86.X86_OP_MEM
                      and GPR[ja.reg_name(ops[0].reg)][0] not in (GPR[ja.reg_name(mm.base)][0],
                                                                   GPR[ja.reg_name(mm.index)][0]))
                  or (ja.mnemonic == "add" and all(o.type == x86.X86_OP_REG for o in ops) and ops[0].reg != mm.index)
                  or (ja.mnemonic in ("add", "mov") and ops[0].type == x86.X86_OP_REG and ops[1].type == x86.X86_OP_IMM
                      and GPR[ja.reg_name(ops[0].reg)][0] not in (GPR[ja.reg_name(mm.base)][0],
                                                                 GPR[ja.reg_name(mm.index)][0]))
                  or (ja.mnemonic in ("sub", "shr", "shl", "sar", "imul") and len(ops) >= 2
                      and ops[0].type == x86.X86_OP_REG
                      and GPR[ja.reg_name(ops[0].reg)][0] != GPR[ja.reg_name(mm.index)][0]
                      and (lea is not None or GPR[ja.reg_name(ops[0].reg)][0] != GPR[ja.reg_name(mm.base)][0]))
                  or (ja.mnemonic == "xor" and all(o.type == x86.X86_OP_REG for o in ops)
                      and ops[0].reg == ops[1].reg
                      and GPR[ja.reg_name(ops[0].reg)][0] not in (GPR[ja.reg_name(mm.base)][0],
                                                               GPR[ja.reg_name(mm.index)][0]))  # 1c11e00 clears eax.
                  or (ops and ops[0].type == x86.X86_OP_REG and ja.reg_name(ops[0].reg).startswith("xmm"))):
            raise SystemExit(f"indirect jump at 0x{a:x} (not a jump table)")
        ja = before(ja)
    base = mm.base
    if lea is None and fetch:
        # an interpreter keeps the base in a register loaded by leas of its one table, directly or through a copy
        # ('lea rcx, [rip+tb]; ...; mov r13, rcx'; 'lea r13, [rip+tb]')
        def rip_leas(r):
            return [k for k in seen.values() if k.mnemonic == "lea" and k.operands[0].reg == r
                    and k.operands[1].mem.base == x86.X86_REG_RIP]
        leas = rip_leas(base) + [k for c in seen.values() if c.mnemonic == "mov" and c.operands[0].type == x86.X86_OP_REG
                                 and c.operands[0].reg == base and c.operands[1].type == x86.X86_OP_REG
                                 for k in rip_leas(c.operands[1].reg)]
        if len({k.address + k.size + k.operands[1].mem.disp for k in leas}) != 1:
            raise SystemExit(f"indirect jump at 0x{a:x}: no unique table of the base register")
        lea = leas[0]
        base = lea.operands[0].reg
    elif lea is None:
        leas = sorted((k for k in seen.values() if k.mnemonic == "lea" and k.operands[0].reg == base),
                      key=lambda k: k.address)
        if not leas:
            raise SystemExit(f"indirect jump at 0x{a:x}: no lea of the table base")
        lea = leas[0]
        if len(leas) > 1:
            # several switches of one function hoist their bases into one register (0x2120fd4, 0x21210e5): the last
            # lea before the jump, with no other write of the base between them
            lea = [k for k in leas if k.address < jmp.address][-1]
            if any(lea.address < k.address < mov.address and k.operands and k.operands[0].type == x86.X86_OP_REG
                   and GPR.get(k.reg_name(k.operands[0].reg), (None,))[0] == GPR[k.reg_name(base)][0]
                   and k.mnemonic not in ("cmp", "test") for k in seen.values()):
                raise SystemExit(f"indirect jump at 0x{a:x}: the table base is written after its lea "
                                 f"0x{lea.address - BASE:x}")
    if fetch:
        tb = lea.address + lea.size + lea.operands[1].mem.disp - BASE
        if tb not in dispatch:
            raise SystemExit(f"indirect jump at 0x{a:x}: opcode table 0x{tb:x} without --dispatch")
        bound = dispatch[tb] - 1
    elif bound is None:
        cmp = before(ja)
        while cmp.mnemonic in ("mov", "ja"):  # stores, moves and a second ja (0x94f61b) leave the flags alone
            cmp = before(cmp)
        if not (cmp.mnemonic == "cmp" and cmp.operands[1].type == x86.X86_OP_IMM):
            raise SystemExit(f"indirect jump at 0x{a:x} (not a jump table)")
        bound = cmp.operands[1].imm
    r = jmp.operands[0].reg
    if add.mnemonic != "add":
        raise SystemExit(f"indirect jump at 0x{a:x} (not a jump table)")
    if not (add.operands[0].reg == r and mov.operands[0].reg == r and lea.operands[1].mem.base == x86.X86_REG_RIP
            and base == lea.operands[0].reg and add.operands[1].reg == mm.base and mm.scale == 4 and not mm.disp):
        raise SystemExit(f"indirect jump at 0x{a:x} (not a jump table)")
    tb = lea.address + lea.size + lea.operands[1].mem.disp - BASE
    if relea is not None and relea.address + relea.size + relea.operands[1].mem.disp - BASE != tb:
        raise SystemExit(f"indirect jump at 0x{a:x} (not a jump table)")
    cases = []
    for k in range(bound + 1):
        e = struct.unpack("<i", im.bytes(tb + 4 * k, 4))[0]
        cases.append((k, tb + e))
    return mov.address - BASE, mm.index, cases, [add] + between + [jmp], between


def d_is_mem_reg(ops):
    """bt/bts/btr/btc with a memory destination and a register bit offset (bit string addressing)."""
    return len(ops) == 2 and ops[0].type == x86.X86_OP_MEM and ops[1].type == x86.X86_OP_REG


def is_ret(insn):
    # Capstone calls F3 C3 "repz ret" (GTA 23eabff); the prefix does not change RET's transfer.
    return insn.id == x86.X86_INS_RET


def function_insns(im, md, rva, sites=(), executed=None, cuts=(), open_sites=False, dispatch=None, stops=()):
    """The function's instructions in address order: everything reachable from rva through jumps, so chunks that
    the obfuscation scattered and chained with jmp belong to the function. Returns (insns, pseudo, tails):
    pseudo maps the first instruction of a disguised transfer to ("ret",) for the fake return
    'lea rsp,[rsp+8]; jmp [rsp-8]' or ("jmp", target) for the fake jump 'push R; lea R,[rip+d]; xchg [rsp],R; ret'
    (either return ending; the rest of the pattern is in skip, not emitted); tails are jmp instructions to another function's .pdata
    entry or to a cut (--call or --extern) function, which may be a leaf without one (tail calls)."""

    def at(a):
        i = next(md.disasm(im.bytes(a, 16), BASE + a), None)
        if i is None:
            raise SystemExit(f"undecodable bytes at 0x{a:x}")
        return i

    def register_jump(a, i):
        def prior(x):
            for k in seen.values():
                if k.address + k.size == x.address:
                    return k
            raise SystemExit(f"no instruction before 0x{x.address - BASE:x}")
        try:
            jt = jump_table(im, seen, i, dispatch or {})
        except SystemExit as failure:
            try:
                targets = two_level_table(im, seen, i, prior)
                if targets is None:
                    targets = relative_table(im, seen, i, prior)
            except SystemExit:
                targets = None
            if targets is not None:
                pseudo[a] = ("goto_table", targets)
                todo.extend(targets)
                return
            # not a jump table: the --site's targets, else liftBadTarget
            if not open_sites and a not in sites:
                raise failure
            tails.add(a)
            return
        pseudo[jt[0]] = ("switch",) + jt[1:]
        for k in jt[3]:
            seen[k.address - BASE] = k
            skip.add(k.address - BASE)
        todo.extend(t for _, t in jt[2])

    seen, pseudo, skip, tails, todo, pending = {}, {}, set(), set(), [rva], []
    while todo or pending:
        if not todo:
            a = pending.pop(0)
            register_jump(a, seen[a])
            continue
        a = todo.pop()
        while a not in seen:
            i = at(a)
            seen[a] = i
            if a in stops:
                pseudo[a] = ("ret",)
                break
            if i.mnemonic == "lea" and i.op_str == "rsp, [rsp + 8]":
                j = at(a + i.size)
                if j.mnemonic == "jmp" and j.op_str == "qword ptr [rsp - 8]":
                    pseudo[a] = ("ret",)
                    seen[j.address - BASE] = j
                    skip.add(j.address - BASE)
                    break
            if i.mnemonic == "push" and i.operands[0].type == x86.X86_OP_REG:
                r = i.op_str
                l1 = at(a + i.size)
                if (l1.mnemonic == "lea" and l1.op_str.startswith(f"{r}, ")
                        and l1.operands[1].mem.base == x86.X86_REG_RIP):
                    x1 = at(l1.address - BASE + l1.size)
                    if x1.mnemonic == "xchg" and x1.op_str == f"qword ptr [rsp], {r}":
                        r1 = at(x1.address - BASE + x1.size)
                        rest = [r1]
                        if r1.mnemonic == "lea" and r1.op_str == "rsp, [rsp + 8]":
                            r2 = at(r1.address - BASE + r1.size)
                            if r2.mnemonic == "jmp" and r2.op_str == "qword ptr [rsp - 8]":
                                rest.append(r2)
                        elif not is_ret(r1):
                            rest = []
                        if not rest or (len(rest) == 1 and not is_ret(r1)):
                            raise SystemExit(f"push/lea/xchg without ret at 0x{a:x} (pushed return address)")
                        t = l1.address + l1.size + l1.operands[1].mem.disp - BASE
                        pseudo[a] = ("jmp", t)
                        for k in (l1, x1, *rest):
                            seen[k.address - BASE] = k
                            skip.add(k.address - BASE)
                        todo.append(t)
                        break
            if i.group(capstone.CS_GRP_JUMP):
                op = i.operands[0]
                if (i.mnemonic == "jmp" and op.type == x86.X86_OP_MEM and op.mem.base == x86.X86_REG_RIP
                        and (im.section_of(i.address + i.size + op.mem.disp - BASE) == ".idata"
                             or i.address + i.size + op.mem.disp - BASE in imports())):
                    tails.add(a)
                    break
                if i.mnemonic == "jmp" and op.type == x86.X86_OP_MEM and a in sites:
                    tails.add(a)
                    break
                if op.type != x86.X86_OP_IMM and executed is not None and a not in executed:
                    break  # emitted as liftUnreached
                if i.mnemonic == "jmp" and op.type == x86.X86_OP_MEM and open_sites:
                    tails.add(a)
                    break
                if op.type == x86.X86_OP_REG and i.mnemonic == "jmp":
                    # analysed once everything else reachable is decoded: the bound's cmp and the table base's lea
                    # may be on a path decoded later (0xa0d006's 'cmp ecx, 5; ja' falls into a block other paths
                    # jump to)
                    pending.append(a)
                    break
                if op.type != x86.X86_OP_IMM:
                    raise SystemExit(f"indirect jump at 0x{a:x}")
                t = op.imm - BASE
                if i.mnemonic == "jmp" and t != rva and (is_entry(im, t) or t in cuts):
                    tails.add(a)
                    break
                todo.append(t)
                if i.mnemonic == "jmp":
                    break
            if is_ret(i) or i.mnemonic in ("int3", "ud2") or noreturn_call(i):
                break
            a += i.size
    order = sorted(seen)
    for p, q in zip(order, order[1:]):
        if p + seen[p].size > q:
            j = seen[p]
            # 'eb ff': a short jmp to its own second byte, which starts the next instruction (each statement has its own
            # label, so both translate in address order)
            if not (j.mnemonic == "jmp" and j.size == 2 and q == p + 1 and j.operands[0].type == x86.X86_OP_IMM
                    and j.operands[0].imm - BASE == q):
                raise SystemExit(f"overlapping instructions at 0x{p:x} and 0x{q:x}")
    return [seen[a] for a in order], pseudo, skip, tails


class Lifter:
    def __init__(self, prog, rva):
        self.prog, self.im, self.md = prog, prog.im, prog.md
        self.entry = rva
        self.insns, self.pseudo, self.skip, self.tails = function_insns(self.im, self.md, rva, prog.sites,
                                                                        prog.executed, set(prog.calls) | prog.externs,
                                                                        prog.open_sites, prog.dispatch, prog.stops)
        self.calls, self.icalls, self.globals, self.sites = prog.calls, prog.icalls, prog.globals, prog.sites
        self.out = []
        self.probe = rva in prog.probes
        self.slotregs = {}  # register -> import slot it was loaded from (mov r, [rip+slot]; call r)

    def const(self, rva, size):
        return self.prog.const(rva, size)

    def reg(self, r):
        return self.md.reg_name(r)

    def addr(self, i, op, taken=False):
        m = op.mem
        if m.base == x86.X86_REG_RIP:
            target = i.address + i.size + m.disp - BASE
            if target in self.globals:
                return f"reinterpret_cast<uint64_t>({self.globals[target]})"
            if (taken and (self.entry in self.prog.takens or self.prog.lift_taken) and self.im.section_of(target) == ".text"
                    and (is_entry(self.im, target) or self.im.func_index(target) is None)
                    and target not in self.calls and target not in self.prog.externs):
                self.prog.need(target)
            if not taken and self.prog.text_pool and op.size == 8 and self.im.section_of(target) == ".text":
                v = (self.im.u64(target) - BASE) % 2**64
                if self.im.section_of(v) == ".text" and v not in self.calls and v not in self.prog.externs:
                    self.prog.need(v)
            if self.im.section_of(target) != ".rdata":
                return f"G({target:#x}ull)"
            if taken and self.prog.vtables_global and self.im.section_of((self.im.u64(target) - BASE) % 2**64) == ".text":
                return f"G({target:#x}ull)"
            if self.prog.rdata_global:
                end = target + (0x10 if taken else op.size)
                for lo, hi in RDATA_RUNTIME:
                    if lo < end and target < hi:
                        raise SystemExit(f".rdata 0x{target:x} at 0x{i.address - BASE:x} is written at run time "
                                         f"(0x{lo:x}-0x{hi:x}); the player's exe holds other bytes there")
                return f"G({target:#x}ull)"
            # an address taken with lea is indexed (tables): copy the RDATA_WINDOW bytes from it, not the operand size
            size = min(RDATA_WINDOW, self.im.section_end(target) - target) if taken else op.size
            return f"reinterpret_cast<uint64_t>({self.const(target, size)})"
        parts = []
        if m.base:
            parts.append(f"g[{GPR[self.reg(m.base)][0]}]")
        if m.index:
            parts.append(f"g[{GPR[self.reg(m.index)][0]}] * {m.scale}")
        if m.disp:
            parts.append(f"{m.disp & 0xffffffffffffffff:#x}ull")
        if m.segment:
            if self.reg(m.segment) != "gs" or self.prog.gs is None:
                raise SystemExit(f"segment operand at 0x{i.address - BASE:x} (gs needs --gs)")
            parts.insert(0, f"reinterpret_cast<uint64_t>({self.prog.gs})")
        return "(" + " + ".join(parts or ["0"]) + ")"

    # a LOCK-prefixed instruction's memory operand, for simd::locked* (tse/simd.h)
    def lptr(self, i, op):
        if op.type != x86.X86_OP_MEM:
            raise SystemExit(f"LOCK {i.mnemonic} without a memory operand at 0x{i.address - BASE:x}")
        return f"reinterpret_cast<void*>(P({self.addr(i, op)}, {op.size}))"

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
        if op is VEX_DEST:
            return "vt"
        if isinstance(op, HalfOp):
            n = self.reg(op.reg)
            return f"{'xh' if op.hi else 'x'}[{int(n[3:])}]"
        n = self.reg(op.reg)
        if not n.startswith("xmm"):
            raise SystemExit(f"expected xmm, got {n}")
        return f"x[{int(n[3:])}]"

    def xsrc128(self, i, op):
        return self.xreg(op) if op.type == x86.X86_OP_REG else f"ld128({self.addr(i, op)})"

    def xsrc32(self, i, op):
        return self.xreg(op) if op.type == x86.X86_OP_REG else f"simd::load_ss(reinterpret_cast<const float*>(P({self.addr(i, op)})))"

    def xsrc64(self, i, op):
        return (self.xreg(op) if op.type == x86.X86_OP_REG else
                f"simd::castpd_ps(simd::load_sd(reinterpret_cast<const double*>(P({self.addr(i, op)}, 8))))")

    def flags_logic(self, res, bits):
        r = f"(({res}) & {MASK[bits]})"
        return (f"zf = {r} == 0; sf = ({r} >> {bits - 1}) & 1; pf = parity8(static_cast<uint8_t>({r}));")

    def emit(self, s):
        self.out.append("    " + s)

    def lift(self):
        targets = set()
        inside = {i.address - BASE for i in self.insns}
        for i, n in zip(self.insns, self.insns[1:]):
            if i.mnemonic == "push" and is_ret(n) and n.address == i.address + i.size:
                raise SystemExit(f"push; ret jump at 0x{i.address - BASE:x} (code overwritten in the dump, e.g. 0x149060)")
        for i in self.insns:
            a = i.address - BASE
            if a in self.skip or a in self.tails:
                continue
            if self.prog.executed is not None and a not in self.prog.executed:
                continue
            if a in self.pseudo:
                if self.pseudo[a][0] == "jmp":
                    targets.add(self.pseudo[a][1])
                if self.pseudo[a][0] == "switch":
                    targets |= {t for _, t in self.pseudo[a][2]}
                if self.pseudo[a][0] == "goto_table":
                    targets |= set(self.pseudo[a][1])
                continue
            if i.group(capstone.CS_GRP_JUMP) and i.operands[0].type == x86.X86_OP_IMM:
                targets.add(i.operands[0].imm - BASE)
        if targets - inside or targets & self.skip:
            raise SystemExit(f"jump targets outside the decoded code: {sorted(targets - inside | targets & self.skip)}")
        # chunks below the entry come first in address order
        if self.insns[0].address - BASE != self.entry:
            targets.add(self.entry)
            self.out.append(f"    goto L{self.entry:x};")
        for i in self.insns:
            a = i.address - BASE
            if a in targets:
                self.out.append(f"L{a:x}:")
            if a in self.skip:
                continue
            self.out.append(f"    // {a:x}: {i.mnemonic} {i.op_str}".rstrip())
            if self.prog.executed is not None and a not in self.prog.executed:
                self.emit(f"liftUnreached({a:#x});")
                continue
            if self.probe:
                self.emit(f"liftProbe({a:#x}, g, reinterpret_cast<const uint8_t*>(x));")
            if a in self.pseudo:
                p = self.pseudo[a]
                if p[0] == "goto_table":
                    r = GPR[self.reg(i.operands[0].reg)][0]
                    cases = " ".join(f"case {t:#x}: goto L{t:x};" for t in p[1])
                    self.emit(f"switch (liftCode(g[{r}])) {{ {cases} default: liftBadTarget({a:#x}, liftCode(g[{r}])); }}")
                    continue
                if p[0] == "switch":
                    r = GPR[self.reg(i.operands[0].reg)][0]
                    x = f"g[{GPR[self.reg(p[1])][0]}]"
                    cases = " ".join(f"case {k}: g[{r}] = G({t:#x}ull); goto L{t:x};" for k, t in p[2])
                    self.emit(f"{{ uint64_t jtIndex = {x};")
                    for k in p[4]:
                        self.out.append(f"    // {k.address - BASE:x}: {k.mnemonic} {k.op_str}".rstrip())
                        self.one(k)
                    self.emit(f"switch (jtIndex) {{ {cases} default: liftBadTarget({a:#x}, jtIndex); }} }}")
                    continue
                if self.prog.guard_stack and p[0] == "jmp":
                    # Native push/lea/xchg/return guards restore the register but retain both ordered stack writes.
                    if (i.mnemonic != "push" or i.operands[0].type != x86.X86_OP_REG
                            or i.operands[0].size != 8 or i.op_str == "rsp"):
                        raise SystemExit(f"unsupported --guard-stack transfer at 0x{a:x}")
                    reg = GPR[self.reg(i.operands[0].reg)][0]
                    self.emit(f"{{ g[4] -= 8; wr<uint64_t>(g[4],g[{reg}]); "
                              f"g[{reg}] = G({p[1]:#x}ull); const auto saved = rd<uint64_t>(g[4]); "
                              f"wr<uint64_t>(g[4],g[{reg}]); g[{reg}] = saved; g[4] += 8; }}")
                self.emit("goto Lret;" if p[0] == "ret" else f"goto L{p[1]:x};")
                continue
            self.one(i)
        return self.out

    def one(self, i):
        m, ops = i.mnemonic, i.operands
        E = self.emit
        rva = i.address - BASE
        if m == "int" and ops[0].imm == 0x29:  # __fastfail: the process ends
            E("__builtin_trap();")
            return
        if m == "pause" and self.prog.pause:
            E(self.prog.pause)
            return
        stores = {f"rep stos{suffix}": bits for suffix, bits in (("b", 8), ("w", 16), ("d", 32), ("q", 64))}
        if m in stores and i.addr_size == 8:
            # Win64 requires DF0; MSM2 audio4dc0ebb uses REP STOSD. String stores
            # preserve comparison flags and RAX; every element passes through P().
            bits = stores[m]
            E(f"while (g[1]) {{ wr<{UTYPE[bits]}>(g[7], static_cast<{UTYPE[bits]}>(g[0])); "
              f"g[7] += {bits // 8}; --g[1]; }}")
            return
        copies = {f"rep movs{suffix}": bits for suffix, bits in (("b", 8), ("w", 16), ("d", 32), ("q", 64))}
        if m in copies and i.addr_size == 8:
            # DF clear (Win64): element by element forward, rcx counts down; flags unchanged
            bits = copies[m]
            E(f"while (g[1]) {{ wr<{UTYPE[bits]}>(g[7], rd<{UTYPE[bits]}>(g[6])); g[6] += {bits // 8}; g[7] += {bits // 8}; --g[1]; }}")
            return
        singles = {f"movs{suffix}": bits for suffix, bits in (("b", 8), ("w", 16), ("d", 32), ("q", 64))}
        singles.update({f"stos{suffix}": bits for suffix, bits in (("b", 8), ("w", 16), ("d", 32), ("q", 64))})
        string = (len(ops) == 2 and ops[0].type == x86.X86_OP_MEM and ops[0].mem.base == x86.X86_REG_RDI
                  and ((m.startswith("movs") and ops[1].type == x86.X86_OP_MEM and ops[1].mem.base == x86.X86_REG_RSI)
                       or (m.startswith("stos") and ops[1].type == x86.X86_OP_REG)))
        if m in singles and string and i.addr_size == 8 and not i.prefix[0]:
            # one element, DF clear (Win64); flags unchanged (Wine's sse2_memmove aligns with movsb/movsw/movsd)
            bits = singles[m]
            if m.startswith("movs"):
                E(f"wr<{UTYPE[bits]}>(g[7], rd<{UTYPE[bits]}>(g[6])); g[6] += {bits // 8}; g[7] += {bits // 8};")
            else:
                E(f"wr<{UTYPE[bits]}>(g[7], static_cast<{UTYPE[bits]}>(g[0])); g[7] += {bits // 8};")
            return
        if m == "crc32":
            d, s = ops
            bits = s.size * 8
            E(self.iwrite(i, d, f"static_cast<uint64_t>(liftCrc32c(static_cast<uint32_t>({self.iread(i, d)}), {self.iread(i, s)}, {bits}))"))
            return
        if m == "dpps":
            d, s, k = ops
            E(f"{self.xreg(d)} = liftDpps({self.xreg(d)}, {self.xsrc128(i, s)}, {k.imm});")
            return
        if m == "sqrtpd":
            d, s = ops
            E(f"{self.xreg(d)} = simd::castpd_ps(simd::sqrt_pd(simd::castps_pd({self.xsrc128(i, s)})));")
            return
        strings = {f"{rep} {op}{suffix}": (op, bits)
                   for rep, op in (("repne", "scas"), ("repe", "cmps"))
                   for suffix, bits in (("b", 8), ("w", 16), ("d", 32), ("q", 64))}
        if m in strings and i.addr_size == 8:
            # GTA 23ed471/23ea923/23eae9c use the Win64 ABI's clear direction flag.
            # Zero RCX leaves flags unchanged; decrement/increment do not alter comparison flags.
            op, bits = strings[m]
            left = f"rd<{UTYPE[bits]}>(g[6])" if op == "cmps" else f"g[0] & {MASK[bits]}"
            advance = f"g[6] += {bits // 8}; " if op == "cmps" else ""
            stop = "!zf" if op == "cmps" else "zf"
            E(f"while (g[1]) {{ const uint64_t aa = {left}, bb = rd<{UTYPE[bits]}>(g[7]); "
              f"const uint64_t rr = (aa - bb) & {MASK[bits]}; cf = aa < bb; "
              f"of = (((aa ^ bb) & (aa ^ rr)) >> {bits - 1}) & 1; "
              + self.flags_logic("rr", bits) + f" {advance}g[7] += {bits // 8}; --g[1]; if ({stop}) break; }}")
            return
        if m in ("mfence", "sfence"):
            # sfence orders stores (non-temporal ones; the translation's stores are ordinary): a full fence is a
            # stronger ordering with the same results (GFSDK_SSAO_D3D11.win64.dll 0x28f5b)
            E("simd::mfence();")
            return
        if m == "clflush":
            E(f"simd::clflush(reinterpret_cast<const void*>({self.addr(i, ops[0])}));")
            return
        if m in ("nop", "pause") or m.startswith("nop"):
            return
        if m in ("int3", "ud2"):
            E("std::abort();")
            return
        if m.startswith("v"):
            self.vex(i)
            return
        if m in ("movaps", "movups", "movdqa", "movdqu", "movapd", "movupd", "movntdq", "movntps", "movntpd"):
            d, s = ops
            if d.type == x86.X86_OP_REG:
                E(f"{self.xreg(d)} = {self.xsrc128(i, s)};")
            else:
                E(f"st128({self.addr(i, d)}, {self.xreg(s)});")
            return
        if m == "movss":
            d, s = ops
            if d.type == x86.X86_OP_REG and s.type == x86.X86_OP_REG:
                E(f"{self.xreg(d)} = simd::move_ss({self.xreg(d)}, {self.xreg(s)});")
            elif d.type == x86.X86_OP_REG:
                E(f"{self.xreg(d)} = {self.xsrc32(i, s)};")
            else:
                E(f"simd::store_ss(reinterpret_cast<float*>(P({self.addr(i, d)})), {self.xreg(s)});")
            return
        if m.startswith("lock "):
            m = m[5:]
        if m == "movsd":
            d, s = ops
            if d.type == x86.X86_OP_REG and s.type == x86.X86_OP_REG:
                E(f"{self.xreg(d)} = simd::castpd_ps(simd::move_sd(simd::castps_pd({self.xreg(d)}), simd::castps_pd({self.xreg(s)})));")
            elif d.type == x86.X86_OP_REG:
                E(f"{self.xreg(d)} = simd::castpd_ps(simd::load_sd(reinterpret_cast<const double*>(P({self.addr(i, s)}, 8))));")
            else:
                E(f"simd::store_sd(reinterpret_cast<double*>(P({self.addr(i, d)}, 8)), simd::castps_pd({self.xreg(s)}));")
            return
        if m == "cmpneqss":
            d, s = ops
            E(f"{self.xreg(d)} = simd::cmpneq_ss({self.xreg(d)}, {self.xsrc32(i, s)});")
            return
        shifts = {"pslld": "simd::slli_epi32", "psrld": "simd::srli_epi32", "psrad": "simd::srai_epi32",
                  "psllq": "simd::slli_epi64", "psrlq": "simd::srli_epi64", "psllw": "simd::slli_epi16",
                  "psrlw": "simd::srli_epi16", "psraw": "simd::srai_epi16", "pslldq": "simd::slli_si128",
                  "psrldq": "simd::srli_si128"}
        if m in shifts:
            d, s = ops
            if s.type != x86.X86_OP_IMM:
                # count: the source's low quadword (xmm or m128); a count past the lane width clears (logical) or
                # fills with the sign (arithmetic)
                if m in ("pslldq", "psrldq"):
                    raise SystemExit(f"{m} by register at 0x{rva:x}")
                lane = {"w": 16, "d": 32, "q": 64}[m[-1]]
                kind = "l" if m.startswith("psl") else ("a" if m.startswith("psra") else "r")
                src = f"liftLow64({self.xreg(s)})" if s.type == x86.X86_OP_REG else f"rd<uint64_t>({self.addr(i, s)})"
                E(f"{self.xreg(d)} = liftShiftLanes<{lane}, '{kind}'>({self.xreg(d)}, {src});")
                return
            E(f"{self.xreg(d)} = simd::castsi128_ps({shifts[m]}<{s.imm}>(simd::castps_si128({self.xreg(d)})));")
            return
        if m == "palignr":
            d, s, k = ops
            E(f"{self.xreg(d)} = simd::castsi128_ps(simd::alignr_epi8<{k.imm}>(simd::castps_si128({self.xreg(d)}), "
              f"simd::castps_si128({self.xsrc128(i, s)})));")
            return
        if m in ("pshuflw", "pshufhw"):
            d, s, k = ops
            fn = "simd::shufflelo_epi16" if m == "pshuflw" else "simd::shufflehi_epi16"
            E(f"{self.xreg(d)} = simd::castsi128_ps({fn}<{k.imm}>(simd::castps_si128({self.xsrc128(i, s)})));")
            return
        if m == "pinsrw":
            d, s, k = ops
            E(f"{self.xreg(d)} = simd::castsi128_ps(simd::insert_epi16<{k.imm & 7}>(simd::castps_si128({self.xreg(d)}), "
              f"static_cast<int>({self.iread(i, s)} & 0xffffull)));")
            return
        if m.startswith("prefetch"):
            return
        if m == "pinsrb":
            d, s, k = ops
            E(f"{self.xreg(d)} = simd::castsi128_ps(simd::insert_epi8<{k.imm & 15}>(simd::castps_si128({self.xreg(d)}), "
              f"static_cast<int>({self.iread(i, s)} & 0xffull)));")
            return
        if m == "pinsrd":
            d, s, k = ops
            E(f"{self.xreg(d)} = simd::castsi128_ps(simd::insert_epi32<{k.imm & 3}>(simd::castps_si128({self.xreg(d)}), "
              f"static_cast<int>({self.iread(i, s)} & 0xffffffffull)));")
            return
        if m == "pinsrq":
            d, s, k = ops
            q, v = 2 * (k.imm & 1), self.iread(i, s)
            E(f"{self.xreg(d)} = simd::castsi128_ps(simd::insert_epi32<{q + 1}>(simd::insert_epi32<{q}>("
              f"simd::castps_si128({self.xreg(d)}), static_cast<int>({v} & 0xffffffffull)), static_cast<int>({v} >> 32)));")
            return
        if m in ("pslldq", "psrldq"):
            d, k = ops
            fn = "simd::slli_si128" if m == "pslldq" else "simd::srli_si128"
            E(f"{self.xreg(d)} = simd::castsi128_ps({fn}<{min(k.imm, 16)}>(simd::castps_si128({self.xreg(d)})));")
            return
        if m == "aesimc":
            d, s_ = ops
            E(f"{self.xreg(d)} = simd::castsi128_ps(simd::aesimc_si128(simd::castps_si128({self.xsrc128(i, s_)})));")
            return
        if m == "aeskeygenassist":
            d, s_, k = ops
            E(f"{self.xreg(d)} = simd::castsi128_ps(simd::aeskeygenassist_si128<{k.imm & 0xff}>("
              f"simd::castps_si128({self.xsrc128(i, s_)})));")
            return
        if m == "pclmulqdq":
            d, s_, k = ops
            E(f"{self.xreg(d)} = simd::castsi128_ps(simd::clmulepi64_si128<{k.imm & 0x11}>(simd::castps_si128({self.xreg(d)}), "
              f"simd::castps_si128({self.xsrc128(i, s_)})));")
            return
        if m == "pextrq":
            d, s, k = ops
            q, v = 2 * (k.imm & 1), f"simd::castps_si128({self.xreg(s)})"
            E(self.iwrite(i, d, f"(static_cast<uint64_t>(static_cast<uint32_t>(simd::extract_epi32<{q + 1}>({v}))) << 32 | "
                                f"static_cast<uint32_t>(simd::extract_epi32<{q}>({v})))"))
            return
        if m in ("pextrb", "pextrw", "pextrd"):
            d, s, k = ops
            fn, n = {"pextrb": ("simd::extract_epi8", 15), "pextrw": ("simd::extract_epi16", 7),
                     "pextrd": ("simd::extract_epi32", 3)}[m]
            E(self.iwrite(i, d, f"static_cast<uint64_t>(static_cast<uint32_t>({fn}<{k.imm & n}>(simd::castps_si128({self.xreg(s)}))))"))
            return
        if m == "pcmpistri":
            d, s, k = ops
            E(f"g[1] = liftPcmpistri({self.xreg(d)}, {self.xsrc128(i, s)}, {k.imm & 0xff}, cf, zf, sf, of, pf);")
            return
        if m == "ptest":
            d, s = ops
            a, b = f"simd::castps_si128({self.xreg(d)})", f"simd::castps_si128({self.xsrc128(i, s)})"
            E(f"zf = simd::testz_si128({a}, {b}); cf = simd::testc_si128({a}, {b}); sf = of = pf = false;")
            return
        if m == "mul" and len(ops) == 1:
            (s,) = ops
            bits = s.size * 8
            if bits == 64:
                E(f"{{ unsigned __int128 p = static_cast<unsigned __int128>(g[0]) * {self.iread(i, s)}; "
                  "g[0] = static_cast<uint64_t>(p); g[2] = static_cast<uint64_t>(p >> 64); cf = of = g[2] != 0; }")
            elif bits == 32:
                E(f"{{ uint64_t p = (g[0] & 0xffffffffull) * {self.iread(i, s)}; "
                  "g[0] = p & 0xffffffffull; g[2] = p >> 32; cf = of = g[2] != 0; }")
            else:
                raise SystemExit(f"mul {bits} at 0x{rva:x}")
            return
        if m == "pmovsxdq":
            d, s = ops
            v = (f"simd::castps_si128({self.xreg(s)})" if s.type == x86.X86_OP_REG else
                 f"simd::loadl_epi64(reinterpret_cast<const void*>(P({self.addr(i, s)}, 8)))")
            E(f"{self.xreg(d)} = simd::castsi128_ps(simd::cvtepi32_epi64({v}));")
            return
        if m == "movmskpd":
            d, s = ops
            E(self.iwrite(i, d, f"static_cast<uint64_t>(simd::movemask_pd(simd::castps_pd({self.xreg(s)})))"))
            return
        if m == "unpckhpd":
            d, s = ops
            E(f"{self.xreg(d)} = simd::castpd_ps(simd::unpackhi_pd(simd::castps_pd({self.xreg(d)}), simd::castps_pd({self.xsrc128(i, s)})));")
            return
        if m == "subpd":
            d, s = ops
            E(f"{self.xreg(d)} = simd::castpd_ps(simd::sub_pd(simd::castps_pd({self.xreg(d)}), simd::castps_pd({self.xsrc128(i, s)})));")
            return
        if m == "cvtpd2ps":
            d, s = ops
            E(f"{self.xreg(d)} = simd::cvtpd_ps(simd::castps_pd({self.xsrc128(i, s)}));")
            return
        if m == "cvttpd2dq":
            d, s = ops
            E(f"{self.xreg(d)} = simd::castsi128_ps(simd::cvttpd_epi32(simd::castps_pd({self.xsrc128(i, s)})));")
            return
        packed = {"mulps": "simd::mul_ps", "addps": "simd::add_ps", "subps": "simd::sub_ps", "xorps": "simd::xor_ps",
                  "andps": "simd::and_ps", "orps": "simd::or_ps", "andnps": "simd::andnot_ps", "divps": "simd::div_ps",
                  "minps": "simd::min_ps", "maxps": "simd::max_ps", "pxor": "simd::xor_ps", "cmpltps": "simd::cmplt_ps",
                  "cmpleps": "simd::cmple_ps", "cmpeqps": "simd::cmpeq_ps", "unpcklps": "simd::unpacklo_ps",
                  "unpckhps": "simd::unpackhi_ps", "movlhps": "simd::movelh_ps", "movhlps": "simd::movehl_ps",
                  "xorpd": "simd::xor_ps", "andpd": "simd::and_ps", "orpd": "simd::or_ps", "andnpd": "simd::andnot_ps",
                  "haddps": "simd::hadd_ps", "addsubps": "simd::addsub_ps"}
        if m in packed:
            d, s = ops
            if m == "pxor" and d.type == x86.X86_OP_REG and s.type == x86.X86_OP_REG and d.reg == s.reg:
                E(f"{self.xreg(d)} = simd::setzero_ps();")
                return
            if m in ("xorps", "xorpd") and s.type == x86.X86_OP_REG and d.reg == s.reg:
                E(f"{self.xreg(d)} = simd::setzero_ps();")
                return
            E(f"{self.xreg(d)} = {packed[m]}({self.xreg(d)}, {self.xsrc128(i, s)});")
            return
        scalar = {"mulss": "simd::mul_ss", "addss": "simd::add_ss", "subss": "simd::sub_ss", "divss": "simd::div_ss",
                  "minss": "simd::min_ss", "maxss": "simd::max_ss", "cmpltss": "simd::cmplt_ss", "cmpless": "simd::cmple_ss",
                  "cmpeqss": "simd::cmpeq_ss", "sqrtss": "simd::sqrt_ss", "rsqrtss": "simd::rsqrt_ss", "rcpss": "simd::rcp_ss"}
        if m in scalar:
            d, s = ops
            if m in ("sqrtss", "rsqrtss", "rcpss"):
                E(f"{self.xreg(d)} = simd::move_ss({self.xreg(d)}, {scalar[m]}({self.xsrc32(i, s)}));")
            else:
                E(f"{self.xreg(d)} = {scalar[m]}({self.xreg(d)}, {self.xsrc32(i, s)});")
            return
        pint = {"pcmpeqd": "simd::cmpeq_epi32", "pandn": "simd::andnot_si128", "pand": "simd::and_si128",
                "por": "simd::or_si128", "paddd": "simd::add_epi32", "psubd": "simd::sub_epi32",
                "pcmpgtd": "simd::cmpgt_epi32", "punpckldq": "simd::unpacklo_epi32", "punpckhdq": "simd::unpackhi_epi32",
                "punpcklqdq": "simd::unpacklo_epi64", "punpckhqdq": "simd::unpackhi_epi64",
                "punpcklbw": "simd::unpacklo_epi8", "punpckhbw": "simd::unpackhi_epi8",
                "punpcklwd": "simd::unpacklo_epi16", "punpckhwd": "simd::unpackhi_epi16", "paddw": "simd::add_epi16",
                "paddb": "simd::add_epi8", "psubb": "simd::sub_epi8",
                "psubw": "simd::sub_epi16", "paddq": "simd::add_epi64", "psubq": "simd::sub_epi64",
                "pcmpeqw": "simd::cmpeq_epi16", "pcmpgtw": "simd::cmpgt_epi16", "pmulld": "simd::mullo_epi32",
                "pmuludq": "simd::mul_epu32", "pminsd": "simd::min_epi32", "pmaxsd": "simd::max_epi32",
                "pminud": "simd::min_epu32", "pmaxud": "simd::max_epu32", "pminsw": "simd::min_epi16",
                "pmaxsw": "simd::max_epi16",
                "pminuw": "simd::min_epu16", "pmaxuw": "simd::max_epu16", "pmaxub": "simd::max_epu8", "pcmpeqq": "simd::cmpeq_epi64",
                "packssdw": "simd::packs_epi32", "packsswb": "simd::packs_epi16", "packuswb": "simd::packus_epi16",
                "packusdw": "simd::packus_epi32", "pcmpeqb": "simd::cmpeq_epi8", "pcmpgtb": "simd::cmpgt_epi8",
                "pshufb": "simd::shuffle_epi8", "pmaddwd": "simd::madd_epi16", "psadbw": "simd::sad_epu8",
                "aesenc": "simd::aesenc_si128", "aesenclast": "simd::aesenclast_si128",
                "aesdec": "simd::aesdec_si128", "aesdeclast": "simd::aesdeclast_si128"}
        if m in pint:
            d, s_ = ops
            fn = pint[m]
            E(f"{self.xreg(d)} = simd::castsi128_ps({fn}(simd::castps_si128({self.xreg(d)}), simd::castps_si128({self.xsrc128(i, s_)})));")
            return
        if m == "blendvps":
            d, s_ = ops[0], ops[1]
            E(f"{self.xreg(d)} = simd::blendv_ps({self.xreg(d)}, {self.xsrc128(i, s_)}, x[0]);")
            return
        if m == "blendvpd":
            d, s_ = ops[0], ops[1]
            E(f"{self.xreg(d)} = simd::castpd_ps(simd::blendv_pd(simd::castps_pd({self.xreg(d)}), simd::castps_pd({self.xsrc128(i, s_)}), simd::castps_pd(x[0])));")
            return
        if m == "pblendvb":
            d, s_ = ops[0], ops[1]
            E(f"{self.xreg(d)} = simd::castsi128_ps(simd::blendv_epi8(simd::castps_si128({self.xreg(d)}), "
              f"simd::castps_si128({self.xsrc128(i, s_)}), simd::castps_si128(x[0])));")
            return
        if m in ("rsqrtps", "rcpps", "sqrtps"):
            d, s = ops
            fn = {"rsqrtps": "simd::rsqrt_ps", "rcpps": "simd::rcp_ps", "sqrtps": "simd::sqrt_ps"}[m]
            E(f"{self.xreg(d)} = {fn}({self.xsrc128(i, s)});")
            return
        if m == "shufps":
            d, s, k = ops
            E(f"{self.xreg(d)} = simd::shuffle_ps<{k.imm}>({self.xreg(d)}, {self.xsrc128(i, s)});")
            return
        if m == "pshufd":
            d, s, k = ops
            E(f"{self.xreg(d)} = simd::castsi128_ps(simd::shuffle_epi32<{k.imm}>(simd::castps_si128({self.xsrc128(i, s)})));")
            return
        if m == "pblendw":
            d, s, k = ops
            E(f"{self.xreg(d)} = simd::castsi128_ps(simd::blend_epi16<{k.imm}>(simd::castps_si128({self.xreg(d)}), simd::castps_si128({self.xsrc128(i, s)})));")
            return
        if m in ("movshdup", "movsldup", "cvtdq2ps", "cvttps2dq", "cvtps2dq"):
            d, s = ops
            v = self.xsrc128(i, s)
            E(f"{self.xreg(d)} = " + {"movshdup": f"simd::movehdup_ps({v})", "movsldup": f"simd::moveldup_ps({v})",
                                      "cvtdq2ps": f"simd::cvtepi32_ps(simd::castps_si128({v}))",
                                      "cvttps2dq": f"simd::castsi128_ps(simd::cvttps_epi32({v}))",
                                      "cvtps2dq": f"simd::castsi128_ps(simd::cvtps_epi32({v}))"}[m] + ";")
            return
        if m in ("movlps", "movhps", "movlpd", "movhpd"):
            d, s = ops
            lo = m in ("movlps", "movlpd")
            if d.type == x86.X86_OP_REG:
                fn = "simd::loadl_pi" if lo else "simd::loadh_pi"
                E(f"{self.xreg(d)} = {fn}({self.xreg(d)}, reinterpret_cast<const void*>(P({self.addr(i, s)}, 8)));")
            else:
                fn = "simd::storel_pi" if lo else "simd::storeh_pi"
                E(f"{fn}(reinterpret_cast<void*>(P({self.addr(i, d)}, 8)), {self.xreg(s)});")
            return
        if m in ("movq", "movd"):
            d, s = ops
            bits = 64 if m == "movq" else 32
            dx = d.type == x86.X86_OP_REG and self.reg(d.reg).startswith("xmm")
            sx = s.type == x86.X86_OP_REG and self.reg(s.reg).startswith("xmm")
            if dx and sx:
                E(f"{self.xreg(d)} = simd::castsi128_ps(simd::move_epi64(simd::castps_si128({self.xreg(s)})));")
            elif dx:
                E(f"{self.xreg(d)} = simd::castsi128_ps(simd::cvtsi64_si128(static_cast<int64_t>({self.iread(i, s)})));")
            else:
                E(self.iwrite(i, d, f"static_cast<uint64_t>(simd::cvtsi128_si64(simd::castps_si128({self.xreg(s)}))) & {MASK[bits]}"))
            return
        if m == "blendps":
            d, s, k = ops
            E(f"{self.xreg(d)} = simd::blend_ps<{k.imm}>({self.xreg(d)}, {self.xsrc128(i, s)});")
            return
        if m == "insertps":
            d, s, k = ops
            if s.type == x86.X86_OP_REG:
                E(f"{self.xreg(d)} = simd::insert_ps<{k.imm}>({self.xreg(d)}, {self.xreg(s)});")
            else:
                E(f"{self.xreg(d)} = simd::insert_ps<{k.imm & 0x3f}>({self.xreg(d)}, {self.xsrc32(i, s)});")
            return
        avx = re.fullmatch(r"cmp(\w+?)(ps|pd)", m)
        if avx and avx.group(1) in AVX_CMP:
            d, s = ops
            E(f"{self.xreg(d)} = liftCmp{'Ps' if avx.group(2) == 'ps' else 'Pd'}({self.xreg(d)}, {self.xsrc128(i, s)}, {AVX_CMP[avx.group(1)]});")
            return
        lanes = {"pmullw": (16, "a[k] * b[k]"), "pmullq": (64, "a[k] * b[k]")}
        if m in lanes:
            d, s = ops
            bits, expr = lanes[m]
            ty = UTYPE[bits]
            E(f"{{ alignas(16) {ty} a[{128 // bits}], b[{128 // bits}]; simd::storeu_ps(reinterpret_cast<float*>(a), {self.xreg(d)});"
              f" simd::storeu_ps(reinterpret_cast<float*>(b), {self.xsrc128(i, s)});"
              f" for (int k = 0; k < {128 // bits}; ++k) a[k] = static_cast<{ty}>({expr}); {self.xreg(d)} = simd::loadu_ps(reinterpret_cast<const float*>(a)); }}")
            return
        if m == "phaddd":
            d, s = ops
            E(f"{{ alignas(16) uint32_t a[4], b[4], r[4]; simd::storeu_ps(reinterpret_cast<float*>(a), {self.xreg(d)});"
              f" simd::storeu_ps(reinterpret_cast<float*>(b), {self.xsrc128(i, s)});"
              f" r[0] = a[0] + a[1]; r[1] = a[2] + a[3]; r[2] = b[0] + b[1]; r[3] = b[2] + b[3];"
              f" {self.xreg(d)} = simd::loadu_ps(reinterpret_cast<const float*>(r)); }}")
            return
        if m in ("addsubpd", "addsubps"):
            # lane 0 (and 2) subtract, lane 1 (and 3) add
            d, s = ops
            ty, n = ("double", 2) if m == "addsubpd" else ("float", 4)
            E(f"{{ alignas(16) {ty} a[{n}], b[{n}]; simd::storeu_ps(reinterpret_cast<float*>(a), {self.xreg(d)});"
              f" simd::storeu_ps(reinterpret_cast<float*>(b), {self.xsrc128(i, s)});"
              f" for (int k = 0; k < {n}; ++k) a[k] = (k & 1) ? a[k] + b[k] : a[k] - b[k];"
              f" {self.xreg(d)} = simd::loadu_ps(reinterpret_cast<const float*>(a)); }}")
            return
        if m == "divpd":
            d, s = ops
            E(f"{{ alignas(16) double a[2], b[2]; simd::storeu_ps(reinterpret_cast<float*>(a), {self.xreg(d)});"
              f" simd::storeu_ps(reinterpret_cast<float*>(b), {self.xsrc128(i, s)}); a[0] = a[0] / b[0]; a[1] = a[1] / b[1];"
              f" {self.xreg(d)} = simd::loadu_ps(reinterpret_cast<const float*>(a)); }}")
            return
        sse_pd = {"cmpeqpd": 0, "cmpltpd": 1, "cmplepd": 2, "cmpunordpd": 3, "cmpneqpd": 4, "cmpnltpd": 5, "cmpnlepd": 6, "cmpordpd": 7}
        if m in sse_pd:
            d, s = ops
            E(f"{self.xreg(d)} = liftCmpPd({self.xreg(d)}, {self.xsrc128(i, s)}, {sse_pd[m]});")
            return
        if m == "pcmpgtq":
            d, s = ops
            E(f"{{ alignas(16) int64_t a[2], b[2]; simd::storeu_ps(reinterpret_cast<float*>(a), {self.xreg(d)});"
              f" simd::storeu_ps(reinterpret_cast<float*>(b), {self.xsrc128(i, s)});"
              f" for (int k = 0; k < 2; ++k) a[k] = a[k] > b[k] ? -1 : 0; {self.xreg(d)} = simd::loadu_ps(reinterpret_cast<const float*>(a)); }}")
            return
        if m in ("cmpnltps", "cmpnleps", "cmpneqps", "cmpunordps", "cmpordps"):
            d, s = ops
            fn = {"cmpnltps": "simd::cmpnlt_ps", "cmpnleps": "simd::cmpnle_ps", "cmpneqps": "simd::cmpneq_ps",
                  "cmpunordps": "simd::cmpunord_ps", "cmpordps": "simd::cmpord_ps"}[m]
            E(f"{self.xreg(d)} = {fn}({self.xreg(d)}, {self.xsrc128(i, s)});")
            return
        if m in ("cmpnltss", "cmpnless", "cmpneqss", "cmpunordss", "cmpordss"):
            d, s = ops
            fn = {"cmpnltss": "simd::cmpnlt_ss", "cmpnless": "simd::cmpnle_ss", "cmpneqss": "simd::cmpneq_ss",
                  "cmpunordss": "simd::cmpunord_ss", "cmpordss": "simd::cmpord_ss"}[m]
            E(f"{self.xreg(d)} = {fn}({self.xreg(d)}, {self.xsrc32(i, s)});")
            return
        if m == "movddup":
            d, s = ops
            v = (f"simd::castpd_ps(simd::movedup_pd(simd::castps_pd({self.xreg(s)})))" if s.type == x86.X86_OP_REG else
                 f"simd::castpd_ps(simd::loaddup_pd(reinterpret_cast<const double*>(P({self.addr(i, s)}, 8))))")
            E(f"{self.xreg(d)} = {v};")
            return
        if m == "roundps":
            d, s, k = ops
            E(f"{self.xreg(d)} = simd::round_ps<{k.imm}>({self.xsrc128(i, s)});")
            return
        if m == "pmovsxwd":
            d, s = ops
            v = (f"simd::castps_si128({self.xreg(s)})" if s.type == x86.X86_OP_REG else
                 f"simd::loadl_epi64(reinterpret_cast<const void*>(P({self.addr(i, s)}, 8)))")
            E(f"{self.xreg(d)} = simd::castsi128_ps(simd::cvtepi16_epi32({v}));")
            return
        if m == "pmovsxbd":
            d, s = ops
            v = (f"simd::castps_si128({self.xreg(s)})" if s.type == x86.X86_OP_REG else
                 f"simd::cvtsi32_si128(static_cast<int32_t>(rd<uint32_t>({self.addr(i, s)})))")
            E(f"{self.xreg(d)} = simd::castsi128_ps(simd::cvtepi8_epi32({v}));")
            return
        if m == "pmovzxwd":
            d, s = ops
            v = (f"simd::castps_si128({self.xreg(s)})" if s.type == x86.X86_OP_REG else
                 f"simd::loadl_epi64(reinterpret_cast<const void*>(P({self.addr(i, s)}, 8)))")
            E(f"{self.xreg(d)} = simd::castsi128_ps(simd::cvtepu16_epi32({v}));")
            return
        if m == "pmovzxdq":
            d, s = ops
            v = (f"simd::castps_si128({self.xreg(s)})" if s.type == x86.X86_OP_REG else
                 f"simd::loadl_epi64(reinterpret_cast<const void*>(P({self.addr(i, s)}, 8)))")
            E(f"{self.xreg(d)} = simd::castsi128_ps(simd::unpacklo_epi32({v}, simd::setzero_si128()));")
            return
        if m == "pmovzxbq":
            d, s = ops
            v = (f"simd::castps_si128({self.xreg(s)})" if s.type == x86.X86_OP_REG else
                 f"simd::cvtsi32_si128(static_cast<int32_t>(rd<uint16_t>({self.addr(i, s)})))")
            E(f"{self.xreg(d)} = simd::castsi128_ps(simd::cvtepu8_epi64({v}));")
            return
        if m == "pmovzxbd":
            d, s = ops
            v = (f"simd::castps_si128({self.xreg(s)})" if s.type == x86.X86_OP_REG else
                 f"simd::cvtsi32_si128(static_cast<int32_t>(rd<uint32_t>({self.addr(i, s)})))")
            E(f"{self.xreg(d)} = simd::castsi128_ps(simd::cvtepu8_epi32({v}));")
            return
        if m in ("cwde", "cdqe", "cbw"):
            src_bits, dst_bits = {"cbw": (8, 16), "cwde": (16, 32), "cdqe": (32, 64)}[m]
            v = f"static_cast<uint64_t>(static_cast<int64_t>(static_cast<{STYPE[src_bits]}>(g[0])))"
            E(f"g[0] = (g[0] & ~{MASK[dst_bits]}) | ({v} & {MASK[dst_bits]});" if dst_bits == 16 else
              f"g[0] = {v} & {MASK[dst_bits]};")
            return
        if m == "bt" and d_is_mem_reg(ops):
            d, s = ops
            bits = d.size * 8
            E(f"{{ const int64_t off = static_cast<{STYPE[bits]}>({self.iread(i, s)});"
              f" const uint64_t ea = {self.addr(i, d)} + static_cast<uint64_t>((off >> {bits.bit_length() - 1}) * {bits // 8});"
              f" cf = (static_cast<uint64_t>(rd<{UTYPE[bits]}>(ea)) >> (static_cast<uint64_t>(off) & {bits - 1})) & 1; }}")
            return
        if m == "bt":
            d, s = ops
            bits = d.size * 8
            if d.type != x86.X86_OP_REG and s.type != x86.X86_OP_IMM:
                raise SystemExit(f"bt with a memory operand and a register bit index at 0x{rva:x}")
            E(f"cf = ({self.iread(i, d)} >> ({self.iread(i, s)} & {bits - 1})) & 1;")
            return
        if m in ("bts", "btr", "btc") and d_is_mem_reg(ops):
            d, s = ops
            bits = d.size * 8
            # bit string addressing: the signed offset selects the operand-sized unit at EA + (off >> log2 bits)
            op = {"bts": "a | b", "btr": "a & ~b", "btc": "a ^ b"}[m]
            ty = UTYPE[bits]
            E(f"{{ const int64_t off = static_cast<{STYPE[bits]}>({self.iread(i, s)});"
              f" const uint64_t ea = {self.addr(i, d)} + static_cast<uint64_t>((off >> {bits.bit_length() - 1}) * {bits // 8});"
              f" const uint64_t n = static_cast<uint64_t>(off) & {bits - 1}, b = 1ull << n;")
            if i.mnemonic.startswith("lock "):
                E(f"  uint64_t a = simd::lockedUpdate<{ty}>(reinterpret_cast<void*>(P(ea, {bits // 8})), "
                  f"[b](uint64_t a) {{ return static_cast<{ty}>({op}); }}); cf = (a >> n) & 1; }}")
            else:
                E(f"  uint64_t a = rd<{ty}>(ea); cf = (a >> n) & 1; wr<{ty}>(ea, static_cast<{ty}>({op})); }}")
            return
        if m in ("bts", "btr", "btc"):
            d, s = ops
            bits = d.size * 8
            if d.type != x86.X86_OP_REG and s.type != x86.X86_OP_IMM:
                raise SystemExit(f"{m} with a memory operand and a register bit index at 0x{rva:x}")
            op = {"bts": "a | b", "btr": "a & ~b", "btc": "a ^ b"}[m]
            if i.mnemonic.startswith("lock "):
                ty = UTYPE[bits]
                E(f"{{ uint64_t n = {self.iread(i, s)} & {bits - 1}, b = 1ull << n, a = simd::lockedUpdate<{ty}>("
                  f"{self.lptr(i, d)}, [b](uint64_t a) {{ return static_cast<{ty}>({op}); }}); cf = (a >> n) & 1; }}")
                return
            E(f"{{ uint64_t a = {self.iread(i, d)}, n = {self.iread(i, s)} & {bits - 1}, b = 1ull << n;"
              f" cf = (a >> n) & 1;")
            E("  " + self.iwrite(i, d, f"({op})"))
            E("}")
            return
        if m == "movmskps":
            d, s = ops
            E(self.iwrite(i, d, f"static_cast<uint64_t>(simd::movemask_ps({self.xreg(s)}))"))
            return
        if m == "pmovmskb":
            d, s = ops
            E(self.iwrite(i, d, f"static_cast<uint64_t>(static_cast<uint32_t>(simd::movemask_epi8(simd::castps_si128({self.xreg(s)}))))"))
            return
        if m == "extractps":
            d, s, k = ops
            E(self.iwrite(i, d, f"static_cast<uint32_t>(simd::extract_ps<{k.imm & 3}>({self.xreg(s)}))"))
            return
        if m == "roundss":
            d, s, k = ops
            E(f"{self.xreg(d)} = simd::round_ss<{k.imm}>({self.xreg(d)}, {self.xsrc32(i, s)});")
            return
        if m == "roundsd":
            d, s, k = ops
            E(f"{self.xreg(d)} = simd::castpd_ps(simd::round_sd<{k.imm}>(simd::castps_pd({self.xreg(d)}), "
              f"simd::castps_pd({self.xsrc64(i, s)})));")
            return
        if m in ("ucomiss", "comiss"):
            a, b = ops
            E(f"{{ simd::Flags f = simd::comi_ss({self.xreg(a)}, {self.xsrc32(i, b)});"
              f" zf = f.zf; pf = f.pf; cf = f.cf; of = sf = false; }}")
            return
        if m in ("ucomisd", "comisd"):
            a, b = ops
            bv = (f"simd::castps_pd({self.xreg(b)})" if b.type == x86.X86_OP_REG
                  else f"simd::load_sd(reinterpret_cast<const double*>(P({self.addr(i, b)}, 8)))")
            E(f"{{ simd::Flags f = simd::comi_sd(simd::castps_pd({self.xreg(a)}), {bv});"
              f" zf = f.zf; pf = f.pf; cf = f.cf; of = sf = false; }}")
            return
        if m == "cvtss2sd":
            d, s = ops
            E(f"{self.xreg(d)} = simd::castpd_ps(simd::cvtss_sd(simd::castps_pd({self.xreg(d)}), {self.xsrc32(i, s)}));")
            return
        pd = {"addsd": "simd::add_sd", "subsd": "simd::sub_sd", "mulsd": "simd::mul_sd", "divsd": "simd::div_sd",
              "minsd": "simd::min_sd", "maxsd": "simd::max_sd", "sqrtsd": "simd::sqrt_sd",
              **{f"cmp{c}sd": f"simd::cmp{c}_sd" for c in ("eq", "lt", "le", "unord", "neq", "nlt", "nle", "ord")},
              "addpd": "simd::add_pd", "mulpd": "simd::mul_pd", "unpcklpd": "simd::unpacklo_pd"}
        if m in pd:
            d, s = ops
            src = self.xsrc64(i, s) if m.endswith("sd") else self.xsrc128(i, s)
            E(f"{self.xreg(d)} = simd::castpd_ps({pd[m]}(simd::castps_pd({self.xreg(d)}), simd::castps_pd({src})));")
            return
        if m == "shufpd":
            d, s, k = ops
            E(f"{self.xreg(d)} = simd::castpd_ps(simd::shuffle_pd<{k.imm & 3}>(simd::castps_pd({self.xreg(d)}), "
              f"simd::castps_pd({self.xsrc128(i, s)})));")
            return
        if m == "cvtsd2ss":
            d, s = ops
            E(f"{self.xreg(d)} = simd::cvtsd_ss({self.xreg(d)}, simd::castps_pd({self.xsrc64(i, s)}));")
            return
        if m in ("cvtps2pd", "cvtdq2pd"):
            d, s = ops
            v = self.xsrc64(i, s)
            v = f"simd::cvtps_pd({v})" if m == "cvtps2pd" else f"simd::cvtepi32_pd(simd::castps_si128({v}))"
            E(f"{self.xreg(d)} = simd::castpd_ps({v});")
            return
        if m == "cvtsi2sd":
            d, s = ops
            bits = s.size * 8
            v = f"static_cast<{STYPE[bits]}>({self.iread(i, s)})"
            fn = "simd::cvtsi64_sd" if bits == 64 else "simd::cvtsi32_sd"
            E(f"{self.xreg(d)} = simd::castpd_ps({fn}(simd::castps_pd({self.xreg(d)}), {v}));")
            return
        if m in ("bsr", "bsf"):
            # zero source: ZF set, destination unchanged
            d, s = ops
            index = "63 - __builtin_clzll(v)" if m == "bsr" else "__builtin_ctzll(v)"
            E(f"{{ uint64_t v = {self.iread(i, s)}; zf = v == 0;")
            E("  if (v) " + self.iwrite(i, d, f"static_cast<uint64_t>({index})"))
            E("}")
            return
        pmov = re.fullmatch(r"pmov([zs])x(b|w|d)(w|d|q)", m)
        if pmov:
            d, s = ops
            sign, fw, tw = pmov.group(1) == "s", {"b": 1, "w": 2, "d": 4}[pmov.group(2)], {"w": 2, "d": 4, "q": 8}[pmov.group(3)]
            count = 16 // tw
            src = f"liftLow64({self.xreg(s)})" if s.type == x86.X86_OP_REG else f"static_cast<uint64_t>(rd<{UTYPE[fw * count * 8]}>({self.addr(i, s)}))"
            ft, tt = (STYPE if sign else UTYPE)[fw * 8], UTYPE[tw * 8]
            E(f"{{ const uint64_t q = {src}; alignas(16) {tt} out[{count}];"
              f" for (int k = 0; k < {count}; ++k) out[k] = static_cast<{tt}>(static_cast<{ft}>(q >> ({fw * 8} * k)));"
              f" {self.xreg(d)} = simd::loadu_ps(reinterpret_cast<const float*>(out)); }}")
            return
        sat = re.fullmatch(r"p(add|sub)(u?)s([bw])", m)
        if sat:
            d, s = ops
            bits = 8 if sat.group(3) == "b" else 16
            unsigned = sat.group(2) == "u"
            ty, wide = (UTYPE if unsigned else STYPE)[bits], "int32_t"
            lo, hi = (0, (1 << bits) - 1) if unsigned else (-(1 << (bits - 1)), (1 << (bits - 1)) - 1)
            op = "+" if sat.group(1) == "add" else "-"
            E(f"{{ alignas(16) {ty} a[{128 // bits}], b[{128 // bits}]; simd::storeu_ps(reinterpret_cast<float*>(a), {self.xreg(d)});"
              f" simd::storeu_ps(reinterpret_cast<float*>(b), {self.xsrc128(i, s)});"
              f" for (int k = 0; k < {128 // bits}; ++k) {{ const {wide} v = {wide}(a[k]) {op} {wide}(b[k]);"
              f" a[k] = static_cast<{ty}>(v < {lo} ? {lo} : v > {hi} ? {hi} : v); }}"
              f" {self.xreg(d)} = simd::loadu_ps(reinterpret_cast<const float*>(a)); }}")
            return
        if m in ("tzcnt", "lzcnt"):
            d, s = ops
            bits = d.size * 8
            count = (f"(v ? static_cast<uint64_t>(__builtin_ctzll(v)) : {bits}ull)" if m == "tzcnt" else
                     f"(v ? static_cast<uint64_t>(__builtin_clzll(v) - {64 - bits}) : {bits}ull)")
            E(f"{{ uint64_t v = {self.iread(i, s)}; uint64_t n = {count}; cf = v == 0; zf = n == 0;")
            E("  " + self.iwrite(i, d, "n"))
            E("}")
            return
        if m == "cvtps2ph":
            d, s, k = ops
            v = f"liftCvtPs2Ph({self.xreg(s)}, {k.imm})"
            if d.type == x86.X86_OP_REG:
                E(f"{self.xreg(d)} = liftFromLow64({v});")
            else:
                E(f"wr<uint64_t>({self.addr(i, d)}, {v});")
            return
        if m == "cvtph2ps":
            d, s = ops
            src = f"liftLow64({self.xreg(s)})" if s.type == x86.X86_OP_REG else f"rd<uint64_t>({self.addr(i, s)})"
            E(f"{self.xreg(d)} = liftCvtPh2Ps({src});")
            return
        if m == "popcnt":
            d, s = ops
            E(f"{{ uint64_t v = {self.iread(i, s)}; zf = v == 0; cf = of = sf = pf = false;")
            E("  " + self.iwrite(i, d, "static_cast<uint64_t>(__builtin_popcountll(v))"))
            E("}")
            return
        if m == "bswap":
            (d,) = ops
            t = "uint64_t" if d.size == 8 else "uint32_t"
            fn = "__builtin_bswap64" if d.size == 8 else "__builtin_bswap32"
            E(self.iwrite(i, d, f"static_cast<uint64_t>({fn}(static_cast<{t}>({self.iread(i, d)})))"))
            return
        if m == "cvttsd2si":
            d, s = ops
            fn = "simd::cvttsd_si64" if GPR[self.reg(d.reg)][1] == 64 else "simd::cvttsd_si32"
            E(self.iwrite(i, d, f"static_cast<uint64_t>({fn}(simd::castps_pd({self.xsrc64(i, s)})))"))
            return
        if m in ("cvttss2si", "cvtss2si"):
            d, s = ops
            bits = GPR[self.reg(d.reg)][1]
            fn = ("simd::cvttss_si" if m == "cvttss2si" else "simd::cvtss_si") + ("64" if bits == 64 else "32")
            E(self.iwrite(i, d, f"static_cast<uint64_t>({fn}({self.xsrc32(i, s)}))"))
            return
        if m == "cvtsi2ss":
            d, s = ops
            bits = s.size * 8
            v = f"static_cast<{STYPE[bits]}>({self.iread(i, s)})"
            fn = "simd::cvtsi64_ss" if bits == 64 else "simd::cvtsi32_ss"
            E(f"{self.xreg(d)} = {fn}({self.xreg(d)}, {v});")
            return
        if m in ("mov", "movzx", "movabs"):
            d, s = ops
            if d.type == x86.X86_OP_REG:
                self.slotregs.pop(self.reg(d.reg), None)
                if (m == "mov" and s.type == x86.X86_OP_MEM and s.mem.base == x86.X86_REG_RIP
                        and i.address + i.size + s.mem.disp - BASE in imports()):
                    self.slotregs[self.reg(d.reg)] = i.address + i.size + s.mem.disp - BASE
                if m == "mov" and s.type == x86.X86_OP_REG and self.reg(s.reg) in self.slotregs:
                    self.slotregs[self.reg(d.reg)] = self.slotregs[self.reg(s.reg)]
            E(self.iwrite(i, d, self.iread(i, s)))
            return
        if m in ("movsx", "movsxd"):
            d, s = ops
            E(self.iwrite(i, d, f"static_cast<uint64_t>(static_cast<int64_t>(static_cast<{STYPE[s.size * 8]}>({self.iread(i, s)})))"))
            return
        if m == "lea":
            d, s = ops
            E(self.iwrite(i, d, self.addr(i, s, taken=True)))
            return
        if m in ("add", "sub", "cmp", "and", "or", "xor", "test"):
            if m == "cmp" and rva in self.sites:
                E(self.sites[rva])
                return
            d, s = ops
            bits = d.size * 8
            a, b = self.iread(i, d), self.iread(i, s)
            if s.type == x86.X86_OP_IMM:
                b = f"(static_cast<uint64_t>(static_cast<int64_t>({s.imm})) & {MASK[bits]})"
            op = {"add": "+", "sub": "-", "cmp": "-", "and": "&", "or": "|", "xor": "^", "test": "&"}[m]
            locked = i.mnemonic.startswith("lock ")
            if locked:
                ty = UTYPE[bits]
                a = (f"simd::lockedUpdate<{ty}>({self.lptr(i, d)}, [b](uint64_t a) {{ return static_cast<{ty}>(a {op} b); }})")
                E(f"{{ uint64_t b = {b}, a = {a}, r = (a {op} b) & {MASK[bits]}; {self.flags_logic('r', bits)}")
            else:
                E(f"{{ uint64_t a = {a}, b = {b}, r = (a {op} b) & {MASK[bits]}; {self.flags_logic('r', bits)}")
            if m in ("add",):
                E(f"  cf = r < a; of = ((~(a ^ b) & (a ^ r)) >> {bits - 1}) & 1;")
            elif m in ("sub", "cmp"):
                E(f"  cf = a < b; of = (((a ^ b) & (a ^ r)) >> {bits - 1}) & 1;")
            else:
                E("  cf = of = false;")
            if m not in ("cmp", "test") and not locked:
                E("  " + self.iwrite(i, d, "r"))
            E("}")
            return
        if m in ("adc", "sbb"):
            d, s = ops
            bits = d.size * 8
            a, b = self.iread(i, d), self.iread(i, s)
            if s.type == x86.X86_OP_IMM:
                b = f"(static_cast<uint64_t>(static_cast<int64_t>({s.imm})) & {MASK[bits]})"
            if m == "adc":
                E(f"{{ uint64_t a = {a}, b = {b}, c = cf, r = (a + b + c) & {MASK[bits]}; {self.flags_logic('r', bits)}")
                E(f"  cf = c ? r <= a : r < a; of = ((~(a ^ b) & (a ^ r)) >> {bits - 1}) & 1;")
            else:
                E(f"{{ uint64_t a = {a}, b = {b}, c = cf, r = (a - b - c) & {MASK[bits]}; {self.flags_logic('r', bits)}")
                E(f"  cf = c ? a <= b : a < b; of = (((a ^ b) & (a ^ r)) >> {bits - 1}) & 1;")
            E("  " + self.iwrite(i, d, "r"))
            E("}")
            return
        if m == "cmpxchg16b" and len(ops) == 1 and ops[0].type == x86.X86_OP_MEM and ops[0].size == 16:
            locked = "true" if i.mnemonic.startswith("lock ") else "false"
            E(f"zf = simd::cmpxchg16b<{locked}>(reinterpret_cast<void*>(P({self.addr(i, ops[0])}, 16)), "
              "g[0], g[2], g[3], g[1]);")
            return
        if m in ("xadd", "cmpxchg"):
            d, s = ops
            bits = d.size * 8
            ty = UTYPE[bits]
            locked = i.mnemonic.startswith("lock ")
            if m == "xadd":
                if locked:
                    E(f"{{ uint64_t b = {self.iread(i, s)}, a = simd::lockedAdd<{ty}>({self.lptr(i, d)}, static_cast<{ty}>(b)), "
                      f"r = (a + b) & {MASK[bits]}; {self.flags_logic('r', bits)}")
                else:
                    E(f"{{ uint64_t a = {self.iread(i, d)}, b = {self.iread(i, s)}, r = (a + b) & {MASK[bits]}; "
                      f"{self.flags_logic('r', bits)}")
                E(f"  cf = r < a; of = ((~(a ^ b) & (a ^ r)) >> {bits - 1}) & 1;")
                if not locked:
                    E("  " + self.iwrite(i, d, "r"))
                E("  " + self.iwrite(i, s, "a"))
            else:
                acc = {64: "g[0] = b;", 32: "g[0] = b & 0xffffffffull;"}.get(
                    bits, f"g[0] = (g[0] & ~{MASK[bits]}) | (b & {MASK[bits]});")
                if locked:
                    E(f"{{ uint64_t a = (g[0] & {MASK[bits]}), b = simd::lockedCmpxchg<{ty}>({self.lptr(i, d)}, "
                      f"static_cast<{ty}>(a), static_cast<{ty}>({self.iread(i, s)})), r = (a - b) & {MASK[bits]}; "
                      f"{self.flags_logic('r', bits)}")
                    E(f"  cf = a < b; of = (((a ^ b) & (a ^ r)) >> {bits - 1}) & 1;")
                    E(f"  if (!zf) {{ {acc} }}")
                else:
                    E(f"{{ uint64_t a = (g[0] & {MASK[bits]}), b = {self.iread(i, d)}, r = (a - b) & {MASK[bits]}; "
                      f"{self.flags_logic('r', bits)}")
                    E(f"  cf = a < b; of = (((a ^ b) & (a ^ r)) >> {bits - 1}) & 1;")
                    E(f"  if (zf) {{ {self.iwrite(i, d, self.iread(i, s))} }} else {{ {acc} }}")
            E("}")
            return
        if m == "xchg":
            d, s = ops
            if d.type == x86.X86_OP_MEM or s.type == x86.X86_OP_MEM:
                # implicitly locked with a memory operand
                mem, reg = (d, s) if d.type == x86.X86_OP_MEM else (s, d)
                ty = UTYPE[mem.size * 8]
                E(f"{{ uint64_t a = simd::lockedXchg<{ty}>({self.lptr(i, mem)}, static_cast<{ty}>({self.iread(i, reg)})); "
                  f"{self.iwrite(i, reg, 'a')} }}")
                return
            E(f"{{ uint64_t a = {self.iread(i, d)}, b = {self.iread(i, s)}; {self.iwrite(i, d, 'b')} "
              f"{self.iwrite(i, s, 'a')} }}")
            return
        if m in ("inc", "dec", "neg", "not"):
            (d,) = ops
            bits = d.size * 8
            expr = {"inc": "a + 1", "dec": "a - 1", "neg": "0 - a", "not": "~a"}[m]
            locked = i.mnemonic.startswith("lock ")
            if locked:
                ty = UTYPE[bits]
                if m in ("inc", "dec"):
                    delta = "1" if m == "inc" else MASK[bits]
                    before = f"simd::lockedAdd<{ty}>({self.lptr(i, d)}, static_cast<{ty}>({delta}))"
                else:
                    before = (f"simd::lockedUpdate<{ty}>({self.lptr(i, d)}, [](uint64_t a) {{ return static_cast<{ty}>({expr}); }})")
            else:
                before = self.iread(i, d)
            E(f"{{ uint64_t a = {before}, r = ({expr}) & {MASK[bits]};")
            if m != "not":
                E(f"  {self.flags_logic('r', bits)}")
                if m == "neg":
                    E(f"  cf = a != 0; of = r == (1ull << {bits - 1});")
                elif m == "inc":
                    E(f"  of = r == (1ull << {bits - 1});")
                else:
                    E(f"  of = a == (1ull << {bits - 1});")
            if not locked:
                E("  " + self.iwrite(i, d, "r"))
            E("}")
            return
        if m in ("shl", "shr", "sar"):
            d, s = ops
            bits = d.size * 8
            cnt = f"({self.iread(i, s)} & {63 if bits == 64 else 31})"
            a = self.iread(i, d)
            # CF: the last bit shifted out; OF (defined for a count of 1, the same formula otherwise): shl MSB(r) ^ CF,
            # shr MSB(a), sar 0. Wine's GCC code branches on CF after 'shr r, 1' (ucrtbase's sse2_memmove).
            if m == "shl":
                expr = f"(a << c)"
                cf = f"cf = c <= {bits} && ((a >> ({bits} - c)) & 1); of = ((r >> {bits - 1}) & 1) != cf;"
            elif m == "shr":
                expr = f"(a >> c)"
                cf = f"cf = (a >> (c - 1)) & 1; of = (a >> {bits - 1}) & 1;"
            else:
                expr = f"static_cast<uint64_t>(static_cast<int64_t>(static_cast<{STYPE[bits]}>(a)) >> c)"
                cf = f"cf = (static_cast<uint64_t>(static_cast<int64_t>(static_cast<{STYPE[bits]}>(a)) >> (c - 1))) & 1; of = false;"
            E(f"{{ uint64_t a = {a}, c = {cnt}; if (c) {{ uint64_t r = {expr} & {MASK[bits]}; {self.flags_logic('r', bits)} {cf}")
            E("  " + self.iwrite(i, d, "r") + " } }")
            return
        if m in ("shld", "shrd"):
            d, s, c = ops
            bits = d.size * 8
            cnt = f"({self.iread(i, c)} & {63 if bits == 64 else 31})"
            a, b = self.iread(i, d), self.iread(i, s)
            if m == "shld":
                expr, cf = f"((a << c) | (b >> ({bits} - c)))", f"cf = (a >> ({bits} - c)) & 1;"
            else:
                expr, cf = f"((a >> c) | (b << ({bits} - c)))", "cf = (a >> (c - 1)) & 1;"
            E(f"{{ uint64_t a = {a}, b = {b}, c = {cnt}; if (c) {{ uint64_t r = {expr} & {MASK[bits]}; "
              f"{self.flags_logic('r', bits)} {cf}")
            E("  " + self.iwrite(i, d, "r") + " } }")
            return
        if m in ("rol", "ror"):
            d, s = ops
            bits = d.size * 8
            cnt = f"({self.iread(i, s)} & {63 if bits == 64 else 31})"
            a = self.iread(i, d)
            if m == "rol":
                rot = f"((a << k) | (a >> ({bits} - k)))"
                fl = f"cf = r & 1; of = ((r >> {bits - 1}) & 1) ^ cf;"
            else:
                rot = f"((a >> k) | (a << ({bits} - k)))"
                fl = f"cf = (r >> {bits - 1}) & 1; of = cf ^ ((r >> {bits - 2}) & 1);"
            E(f"{{ uint64_t a = {a}, c = {cnt}; if (c) {{ uint64_t k = c % {bits}; "
              f"uint64_t r = (k ? {rot} : a) & {MASK[bits]}; {fl}")
            E("  " + self.iwrite(i, d, "r") + " } }")
            return
        if m == "imul":
            if len(ops) == 2:
                d, s = ops
                a, b = self.iread(i, d), self.iread(i, s)
            elif len(ops) == 3:
                d, s, k = ops
                a, b = self.iread(i, s), f"static_cast<uint64_t>(static_cast<int64_t>({k.imm}))"
            elif ops[0].size == 8:
                E(f"{{ __int128 p = static_cast<__int128>(static_cast<int64_t>(g[0])) * "
                  f"static_cast<int64_t>({self.iread(i, ops[0])}); g[0] = static_cast<uint64_t>(p); "
                  "g[2] = static_cast<uint64_t>(p >> 64); cf = of = p != static_cast<int64_t>(g[0]); }")
                return
            elif ops[0].size == 4:
                E(f"{{ int64_t p = static_cast<int64_t>(static_cast<int32_t>(g[0])) * "
                  f"static_cast<int32_t>({self.iread(i, ops[0])}); g[0] = static_cast<uint64_t>(p) & 0xffffffffull; "
                  "g[2] = static_cast<uint64_t>(p) >> 32; cf = of = p != static_cast<int32_t>(p); }")
                return
            else:
                (s,) = ops
                bits = s.size * 8
                if bits == 64:
                    E(f"{{ __int128 p = static_cast<__int128>(static_cast<int64_t>(g[0])) * "
                      f"static_cast<int64_t>({self.iread(i, s)}); g[0] = static_cast<uint64_t>(p); "
                      f"g[2] = static_cast<uint64_t>(static_cast<unsigned __int128>(p) >> 64); }}")
                elif bits == 32:
                    E(f"{{ int64_t p = static_cast<int64_t>(static_cast<int32_t>(g[0])) * "
                      f"static_cast<int32_t>({self.iread(i, s)}); g[0] = static_cast<uint64_t>(p) & 0xffffffffull; "
                      f"g[2] = (static_cast<uint64_t>(p) >> 32) & 0xffffffffull; }}")
                else:
                    raise SystemExit(f"one-operand imul {bits} at 0x{rva:x}")
                return
            bits = d.size * 8
            E(self.iwrite(i, d, f"static_cast<uint64_t>(static_cast<{STYPE[bits]}>({a}) * static_cast<{STYPE[bits]}>({b}))"))
            return
        if m in ("div", "idiv"):
            (s,) = ops
            bits = s.size * 8
            if m == "div" and bits == 8:
                E(f"{{ uint32_t n = static_cast<uint32_t>(g[0] & 0xffffull), dv = static_cast<uint32_t>({self.iread(i, s)});"
                  f" g[0] = (g[0] & ~0xffffull) | (n % dv) << 8 | ((n / dv) & 0xffull); }}")
                return
            if m == "div" and bits == 16:
                E(f"{{ uint32_t n = static_cast<uint32_t>((g[2] & 0xffffull) << 16 | (g[0] & 0xffffull)), dv = "
                  f"static_cast<uint32_t>({self.iread(i, s)}); g[0] = (g[0] & ~0xffffull) | ((n / dv) & 0xffffull);"
                  f" g[2] = (g[2] & ~0xffffull) | (n % dv); }}")
                return
            if m == "div" and bits == 64:
                E(f"{{ unsigned __int128 n = static_cast<unsigned __int128>(g[2]) << 64 | g[0]; uint64_t dv = "
                  f"{self.iread(i, s)}; g[0] = static_cast<uint64_t>(n / dv); g[2] = static_cast<uint64_t>(n % dv); }}")
                return
            if m == "idiv" and bits == 16:
                E(f"{{ int32_t n = static_cast<int32_t>(static_cast<uint32_t>((g[2] & 0xffffull) << 16 | (g[0] & 0xffffull)));"
                  f" int32_t dv = static_cast<int16_t>({self.iread(i, s)});"
                  f" g[0] = (g[0] & ~0xffffull) | (static_cast<uint32_t>(n / dv) & 0xffffull);"
                  f" g[2] = (g[2] & ~0xffffull) | (static_cast<uint32_t>(n % dv) & 0xffffull); }}")
                return
            if m == "idiv" and bits == 8:
                E(f"{{ int32_t n = static_cast<int16_t>(g[0] & 0xffffull), dv = static_cast<int8_t>({self.iread(i, s)});"
                  f" g[0] = (g[0] & ~0xffffull) | (static_cast<uint32_t>(n % dv) & 0xffull) << 8 | (static_cast<uint32_t>(n / dv) & 0xffull); }}")
                return
            if m == "idiv" and bits == 64:
                E(f"{{ __int128 n = static_cast<__int128>(static_cast<unsigned __int128>(g[2]) << 64 | g[0]); int64_t dv = "
                  f"static_cast<int64_t>({self.iread(i, s)}); g[0] = static_cast<uint64_t>(static_cast<int64_t>(n / dv));"
                  f" g[2] = static_cast<uint64_t>(static_cast<int64_t>(n % dv)); }}")
                return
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
        if m == "cqo":
            E("g[2] = (g[0] >> 63) ? ~0ull : 0;")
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
            if rva in self.sites:
                st = self.sites[rva]
                if st.startswith("@"):
                    cases = " ".join(f"case {t:#x}: {self.callee(t, rva, tail=True)}"
                                     for t in (int(a, 16) for a in st[1:].split(",")))
                    target = (f"rd<uint64_t>({self.addr(i, ops[0])})" if ops[0].type == x86.X86_OP_MEM
                              else self.iread(i, ops[0]))
                    E(f"switch (liftCode({target})) {{ {cases} default: liftBadTarget({rva:#x}, liftCode({target})); }}")
                else:
                    E(st + " goto Lret;")
                return
            if rva in self.tails and ops[0].type == x86.X86_OP_MEM and ops[0].mem.base == x86.X86_REG_RIP:
                E(self.icall(i.address + i.size + ops[0].mem.disp - BASE, rva, tail=True) + " goto Lret;")
                return
            if rva in self.tails and ops[0].type != x86.X86_OP_IMM:
                target = (f"rd<uint64_t>({self.addr(i, ops[0])})" if ops[0].type == x86.X86_OP_MEM
                          else self.iread(i, ops[0]))
                E(f"liftDispatch(c, {rva:#x}, liftCode({target})); goto Lret;" if self.prog.open_sites
                  else f"liftBadTarget({rva:#x}, liftCode({target}));")
                return
            if rva in self.tails:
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
                st = self.sites[rva]
                if st.startswith("@"):
                    cases = " ".join(f"case {t:#x}: {self.callee(t, rva, ret=i.address + i.size)} break;"
                                     for t in (int(a, 16) for a in st[1:].split(",")))
                    target = (f"rd<uint64_t>({self.addr(i, op)})" if op.type == x86.X86_OP_MEM
                              else self.iread(i, op))
                    E(f"switch (liftCode({target})) {{ {cases} default: liftBadTarget({rva:#x}, liftCode({target})); }}")
                else:
                    E(st)
                return
            if op.type == x86.X86_OP_IMM:
                E(self.callee(op.imm - BASE, rva, ret=i.address + i.size))
                return
            if op.type == x86.X86_OP_MEM and op.mem.base == x86.X86_REG_RIP:
                E(self.pushed(i) + self.icall(i.address + i.size + op.mem.disp - BASE, rva, ret=i.address + i.size))
                if noreturn_call(i):
                    E("std::abort();")
                return
            if op.type == x86.X86_OP_REG and self.reg(op.reg) in self.slotregs:
                E(self.pushed(i) + self.icall(self.slotregs[self.reg(op.reg)], rva, ret=i.address + i.size))
                return
            if self.prog.open_sites:
                target = (f"rd<uint64_t>({self.addr(i, op)})" if op.type == x86.X86_OP_MEM
                          else self.iread(i, op))
                E(f"{{ uint64_t t = liftCode({target}); g[4] -= 8; "
                  f"wr<uint64_t>(g[4], G({i.address + i.size - BASE:#x}ull)); liftDispatch(c, {rva:#x}, t); "
                  f"{self.returned(i.address + i.size, rva)}g[4] += 8; }}")
                return
            raise SystemExit(f"indirect call at 0x{rva:x} has no --site statement")
        if is_ret(i):
            E("goto Lret;")
            return
        if m == "rdtsc":
            if rva in self.sites:
                E(self.sites[rva])
            else:
                E("{ const uint64_t t = liftRdtsc(); g[0] = t & 0xffffffffull; g[2] = t >> 32; }")
            return
        if m == "pushfq" and rva in self.sites:
            E(self.sites[rva])
            return
        if m == "cpuid":
            E("liftCpuid(g);")
            return
        if m == "xgetbv":
            E("liftXgetbv(g);")
            return
        if m == "stmxcsr":
            E(f"wr<uint32_t>({self.addr(i, i.operands[0])}, simd::getcsr());")
            return
        if m == "fnstcw":
            # the x87 control word of a Windows x64 thread (0x27f): nothing translated changes it (no fldcw)
            E(f"wr<uint16_t>({self.addr(i, i.operands[0])}, 0x27f);")
            return
        if m == "ldmxcsr":
            E(f"simd::setcsr(rd<uint32_t>({self.addr(i, i.operands[0])}));")
            return
        raise SystemExit(f"unsupported instruction at 0x{rva:x}: {m} {i.op_str}")

    def vex(self, i):
        """AVX encodings. A 128-bit form with a second source register (vvvv) is its SSE twin on a copy of that
        source; the upper ymm halves exist only for whole-ymm moves, in the function-local xh[16] (Win64 does not
        keep them across calls), and 128-bit lane extraction; other ymm operations do not translate."""
        m, ops = i.mnemonic[1:], i.operands
        E = self.emit
        if m == "zeroupper":
            E("for (int k = 0; k < 16; ++k) xh[k] = simd::setzero_ps();")
            return
        if m == "maskmovps":
            d, k, v = ops
            if d.type == x86.X86_OP_MEM:  # store the lanes whose mask sign bit is set
                E(f"{{ alignas(16) uint32_t mk[4], vv[4]; simd::storeu_ps(reinterpret_cast<float*>(mk), {self.xreg(k)});"
                  f" simd::storeu_ps(reinterpret_cast<float*>(vv), {self.xreg(v)}); const uint64_t ea = {self.addr(i, d)};"
                  f" for (int q = 0; q < 4; ++q) if (mk[q] >> 31) wr<uint32_t>(ea + 4 * q, vv[q]); }}")
            else:  # load the lanes whose mask sign bit is set, zero the others
                n = int(self.reg(d.reg)[3:])
                E(f"{{ alignas(16) uint32_t mk[4], vv[4] = {{}}; simd::storeu_ps(reinterpret_cast<float*>(mk), {self.xreg(k)});"
                  f" const uint64_t ea = {self.addr(i, v)}; for (int q = 0; q < 4; ++q) if (mk[q] >> 31) vv[q] = rd<uint32_t>(ea + 4 * q);"
                  f" x[{n}] = simd::loadu_ps(reinterpret_cast<const float*>(vv)); xh[{n}] = simd::setzero_ps(); }}")
            return
        if m in ("extractf128", "extracti128"):
            d, s, k = ops
            if (s.type != x86.X86_OP_REG or not self.reg(s.reg).startswith("ymm")
                    or k.type != x86.X86_OP_IMM):
                raise SystemExit(f"{i.mnemonic} operands at 0x{i.address - BASE:x}")
            n = int(self.reg(s.reg)[3:])
            lane = f"{'xh' if k.imm & 1 else 'x'}[{n}]"
            if d.type == x86.X86_OP_REG and self.reg(d.reg).startswith("xmm"):
                target = int(self.reg(d.reg)[3:])
                E(f"{{ simd::f32x4 vt = {lane}; x[{target}] = vt; xh[{target}] = simd::setzero_ps(); }}")
            elif d.type == x86.X86_OP_MEM and d.size == 16:
                E(f"st128({self.addr(i, d)}, {lane});")
            else:
                raise SystemExit(f"{i.mnemonic} destination at 0x{i.address - BASE:x}")
            return
        if m == "ptest" and ops[0].type == x86.X86_OP_REG and self.reg(ops[0].reg).startswith("ymm"):
            d, s = ops
            n = int(self.reg(d.reg)[3:])
            lo, hi = (self.xreg(HalfOp(s, False)), self.xreg(HalfOp(s, True))) if s.type == x86.X86_OP_REG else \
                (f"ld128({self.addr(i, s)})", f"ld128({self.addr(i, s)} + 16)")
            E(f"{{ const auto a0 = simd::castps_si128(x[{n}]), a1 = simd::castps_si128(xh[{n}]);"
              f" const auto b0 = simd::castps_si128({lo}), b1 = simd::castps_si128({hi});"
              f" zf = simd::testz_si128(a0, b0) && simd::testz_si128(a1, b1);"
              f" cf = simd::testc_si128(a0, b0) && simd::testc_si128(a1, b1); sf = of = pf = false; }}")
            return
        gather = re.fullmatch(r"p?gather([dq])(ps|pd|d|q)", m)
        if gather:
            # VSIB: element k loads from base + index[k] * scale + disp where its mask element's sign bit is set; the
            # mask is cleared. Index elements are dwords ('d') or qwords ('q'); data elements are dwords (ps/d) or
            # qwords (pd/q).
            d, mem, k = ops
            mm = mem.mem
            wide_d, wide_k = self.reg(d.reg).startswith("ymm"), self.reg(mm.index).startswith("ymm")
            nd, ni, nk = int(self.reg(d.reg)[3:]), int(self.reg(mm.index)[3:]), int(self.reg(k.reg)[3:])
            ib, eb = (4 if gather.group(1) == "d" else 8), (4 if gather.group(2) in ("ps", "d") else 8)
            count = (32 if wide_d else 16) // eb
            base = f"g[{GPR[self.reg(mm.base)][0]}]" if mm.base else "0"
            E(f"{{ alignas(16) uint8_t dv[32], iv[32], kv[32]; simd::storeu_ps(reinterpret_cast<float*>(dv), x[{nd}]); simd::storeu_ps(reinterpret_cast<float*>(dv + 16), xh[{nd}]);")
            E(f"  simd::storeu_ps(reinterpret_cast<float*>(iv), x[{ni}]); simd::storeu_ps(reinterpret_cast<float*>(iv + 16), xh[{ni}]);")
            E(f"  simd::storeu_ps(reinterpret_cast<float*>(kv), x[{nk}]); simd::storeu_ps(reinterpret_cast<float*>(kv + 16), xh[{nk}]);")
            E(f"  for (int q = 0; q < {count}; ++q) {{ {UTYPE[eb * 8]} mk; std::memcpy(&mk, kv + {eb} * q, {eb}); if (!(mk >> {eb * 8 - 1})) continue;")
            E(f"    {STYPE[ib * 8]} ix; std::memcpy(&ix, iv + {ib} * q, {ib}); const uint64_t ea = {base} + static_cast<uint64_t>(static_cast<int64_t>(ix) * {mm.scale}) + {mm.disp & 0xffffffffffffffff:#x}ull;")
            E(f"    const {UTYPE[eb * 8]} v = rd<{UTYPE[eb * 8]}>(ea); std::memcpy(dv + {eb} * q, &v, {eb}); }}")
            E(f"  x[{nd}] = simd::loadu_ps(reinterpret_cast<const float*>(dv)); xh[{nd}] = {'simd::loadu_ps(reinterpret_cast<const float*>(dv + 16))' if wide_d else 'simd::setzero_ps()'};")
            E(f"  x[{nk}] = simd::setzero_ps(); xh[{nk}] = simd::setzero_ps(); }}")
            return
        if m == "permilps" and ops[2].type != x86.X86_OP_IMM:
            # by a control register: each element picks one of its 128-bit half's four by the control's low 2 bits
            d, s, k = ops
            wide = self.reg(d.reg).startswith("ymm")
            n, ns, nk = int(self.reg(d.reg)[3:]), int(self.reg(s.reg)[3:]), None
            ctrl = [self.xreg(HalfOp(k, False)), self.xreg(HalfOp(k, True))] if k.type == x86.X86_OP_REG else \
                [f"ld128({self.addr(i, k)})", f"ld128({self.addr(i, k)} + 16)"]
            halves = (("x", 0), ("xh", 1)) if wide else (("x", 0),)
            for reg, h in halves:
                E(f"{{ alignas(16) uint32_t v[4], ck[4], r[4]; simd::storeu_ps(reinterpret_cast<float*>(v), {reg}[{ns}]);"
                  f" simd::storeu_ps(reinterpret_cast<float*>(ck), {ctrl[h]}); for (int q = 0; q < 4; ++q) r[q] = v[ck[q] & 3];"
                  f" {reg}[{n}] = simd::loadu_ps(reinterpret_cast<const float*>(r)); }}")
            if not wide:
                E(f"xh[{n}] = simd::setzero_ps();")
            return
        if m == "permilps" and self.reg(ops[0].reg).startswith("ymm") and ops[2].type == x86.X86_OP_IMM:
            d, s, k = ops
            n = int(self.reg(d.reg)[3:])
            lo, hi = (f"x[{int(self.reg(s.reg)[3:])}]", f"xh[{int(self.reg(s.reg)[3:])}]") if s.type == x86.X86_OP_REG else \
                (f"ld128({self.addr(i, s)})", f"ld128({self.addr(i, s)} + 16)")
            E(f"{{ const simd::f32x4 a = {lo}, b = {hi}; x[{n}] = simd::shuffle_ps<{k.imm}>(a, a); xh[{n}] = simd::shuffle_ps<{k.imm}>(b, b); }}")
            return
        if m in ("pbroadcastw", "pbroadcastb") and ops[0].type == x86.X86_OP_REG:
            d, s = ops
            bits = 16 if m == "pbroadcastw" else 8
            src = f"static_cast<uint64_t>(rd<{UTYPE[bits]}>({self.addr(i, s)}))" if s.type == x86.X86_OP_MEM else f"liftLow64({self.xreg(s)})"
            n = int(self.reg(d.reg)[3:])
            E(f"{{ const {UTYPE[bits]} w = static_cast<{UTYPE[bits]}>({src}); alignas(16) {UTYPE[bits]} b[{128 // bits}];"
              f" for (auto& e : b) e = w; const simd::f32x4 vt = simd::loadu_ps(reinterpret_cast<const float*>(b));")
            E(f"  x[{n}] = vt; xh[{n}] = {'vt' if self.reg(d.reg).startswith('ymm') else 'simd::setzero_ps()'}; }}")
            return
        if m == "pbroadcastq" and ops[0].type == x86.X86_OP_REG:
            d, s = ops
            src = f"rd<uint64_t>({self.addr(i, s)})" if s.type == x86.X86_OP_MEM else f"liftLow64({self.xreg(s)})"
            n = int(self.reg(d.reg)[3:])
            E(f"{{ const uint64_t q = {src}; alignas(16) uint64_t b[2] = {{q, q}}; const simd::f32x4 vt = simd::loadu_ps(reinterpret_cast<const float*>(b));")
            E(f"  x[{n}] = vt; xh[{n}] = {'vt' if self.reg(d.reg).startswith('ymm') else 'simd::setzero_ps()'}; }}")
            return
        if m in ("broadcastss", "pbroadcastd") and ops[0].type == x86.X86_OP_REG:
            d, s = ops
            src = self.xsrc32(i, s) if s.type == x86.X86_OP_MEM else self.xreg(s)
            E(f"{{ simd::f32x4 vt = {src}; vt = simd::shuffle_ps<0>(vt, vt);")
            n = int(self.reg(d.reg)[3:])
            E(f"  x[{n}] = vt; xh[{n}] = {'vt' if self.reg(d.reg).startswith('ymm') else 'simd::setzero_ps()'}; }}")
            return
        if m == "permpd":
            d, s, k = ops
            n = int(self.reg(d.reg)[3:])
            lo, hi = (f"x[{int(self.reg(s.reg)[3:])}]", f"xh[{int(self.reg(s.reg)[3:])}]") if s.type == x86.X86_OP_REG else \
                (f"ld128({self.addr(i, s)})", f"ld128({self.addr(i, s)} + 16)")
            E(f"{{ alignas(16) uint64_t q[4], r[4]; simd::storeu_ps(reinterpret_cast<float*>(q), {lo}); simd::storeu_ps(reinterpret_cast<float*>(q + 2), {hi});")
            E(f"  for (int k = 0; k < 4; ++k) r[k] = q[({k.imm} >> (2 * k)) & 3];")
            E(f"  x[{n}] = simd::loadu_ps(reinterpret_cast<const float*>(r)); xh[{n}] = simd::loadu_ps(reinterpret_cast<const float*>(r + 2)); }}")
            return
        if m in ("perm2f128", "perm2i128"):
            d, a, b, k = ops
            n, na = int(self.reg(d.reg)[3:]), int(self.reg(a.reg)[3:])
            blo, bhi = (f"x[{int(self.reg(b.reg)[3:])}]", f"xh[{int(self.reg(b.reg)[3:])}]") if b.type == x86.X86_OP_REG else \
                (f"ld128({self.addr(i, b)})", f"ld128({self.addr(i, b)} + 16)")
            sel = lambda v: "simd::setzero_ps()" if v & 8 else [f"x[{na}]", f"xh[{na}]", blo, bhi][v & 3]
            E(f"{{ const simd::f32x4 lo = {sel(k.imm & 0xf)}, hi = {sel(k.imm >> 4)}; x[{n}] = lo; xh[{n}] = hi; }}")
            return
        if m == "cvtph2ps" and self.reg(ops[0].reg).startswith("ymm"):
            d, s = ops
            n = int(self.reg(d.reg)[3:])
            src = self.xreg(s) if s.type == x86.X86_OP_REG else f"ld128({self.addr(i, s)})"
            E(f"{{ alignas(16) uint64_t q[2]; simd::storeu_ps(reinterpret_cast<float*>(q), {src});")
            E(f"  x[{n}] = liftCvtPh2Ps(q[0]); xh[{n}] = liftCvtPh2Ps(q[1]); }}")
            return
        if m == "cvtps2ph" and ops[1].type == x86.X86_OP_REG and self.reg(ops[1].reg).startswith("ymm"):
            d, s, k = ops
            ns = int(self.reg(s.reg)[3:])
            E(f"{{ alignas(16) uint64_t q[2] = {{liftCvtPs2Ph(x[{ns}], {k.imm}), liftCvtPs2Ph(xh[{ns}], {k.imm})}};")
            if d.type == x86.X86_OP_REG:
                nd = int(self.reg(d.reg)[3:])
                E(f"  x[{nd}] = simd::loadu_ps(reinterpret_cast<const float*>(q)); xh[{nd}] = simd::setzero_ps(); }}")
            else:
                E(f"  st128({self.addr(i, d)}, simd::loadu_ps(reinterpret_cast<const float*>(q))); }}")
            return
        if re.fullmatch(r"pmov([zs])x(b|w|d)(w|d|q)", m) and self.reg(ops[0].reg).startswith("ymm"):
            pm = re.fullmatch(r"pmov([zs])x(b|w|d)(w|d|q)", m)
            d, s = ops
            n = int(self.reg(d.reg)[3:])
            sign, fw, tw = pm.group(1) == "s", {"b": 1, "w": 2, "d": 4}[pm.group(2)], {"w": 2, "d": 4, "q": 8}[pm.group(3)]
            count = 32 // tw
            src = self.xreg(s) if s.type == x86.X86_OP_REG else f"ld128({self.addr(i, s)})"
            ft, tt = (STYPE if sign else UTYPE)[fw * 8], UTYPE[tw * 8]
            E(f"{{ alignas(16) {ft} in[16 / {fw}]; simd::storeu_ps(reinterpret_cast<float*>(in), {src}); alignas(16) {tt} out[{count}];")
            E(f"  for (int k = 0; k < {count}; ++k) out[k] = static_cast<{tt}>(in[k]);")
            E(f"  x[{n}] = simd::loadu_ps(reinterpret_cast<const float*>(out)); xh[{n}] = simd::loadu_ps(reinterpret_cast<const float*>(out) + 4); }}")
            return
        if m == "broadcastf128":
            d, s = ops
            n = int(self.reg(d.reg)[3:])
            E(f"{{ const simd::f32x4 v = ld128({self.addr(i, s)}); x[{n}] = v; xh[{n}] = v; }}")
            return
        if m in ("movmskps", "movmskpd") and self.reg(ops[1].reg).startswith("ymm"):
            d, s = ops
            n = int(self.reg(s.reg)[3:])
            fn, w = ("simd::movemask_ps", 4) if m == "movmskps" else ("simd::movemask_pd", 2)
            arg = (lambda r: r) if m == "movmskps" else (lambda r: f"simd::castps_pd({r})")
            E(self.iwrite(i, d, f"(static_cast<uint64_t>({fn}({arg(f'x[{n}]')})) | static_cast<uint64_t>({fn}({arg(f'xh[{n}]')})) << {w})"))
            return
        if m == "pmovmskb" and self.reg(ops[1].reg).startswith("ymm"):
            d, s = ops
            n = int(self.reg(s.reg)[3:])
            E(self.iwrite(i, d, f"(static_cast<uint64_t>(static_cast<uint32_t>(simd::movemask_epi8(simd::castps_si128(x[{n}])))) | "
                                f"static_cast<uint64_t>(static_cast<uint32_t>(simd::movemask_epi8(simd::castps_si128(xh[{n}])))) << 16)"))
            return
        if (m in YMM_LANEWISE or re.fullmatch(r"cmp\w*p[sd]|punpck\w+|ps(ll|rl|ra)[wdq]|pcmp(eq|gt)[bwdq]|p(add|sub|min|max)\w+|pandn?|p?x?or|p(avg|abs)\w+|pshuf[bd]|f(n?m(add|sub)|maddsub|msubadd)(132|213|231)p[sd]|(and|andn|or|xor|add|sub|mul|div|max|min|hadd|addsub)p[sd]|r(sqrt|cp)ps|roundp[sd]|pmul\w+|pblendw|phadd\w+|blendp[sd]|blendvp[sd]", m)) and any(o.type == x86.X86_OP_REG and self.reg(o.reg).startswith("ymm") for o in ops):
            def half(o, hi):
                wide = (o.type == x86.X86_OP_REG and self.reg(o.reg).startswith("ymm")) or (o.type == x86.X86_OP_MEM and o.size == 32)
                return HalfOp(o, hi) if wide else o
            for hi in (False, True):
                halves = [half(o, hi) for o in ops]
                if not self.emit_fma(m, halves, i):
                    self.vex_xmm(m, halves, i)
            return
        if m in ("insertf128", "inserti128"):
            d, a, b, k = ops
            n, src1 = int(self.reg(d.reg)[3:]), int(self.reg(a.reg)[3:])
            lane = self.xreg(b) if b.type == x86.X86_OP_REG else f"ld128({self.addr(i, b)})"
            E(f"{{ simd::f32x4 lo = x[{src1}], hi = xh[{src1}], v = {lane};")
            E(f"  if ({k.imm & 1}) hi = v; else lo = v; x[{n}] = lo; xh[{n}] = hi; }}")
            return
        if any(o.type == x86.X86_OP_REG and self.reg(o.reg).startswith("ymm") for o in ops):
            if m not in ("movups", "movaps", "movdqu", "movdqa", "movupd", "movapd", "movntdq", "movntps", "movntpd"):
                raise SystemExit(f"ymm {i.mnemonic} at 0x{i.address - BASE:x}")
            d, s = ops
            if d.type == x86.X86_OP_REG and s.type == x86.X86_OP_REG:
                n, k = int(self.reg(d.reg)[3:]), int(self.reg(s.reg)[3:])
                E(f"x[{n}] = x[{k}]; xh[{n}] = xh[{k}];")
            elif d.type == x86.X86_OP_REG:
                n, a = int(self.reg(d.reg)[3:]), self.addr(i, s)
                E(f"x[{n}] = ld128({a}); xh[{n}] = ld128({a} + 16);")
            else:
                n, a = int(self.reg(s.reg)[3:]), self.addr(i, d)
                E(f"st128({a}, x[{n}]); st128({a} + 16, xh[{n}]);")
            return
        if m == "permilps":
            d, s, k = ops
            if k.type != x86.X86_OP_IMM:
                raise SystemExit(f"vpermilps by register at 0x{i.address - BASE:x}")
            E(f"{{ simd::f32x4 vt = {self.xsrc128(i, s)}; {self.xreg(d)} = simd::shuffle_ps<{k.imm}>(vt, vt); }}")
            return
        if m == "broadcastss":
            d, s = ops
            E(f"{{ simd::f32x4 vt = {self.xsrc32(i, s)}; {self.xreg(d)} = simd::shuffle_ps<0>(vt, vt); }}")
            return
        if m == "blendvps":
            d, a, b, k = ops
            E(f"{self.xreg(d)} = simd::blendv_ps({self.xreg(a)}, {self.xsrc128(i, b)}, {self.xreg(k)});")
            return
        if m == "blendvpd":
            d, a, b, k = ops
            E(f"{self.xreg(d)} = simd::castpd_ps(simd::blendv_pd(simd::castps_pd({self.xreg(a)}), "
              f"simd::castps_pd({self.xsrc128(i, b)}), simd::castps_pd({self.xreg(k)})));")
            return
        if m == "broadcastss":
            d, s = ops
            E(f"{{ simd::f32x4 vt = {self.xsrc32(i, s)}; {self.xreg(d)} = simd::shuffle_ps<0>(vt, vt); }}")
            return
        if self.emit_fma(m, ops, i):
            if ops[0].type == x86.X86_OP_REG and self.reg(ops[0].reg).startswith("xmm"):
                E(f"xh[{int(self.reg(ops[0].reg)[3:])}] = simd::setzero_ps();")
            return
        self.vex_xmm(m, ops, i)
        # A VEX.128 write to an xmm register clears its upper ymm half.
        d = ops[0] if ops else None
        if d is not None and d.type == x86.X86_OP_REG and self.reg(d.reg).startswith("xmm"):
            E(f"xh[{int(self.reg(d.reg)[3:])}] = simd::setzero_ps();")

    def emit_fma(self, m, ops, i):
        """vfmadd/vfmsub/vfnmadd/vfnmsub/vfmaddsub/vfmsubadd 132/213/231 ps/pd/ss/sd on the host processor (fused, MXCSR's
        rounding and DAZ/FTZ). Scalar forms keep the destination's upper lanes."""
        f = re.fullmatch(r"f(madd|msub|nmadd|nmsub|maddsub|msubadd)(132|213|231)(ps|pd|ss|sd)", m)
        if not f:
            return False
        d, a, b = ops
        dd, aa = self.xreg(d), self.xreg(a)
        src = self.xreg(b) if b.type == x86.X86_OP_REG else (
            f"ld128({self.addr(i, b)})" if f.group(3) in ("ps", "pd") else
            self.xsrc32(i, b) if f.group(3) == "ss" else self.xsrc64(i, b))
        x, y, z = {"132": (dd, src, aa), "213": (aa, dd, src), "231": (aa, src, dd)}[f.group(2)]
        op = {"madd": "kFmadd", "msub": "kFmsub", "nmadd": "kFnmadd", "nmsub": "kFnmsub", "maddsub": "kFmaddsub",
              "msubadd": "kFmsubadd"}[f.group(1)]
        self.emit(f"{dd} = liftFmaOp<{op}, '{f.group(3)[1]}', {'true' if f.group(3)[0] == 's' else 'false'}>({dd}, {x}, {y}, {z});")
        return True

    def vex_xmm(self, m, ops, i):
        """The 128-bit form: its SSE twin, on a copy of the vvvv source when there is one."""
        E = self.emit
        legacy = VexInsn(m, ops, i)
        # Immediate extraction/shuffle has no vvvv source; retain destination, SIMD source and selector.
        if len(ops) <= 2 or m in ("pshufd", "pshuflw", "pshufhw", "pextrb", "pextrw", "pextrd", "pextrq", "extractps",
                                  "cvtps2ph", "cvtph2ps", "roundps", "roundpd", "pcmpistri", "pcmpestri", "pcmpistrm",
                                  "pcmpestrm", "aeskeygenassist"):
            self.one(legacy)
            return
        d, a = ops[0], ops[1]
        E(f"{{ simd::f32x4 vt = {self.xreg(a)};")
        legacy.operands = (VEX_DEST,) + tuple(ops[2:])
        self.one(legacy)
        E(f"{self.xreg(d)} = vt; }}")

    @staticmethod
    def host_statement(statement, tail=False):
        return statement.replace("{entry_rsp}", "g[4]" if tail else "(g[4] - 8)")

    def icall(self, slot, rva, tail=False, ret=0):
        """Call through an import slot: its --icall statement, or the engine's copy of the Wine ucrtbase function.
        With --open-sites a function pointer in .data is called through liftDispatch."""
        if slot in self.icalls:
            return self.host_statement(self.icalls[slot], tail)
        name = imports().get(slot)
        if name is None and self.im.section_of(slot) in (".00cfg", ".rdata"):
            # A constant code pointer: Control Flow Guard's check pointer (a ret) or dispatch pointer (jmp rax), or
            # any other function, called directly.
            t = (self.im.u64(slot) - BASE) % 2**64
            if self.im.section_of(t) != ".text":
                raise SystemExit(f"call through 0x{slot:x} at 0x{rva:x}: its value 0x{t:x} is not code")
            j = next(self.md.disasm(self.im.bytes(t, 16), BASE + t))
            while j.mnemonic == "jmp" and j.operands[0].type == x86.X86_OP_IMM:
                # an incremental-linking thunk (an MSVC DLL's ILT: GFSDK_SSAO_D3D11.win64.dll's dispatch pointer
                # 0x184020 -> 0x1a5f -> _guard_dispatch_icall_nop)
                t = j.operands[0].imm - BASE
                j = next(self.md.disasm(self.im.bytes(t, 16), BASE + t))
            if is_ret(j):
                return "(void)0;"
            if j.mnemonic == "jmp" and j.op_str == "rax" and self.prog.open_sites:
                return (f"liftDispatch(c, {rva:#x}, liftCode(g[0]));" if tail
                        else f"{{ uint64_t t = liftCode(g[0]); g[4] -= 8; liftDispatch(c, {rva:#x}, t); g[4] += 8; }}")
            if self.im.section_of(slot) == ".rdata":
                return self.callee(t, rva, tail, ret)
        if name is None and self.prog.open_sites and self.im.section_of(slot) == ".data":
            t = f"liftCode(rd<uint64_t>(G({slot:#x}ull)))"
            return (f"liftDispatch(c, {rva:#x}, {t});" if tail
                    else f"{{ uint64_t t = {t}; g[4] -= 8; liftDispatch(c, {rva:#x}, t); g[4] += 8; }}")
        if name == "qsort" and not self.prog.qsort_cmps and self.prog.open_sites:
            # the comparator (r9) is whichever lifted function it is at run time, called like any call
            return ("{ const uint64_t cmp = liftCode(g[9]); liftQsort(g[1], g[2], g[8], [&](uint64_t a, uint64_t b) { "
                    f"g[1] = a; g[2] = b; g[4] -= 8; liftDispatch(c, {rva:#x}, cmp); g[4] += 8; "
                    "return static_cast<int32_t>(g[0]); }); }")
        if name == "qsort":
            if not self.prog.qsort_cmps:
                raise SystemExit(f"qsort at 0x{rva:x} has no --qsort comparator")
            cases = " ".join(f"case {t:#x}: {self.callee(t, rva)} break;" for t in self.prog.qsort_cmps)
            return ("{ const uint64_t cmp = liftCode(g[9]); liftQsort(g[1], g[2], g[8], [&](uint64_t a, uint64_t b) { "
                    f"g[1] = a; g[2] = b; switch (cmp) {{ {cases} default: liftBadTarget({rva:#x}, cmp); }} "
                    "return static_cast<int32_t>(g[0]); }); }")
        if name not in CRT and self.prog.import_host and name is not None:
            return self.host_statement(f"liftImport(c, {slot:#x}, {{entry_rsp}});", tail)
        if name not in CRT:
            raise SystemExit(f"call through import slot 0x{slot:x} ({name}) at 0x{rva:x} has no --icall statement")
        # A JMP shares the caller's return slot; a CALL pushed one below the current RSP.
        # The installed memory helpers save RSI/RDI there and may copy those same stack bytes.
        if tail and name in ("memcpy", "memmove", "memset"):
            return CRT[name].replace("g[4] - 8", "g[4]")
        return CRT[name]

    def pushed(self, i):
        """The return address a call replaced by a statement leaves below the stack pointer, as the original's does."""
        return f"wr<uint64_t>(g[4] - 8, G({i.address + i.size - BASE:#x}ull)); "

    def callee(self, t, rva, tail=False, ret=0):
        """Direct call (or tail jump) to t: its --call statement, or with --follow the lifted function on the
        shared register file (the call pushes its return address ret, the exe's at its base G, the callee's ret pops
        it; code reads it back as stale stack, e.g. the w lane of a vector it builds from three floats)."""
        if t in self.calls:
            stmt = self.host_statement(self.calls[t], tail)
            return stmt + " goto Lret;" if tail else f"wr<uint64_t>(g[4] - 8, G({ret - BASE:#x}ull)); " + stmt
        if t in self.prog.externs:
            fn = f"lift_{t:x}"
        elif not self.prog.follow:
            raise SystemExit(f"call to 0x{t:x} at 0x{rva:x} has no --call statement")
        else:
            self.prog.need(t)
            fn = f"f{t:x}"
        return (f"{fn}(c); goto Lret;" if tail
                else f"g[4] -= 8; wr<uint64_t>(g[4], G({ret - BASE:#x}ull)); {fn}(c); {self.returned(ret, rva)}g[4] += 8;")

    def returned(self, ret, rva):
        """With --return-rewrites: the jump to a return address the callee rewrote (see the option); not for calls
        without a return address of their own (ret 0: a qsort comparator)."""
        if not self.prog.return_rewrites or not ret:
            return ""
        return (f"if (rd<uint64_t>(g[4]) != G({ret - BASE:#x}ull)) {{ const uint64_t t = liftCode(rd<uint64_t>(g[4])); "
                f"g[4] += 8; liftDispatch(c, {rva:#x}, t); goto Lret; }} ")

    def cond(self, c, rva):
        table = {"e": "zf", "z": "zf", "ne": "!zf", "nz": "!zf", "be": "cf || zf", "a": "!cf && !zf", "b": "cf",
                 "ae": "!cf", "nb": "!cf", "p": "pf", "np": "!pf", "s": "sf", "ns": "!sf", "l": "sf != of",
                 "ge": "sf == of", "le": "zf || sf != of", "g": "!zf && sf == of", "o": "of", "no": "!of"}
        if c not in table:
            raise SystemExit(f"condition {c} at 0x{rva:x}")
        return table[c]


def main():
    args = sys.argv[1:]
    rva, name, sig = int(args[0], 16), args[1], args[2]
    prog = Program()
    stack = 0x2000
    rsp_arg = False
    entries = []
    k = 3
    while k < len(args):
        flag = args[k]
        if flag in ("--follow", "--check", "--open-sites", "--import-host", "--lift-taken", "--vtables-global", "--rdata-global", "--return-rewrites", "--guard-stack",
                    "--text-pool", "--hook-bits"):
            setattr(prog, flag[2:].replace("-", "_"), True)
            k += 1
            continue
        if flag == "--gs":
            prog.gs = "::tse::nativeTeb()" if args[k + 1] == "gTeb" else args[k + 1]
            k += 2
            continue
        if flag == "--pause":
            prog.pause = args[k + 1]
            k += 2
            continue
        if flag == "--executed":
            prog.executed = (prog.executed or set()) | {int(x, 16) for x in open(args[k + 1]).read().split()}
            k += 2
            continue
        if flag == "--jobs":
            prog.jobs = int(args[k + 1])
            k += 2
            continue
        if flag == "--roots-file":
            prog.roots |= {int(x, 16) for x in open(args[k + 1]).read().split()}
            k += 2
            continue
        if flag in ("--export", "--extern", "--root", "--taken", "--stop"):
            getattr(prog, flag[2:] + "s").add(int(args[k + 1], 16))
            k += 2
            continue
        if flag == "--probe":
            prog.probes.add(int(args[k + 1], 16))
            k += 2
            continue
        if flag == "--entry":
            e, en, es = args[k + 1].split("=", 2)
            entries.append((int(e, 16), en, es))
            k += 2
            continue
        if flag == "--qsort":
            prog.qsort_cmps.append(int(args[k + 1], 16))
            k += 2
            continue
        if flag == "--dispatch":
            t, n = args[k + 1].split("=", 1)
            prog.dispatch[int(t, 16)] = int(n, 0)
            k += 2
            continue
        if flag == "--stack":
            stack = int(args[k + 1], 0)
            k += 2
            continue
        if flag in ("--call-entry", "--import-entry", "--dispatch-fallback"):
            setattr(prog, flag[2:].replace("-", "_"), args[k + 1])
            k += 2
            continue
        if flag == "--rsp-arg":
            rsp_arg = True
            k += 1
            continue
        a, stmt = args[k + 1].split("=", 1)
        mapping = {"--call": prog.calls, "--icall": prog.icalls, "--global": prog.globals, "--site": prog.sites}[flag]
        address = int(a, 16)
        if address in mapping and mapping[address] != stmt:
            raise SystemExit(f"conflicting {flag} for 0x{address:x}: {mapping[address]!r} vs {stmt!r}")
        mapping[address] = stmt
        k += 2
    entries = [(rva, name, sig)] + entries
    for e in [e for e, _, _ in entries] + sorted(prog.exports | prog.roots):
        if e not in prog.externs:
            prog.need(e)
    bodies = prog.lift_all()
    print(f"// Generated by engine/tools/lift.py from GTA5_Enhanced 0x{rva:x}; regenerate, do not edit.")
    print(f"// python3 engine/tools/lift.py {shlex.join(sys.argv[1:])}")
    if prog.follow:
        print(f"// {len(bodies)} functions: {' '.join(f'{f:x}' for f in bodies)}")
    print(f"namespace f{rva:x} {{")
    print("using Cpu = LiftCpu;")
    for f in sorted(prog.externs):
        print(f'extern "C" void lift_{f:x}(Cpu& c);')
    if prog.probes:
        print('extern "C" void liftProbe(uint64_t rva, const uint64_t* g, const uint8_t* x);')
    for crva, (cname, size) in sorted(prog.consts.items()):
        data = prog.im.bytes(crva, size)
        print(f"alignas(16) static const uint8_t {cname}[{size}] = {{{', '.join(f'0x{b:02x}' for b in data)}}};")
    for f in bodies:
        print(f"static void f{f:x}(Cpu& c);")
    if prog.open_sites:
        print("static void liftDispatch(Cpu& c, uint64_t site, uint64_t target);")
    for f, body in bodies.items():
        print(f"static void f{f:x}(Cpu& c) {{")
        print("    simd::f32x4* x = c.x;")
        print("    uint64_t* g = c.g;")
        print("    bool zf = false, sf = false, cf = false, of = false, pf = false;")
        if prog.hook_bits:
            # a hooked function (liftHookBits, set at run time) is the platform's: its handler, then the return (the
            # caller pops the return address, as after every translated function)
            print(f"    if (liftHookBits[{f >> 3:#x}] & {1 << (f & 7):#x}) {{ liftHook(c, {f:#x}, g[4]); return; }}")
        if any("xh[" in line for line in body):
            print("    simd::f32x4 xh[16] = {};")
        for line in body:
            print(line)
        print("Lret:")
        print("    (void)x, (void)g, (void)zf, (void)sf, (void)cf, (void)of, (void)pf;")
        print("}")
    if prog.open_sites:
        print("static void liftDispatch(Cpu& c, uint64_t site, uint64_t target) {")
        print("    simd::f32x4* x = c.x;")
        print("    uint64_t* g = c.g;")
        print("    (void)x;")
        print("    switch (target) {")
        for f in bodies:
            if f not in prog.calls:
                print(f"    case {f:#x}: f{f:x}(c); return;")
        # g[4] in a --call statement is the rsp at the call; here it points at the pushed return address
        for f, stmt in sorted(prog.calls.items()):
            print(f"    case {f:#x}: g[4] += 8; {Lifter.host_statement(stmt)} g[4] -= 8; return;")
        if prog.dispatch_fallback:
            print(f"    default: if ({prog.dispatch_fallback}) return; liftBadTarget(site, target);")
        else:
            print("    default: liftBadTarget(site, target);")
        print("    }")
        print("}")
    if prog.import_entry:
        print(f"static void {prog.import_entry}(Cpu& c, uint64_t slot) {{")
        print("    simd::f32x4* x = c.x; uint64_t* g = c.g; (void)x;")
        print("    switch (slot) {")
        statements = {slot: CRT[name] for slot, name in imports().items() if name in CRT and name != "qsort"}
        statements.update(prog.icalls)
        for slot, stmt in sorted(statements.items()):
            print(f"    case {slot:#x}: g[4] += 8; {Lifter.host_statement(stmt)} g[4] -= 8; return;")
        print("    default: liftBadTarget(0, slot);")
        print("    }")
        print("}")
    for f in sorted(prog.exports):
        print(f'extern "C" void lift_{f:x}(Cpu& c) {{ f{f:x}(c); }}')
    for e in entries:
        emit_entry(prog, *e, stack, rsp_arg)
    if prog.return_rewrites and not prog.open_sites:
        raise SystemExit("--return-rewrites needs --open-sites")
    if prog.call_entry:
        if not prog.open_sites:
            raise SystemExit("--call-entry needs --open-sites")
        emit_entry(prog, None, prog.call_entry, "rcx:u64->void", stack, rsp_arg)
    print(f"}}  // namespace f{rva:x}")


def emit_entry(prog, rva, name, sig, stack, rsp_arg):
    """The C++ function of one entry: the signature's arguments into the register file, its own stack, the call."""
    params, ret = sig.split("->")
    cty = {"ptr": "const void*", "f32": "float", "u64": "uint64_t", "u32": "uint32_t"}
    plist, init = [], []
    for p in params.split(",") if params else []:
        where, ty = p.split(":")
        nm = f"a_{where}"
        plist.append(f"{cty[ty]} {nm}")
        v = f"reinterpret_cast<uint64_t>({nm})" if ty == "ptr" else f"static_cast<uint64_t>({nm})"
        if where.startswith("xmm"):
            init.append(f"x[{int(where[3:])}] = simd::set_ss({nm});")
        elif where.startswith("s"):
            off = int(where[1:], 16)
            init.append(f"wr<float>(g[4] + {off:#x}, {nm});" if ty == "f32" else f"wr<uint64_t>(g[4] + {off:#x}, {v});")
        else:
            init.append(f"g[{GPR[where][0]}] = {v};")
    rty = {"al": "uint8_t", "eax": "uint32_t", "rax": "uint64_t", "xmm0": "float", "void": "void"}[ret]
    rexpr = {"al": "static_cast<uint8_t>(g[0])", "eax": "static_cast<uint32_t>(g[0])", "rax": "g[0]",
             "xmm0": "lane0(x[0])", "void": ""}[ret]
    if rva is None:
        plist.append("uint64_t a_target")
    print(f"{rty} {name}({', '.join((['uint64_t a_rsp'] if rsp_arg else []) + plist)}) {{")
    print("    Cpu c{};")
    print("    simd::f32x4* x = c.x;")
    print("    uint64_t* g = c.g;")
    if not rsp_arg:
        print(f"    alignas(16) uint8_t stack[{stack:#x}];")
        print("    liftHostRange(stack, sizeof stack);")
    for crva, (cname, size) in sorted(prog.consts.items()):
        print(f"    liftHostRange({cname}, sizeof {cname});")
    for grva, expr in sorted(prog.globals.items()):
        if not expr.startswith("G("):
            print(f"    liftHostRange({expr}, sizeof *({expr}));")
    if rsp_arg:
        print("    g[4] = a_rsp;  // entry rsp: return address slot, on the caller's stack")
    else:
        print(f"    g[4] = reinterpret_cast<uint64_t>(stack) + {stack - 0x1000:#x} + 8;  // entry rsp: return address slot")
    for s in init:
        print("    " + s)
    if rva is None:
        print("    liftDispatch(c, 0, a_target);")
    else:
        print(f"    lift_{rva:x}(c);" if rva in prog.externs else f"    f{rva:x}(c);")
    print("    (void)x;")
    if ret != "void":
        print(f"    return {rexpr};")
    print("}")


class Program:
    """The functions of one translation: the root and, with --follow, every direct callee without a --call."""

    def __init__(self):
        self.im = img()
        self.md = capstone.Cs(capstone.CS_ARCH_X86, capstone.CS_MODE_64)
        self.md.detail = True
        self.follow = False
        self.gs = None  # --gs: address expression of the gs segment base (Windows TEB)
        self.pause = None  # --pause: the statement of a pause instruction (a spin-wait), else none
        self.calls, self.icalls, self.globals, self.sites = {}, {}, {}, {}
        self.consts = {}  # rva -> (name, size)
        self.probes = set()  # --probe: function rvas
        self.qsort_cmps = []  # --qsort: comparator rvas
        self.dispatch = {}  # --dispatch: opcode table rva -> number of opcodes
        self.exports, self.externs = set(), set()  # --export / --extern: function rvas
        self.roots = set()  # --root: function rvas lifted into the tree for liftDispatch
        self.import_entry = None  # --import-entry: native-entry register file to existing import services
        self.call_entry = None  # --call-entry: name of the entry that runs the tree function at a run-time rva
        self.dispatch_fallback = None  # --dispatch-fallback: required external service after known cases
        self.executed = None  # --executed: instruction rvas seen executing
        self.todo, self.order, self.seen = [], [], set()
        self.jobs = 1  # --jobs: worker processes for lift_all
        self.open_sites = False  # --open-sites: unmapped indirect calls become liftBadTarget (fatal at run time)
        self.vtables_global = False  # --vtables-global: lea of a .rdata vtable is the game's address G(rva)
        self.rdata_global = False  # --rdata-global: every .rdata address is the game's address G(rva)
        self.takens = set()  # --taken: function rvas whose lea of a function's address lifts that function too
        self.stops = set()  # --stop: instruction rvas where the function returns
        self.return_rewrites = False  # --return-rewrites: a call whose return address was rewritten jumps there
        self.guard_stack = False  # --guard-stack: retain ordered push/lea/xchg stack writes in disguised jumps
        self.text_pool = False  # --text-pool: a code address the code loads from .text lifts that function too
        self.hook_bits = False  # --hook-bits: hooks set at run time (liftHookBits)
        self.lift_taken = False  # --lift-taken: every function whose address a lifted function takes is lifted too
        self.import_host = False  # --import-host: an import without --icall (not a CRT function) is liftImport
        self.check = False  # --check: report every function that does not translate, then fail
        self.caller, self.current = {}, None

    def const(self, rva, size):
        self.consts[rva] = (f"k{rva:x}", max(size, 16, self.consts.get(rva, ("", 0))[1]))
        return self.consts[rva][0]

    def need(self, rva):
        if rva in self.calls:  # a --call function is its statement, never translated
            return
        if rva not in self.seen:
            self.seen.add(rva)
            self.order.append(rva)
            self.todo.append(rva)
            self.caller[rva] = self.current

    def lift_one(self, f):
        """Translates f in a worker: (f, body or None, error, functions it needed, constants it added)."""
        before, consts = len(self.order), dict(self.consts)
        self.current = f
        try:
            body, error = Lifter(self, f).lift(), None
        except SystemExit as e:
            body, error = None, str(e)
        return f, body, error, self.order[before:], {k: v for k, v in self.consts.items() if consts.get(k) != v}

    def lift_all(self):
        bodies, errors = {}, []
        if self.jobs > 1:
            # waves: the functions known so far in parallel, then the ones they need, in a deterministic order
            import multiprocessing
            global _PROGRAM
            _PROGRAM = self
            with multiprocessing.get_context("fork").Pool(self.jobs) as pool:
                while self.todo:
                    wave, self.todo = self.todo, []
                    for f, body, error, needed, consts in pool.imap(_lift_one, wave, chunksize=32):
                        if error is not None:
                            if not self.check:
                                raise SystemExit(f"in 0x{f:x}: {error}")
                            errors.append((f, error))
                        else:
                            bodies[f] = body
                        self.current = f
                        for n in needed:
                            self.need(n)
                        for k, v in consts.items():
                            self.consts[k] = (v[0], max(v[1], self.consts.get(k, ("", 0))[1]))
        while self.todo:
            f = self.todo.pop(0)
            self.current = f
            try:
                bodies[f] = Lifter(self, f).lift()
            except SystemExit as e:
                if not self.check:
                    raise SystemExit(f"in 0x{f:x}: {e}")
                errors.append((f, str(e)))
        if errors:
            for f, e in errors:
                chain, c = [], f
                while c is not None:
                    chain.append(f"{c:x}")
                    c = self.caller.get(c)
                print(f"{' <- '.join(chain)}: {e}", file=sys.stderr)
            raise SystemExit(f"{len(errors)} of {len(self.order)} functions do not translate")
        return {f: bodies[f] for f in self.order}


_PROGRAM = None


def _lift_one(f):
    # a pool worker that exits (SystemExit is not an Exception to multiprocessing) leaves the pool waiting forever
    try:
        return _PROGRAM.lift_one(f)
    except SystemExit as failure:
        raise RuntimeError(str(failure)) from None


if __name__ == "__main__":
    main()
