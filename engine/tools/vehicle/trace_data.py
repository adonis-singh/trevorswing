"""What a traced call executed (tse_vehphys_replay --trace): functions with executed instruction counts, and the
.data/.bss globals those instructions address RIP-relative (to record as pre dumps).

  python3 engine/tools/vehicle/trace_data.py <trace.txt> [--spec PREFIX]

--spec prints `pre g_<rva> img+0x<rva> <size>` lines covering the globals (runs merged within 0x40 bytes).
"""
import os
import sys

sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..", "..", "gta-re"))
import capstone  # noqa: E402
from capstone import x86  # noqa: E402
from gta5 import BASE, img  # noqa: E402

argv = sys.argv[1:]
spec = "--spec" in argv
if spec:
    argv.remove("--spec")
rvas = [int(line, 16) for line in open(argv[0]) if line.strip()]
im = img()
md = capstone.Cs(capstone.CS_ARCH_X86, capstone.CS_MODE_64)
md.detail = True

funcs = {}
data = {}  # rva -> (size, {mnemonic})
for r in rvas:
    fr = im.func_of(r, root=True)
    key = fr[0] if fr else r
    funcs[key] = funcs.get(key, 0) + 1
    ins = next(md.disasm(im.bytes(r, 16), BASE + r))
    for op in ins.operands:
        if op.type == x86.X86_OP_MEM and op.mem.base == x86.X86_REG_RIP:
            t = ins.address + ins.size + op.mem.disp - BASE
            if im.section_of(t) not in (".rdata", ".text") and ins.mnemonic != "call" and not ins.mnemonic.startswith("j"):
                n = max(op.size, 1) if ins.mnemonic != "lea" else 8
                old = data.get(t, (0, set()))
                data[t] = (max(old[0], n), old[1] | {ins.mnemonic})

if spec:
    runs = []
    for t in sorted(data):
        n = data[t][0]
        if runs and t <= runs[-1][1] + 0x40:
            runs[-1][1] = max(runs[-1][1], t + n)
        else:
            runs.append([t, t + n])
    for lo, hi in runs:
        lo &= ~0xf
        print(f"  pre g_{lo:x} img+{lo:#x} {(hi - lo + 0xf) & ~0xf:#x}")
    sys.exit(0)

print(f"{len(rvas)} instructions in {len(funcs)} functions")
for f, n in sorted(funcs.items()):
    print(f"  {f:#x} {n}")
print(f"{len(data)} globals")
for t in sorted(data):
    n, ms = data[t]
    print(f"  {t:#x} {im.section_of(t)} {n} {' '.join(sorted(ms))}")
