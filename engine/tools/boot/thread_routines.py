#!/usr/bin/env python3
# The routines of the threads a lifted tree can create: at every call of GTA's thread creators 0x138370 and
# 0x12c930 (routine in rcx) that boot.inc lifted, the address the last `lea rcx, [rip+X]` before it loads.
# Prints those whose function boot.inc does not have.   Usage: thread_routines.py engine/src/boot/boot.inc
import re
import sys

import numpy as np

sys.path.insert(0, 'gta-re')
from gta5 import BASE, DATA, img  # noqa: E402
from capstone import CS_ARCH_X86, CS_MODE_64, Cs  # noqa: E402
from capstone.x86 import X86_OP_MEM, X86_OP_REG, X86_REG_RCX, X86_REG_RIP  # noqa: E402

CREATORS = (0x138370, 0x12c930)

text = open(sys.argv[1]).read()
lifted = {int(a, 16) for a in re.findall(r'^    // ([0-9a-f]+): ', text, re.M)}
have = {int(a, 16) for a in re.findall(r'^static void f([0-9a-f]+)\(Cpu& c\);', text, re.M)}
im = img()
calls = np.load(DATA + '/calls.npz')
md = Cs(CS_ARCH_X86, CS_MODE_64)
md.detail = True
missing = set()
for src, tgt in zip(calls['src'], calls['tgt']):
    if int(tgt) not in CREATORS or int(src) not in lifted:
        continue
    start = int(src) - 0x60
    code = im.bytes(start, 0x60 + 5)
    routine = None
    for off in range(0x60):
        ins = list(md.disasm(code[off:], BASE + start + off))
        if not ins or not any(i.address == BASE + int(src) for i in ins):
            continue
        for i in ins:
            if i.address >= BASE + int(src):
                break
            ops = i.operands
            if (i.mnemonic == 'lea' and ops[0].type == X86_OP_REG and ops[0].reg == X86_REG_RCX
                    and ops[1].type == X86_OP_MEM and ops[1].mem.base == X86_REG_RIP):
                routine = i.address + i.size + ops[1].mem.disp - BASE
        break
    if routine is None:
        print(f'{int(src):x}: no lea rcx before the call', file=sys.stderr)
    elif routine not in have:
        missing.add(routine)
print(' '.join(f'{r:x}' for r in sorted(missing)))
