"""--site arguments for re/lift_msm2.py from cloth_oracle --trace edges: every indirect call/jmp the traces saw, with
the targets it reached (HOST: host code). Usage: sites.py data/cloth/traces/*.edges"""
import sys

import capstone
import numpy as np

im = np.load('data/re/image.npy', mmap_mode='r')  # re/msm2.py's image cache
md = capstone.Cs(capstone.CS_ARCH_X86, capstone.CS_MODE_64)
targets = {}
for path in sys.argv[1:]:
    for line in open(path):
        a, b = (int(x, 16) for x in line.split())
        if a:
            targets.setdefault(a, set()).add(b)
for a in sorted(targets):
    ins = next(md.disasm(bytes(im[a:a + 16]), a), None)
    if ins is None or ins.mnemonic not in ('call', 'jmp') or ins.op_str.startswith('0x'):
        continue
    if 'rip' in ins.op_str:
        continue
    t = sorted(t for t in targets[a] if t != a + ins.size)
    print(f"{a:#x} {ins.mnemonic} {ins.op_str}: {",".join(hex(x) for x in t) or "HOST"}")
