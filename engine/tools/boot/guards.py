#!/usr/bin/env python3
"""The addresses GTA's protection guards return to (docs/re-gta/boot.md, Protected code), for lift_boot.sh's
guarded list. Usage: guards.py <boot.inc> [workers]: prints the targets that are not functions of that tree.

A guard rewrites return addresses on the stack, so a `ret` lands where no call was. Every direct call or jump of
the tree into the protection's .text (itself, or through up to two call/jmp stubs) is emulated on the dump
(unicorn) from that instruction, the stack above it holding sentinel return addresses and all registers 0; a
guard's targets do not depend on its caller. The run ends at a sentinel, a fault (registers of 0 reach unmapped
memory soon after the guard) or after 30M instructions. Reported: each block reached by a `ret` that does not
follow a call instruction, and each .text address written into a sentinel slot that does not follow one.
"""
import re
import sys
from multiprocessing import Pool

sys.path.insert(0, 'gta-re')
from capstone import CS_ARCH_X86, CS_MODE_64, Cs
from gta5 import BASE, img
from unicorn import UC_ARCH_X86, UC_HOOK_BLOCK, UC_HOOK_MEM_WRITE, UC_MODE_64, Uc, UcError
from unicorn import x86_const as x

PROTECTION = (0x5123000, 0x5123000 + 0xa5e000)  # the protection's .text section
STACK, TEB, SENTINEL = 0x7f0000000000, 0x7e0000000000, 0xdead000000
REGS = [getattr(x, f'UC_X86_REG_{r}') for r in
        'RAX RBX RCX RDX RSI RDI RBP R8 R9 R10 R11 R12 R13 R14 R15'.split()]

im = img()
md = Cs(CS_ARCH_X86, CS_MODE_64)
size = (len(im.mem) + 0xfff) & ~0xfff
text = [(va, va + vs) for n, va, vs in im.sections if n == '.text']
mu = None


def insn(rva):
    return next(md.disasm(im.bytes(rva, 16), rva), None)


def after_call(rva):
    for k in (2, 3, 5, 6, 7):
        i = insn(rva - k)
        if i and i.size == k and i.mnemonic == 'call':
            return True
    return False


def enters_protection(target):
    for _ in range(3):
        if PROTECTION[0] <= target < PROTECTION[1]:
            return True
        i = insn(target)
        if not i or i.mnemonic not in ('call', 'jmp') or not i.op_str.startswith('0x'):
            return False
        target = int(i.op_str, 16) - BASE
    return PROTECTION[0] <= target < PROTECTION[1]


def ends_in_ret(rva, n):
    last = None
    for i in md.disasm(im.bytes(rva, n), rva):
        last = i
    return last is not None and last.mnemonic == 'ret'


def init():
    global mu
    mu = Uc(UC_ARCH_X86, UC_MODE_64)
    mu.mem_map(BASE, size)
    mu.mem_map(STACK - 0x100000, 0x200000)
    mu.mem_map(TEB, 0x10000)


def run(site):
    mu.mem_write(BASE, bytes(im.mem))
    mu.mem_write(TEB, bytes(0x10000))
    mu.mem_write(STACK, b''.join((SENTINEL + 8 * k).to_bytes(8, 'little') for k in range(16)))
    for r in REGS:
        mu.reg_write(r, 0)
    mu.reg_write(x.UC_X86_REG_RSP, STACK)
    mu.reg_write(x.UC_X86_REG_GS_BASE, TEB)
    found, prev, rets = set(), [None], {}

    def block(uc, addr, n, _):
        rva, last = addr - BASE, prev[0]
        prev[0] = (rva, n)
        if last is None or not 0 <= rva < size:
            return
        if last not in rets:
            rets[last] = ends_in_ret(*last)
        if rets[last] and not after_call(rva):
            found.add(rva)

    def write(uc, access, addr, n, value, _):
        rva = value - BASE
        if n == 8 and any(a <= rva < b for a, b in text) and not after_call(rva):
            found.add(rva)

    hooks = [mu.hook_add(UC_HOOK_BLOCK, block), mu.hook_add(UC_HOOK_MEM_WRITE, write, begin=STACK, end=STACK + 0x7f)]
    try:
        mu.emu_start(BASE + site, SENTINEL + 0x1000, count=30_000_000)
    except UcError:
        pass
    for h in hooks:
        mu.hook_del(h)
    return found


def main():
    src = open(sys.argv[1]).read()
    functions = {int(a, 16) for a in re.findall(r'^static void f([0-9a-f]+)\(Cpu& c\);', src, re.M)}
    calls = re.findall(r'^    // ([0-9a-f]+): (?:call|jmp) 0x([0-9a-f]+)$', src, re.M)
    sites = sorted({int(a, 16) for a, t in calls if enters_protection(int(t, 16) - BASE)})
    targets = set()
    with Pool(int(sys.argv[2]) if len(sys.argv) > 2 else 8, initializer=init) as pool:
        for found in pool.imap_unordered(run, sites):
            targets |= found
    print(' '.join(f'{t:x}' for t in sorted(targets - functions)))


if __name__ == '__main__':
    main()
