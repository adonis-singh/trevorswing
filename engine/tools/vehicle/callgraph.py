"""Call graph below one or more GTA5_Enhanced functions: direct callees (recursively), sizes, indirect calls.

  python3 engine/tools/vehicle/callgraph.py <rva> [rva...] [--stop rva,...] [--depth N]
"""
import os
import sys

sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..", "..", "gta-re"))
import capstone  # noqa: E402
from capstone import x86  # noqa: E402
from gta5 import BASE, img  # noqa: E402

sys.setrecursionlimit(100000)
argv = sys.argv[1:]
stop = set()
if "--stop" in argv:
    i = argv.index("--stop")
    stop = {int(x, 16) for x in argv[i + 1].split(",")}
    del argv[i:i + 2]
maxdepth = 1 << 30
if "--depth" in argv:
    i = argv.index("--depth")
    maxdepth = int(argv[i + 1])
    del argv[i:i + 2]
roots = [int(a, 16) for a in argv]
im = img()
md = capstone.Cs(capstone.CS_ARCH_X86, capstone.CS_MODE_64)
md.detail = True
seen = {}
order = []
data = {}  # .data operand rva -> {(function, mnemonic, size)}


def visit(rva, depth):
    if rva in seen:
        return
    fr = im.func_of(rva, root=False)
    if fr is None:  # leaf without unwind data: up to the first ret
        n = 0
        for ins in md.disasm(im.bytes(rva, 0x1000), BASE + rva):
            n = ins.address - BASE - rva + ins.size
            if ins.mnemonic in ("ret", "jmp"):
                break
        fr = (rva, rva + n)
    b, e = fr
    calls, icalls, jmps_out = [], 0, []
    for ins in md.disasm(im.bytes(b, e - b), BASE + b):
        for op in ins.operands:
            if op.type == x86.X86_OP_MEM and op.mem.base == x86.X86_REG_RIP:
                t = ins.address + ins.size + op.mem.disp - BASE
                sec = im.section_of(t)
                if sec not in (".rdata", ".text") and ins.mnemonic != "call":
                    data.setdefault(t, set()).add((rva, ins.mnemonic, op.size))
        if ins.mnemonic == "call":
            op = ins.operands[0]
            if op.type == x86.X86_OP_IMM:
                calls.append(op.imm - BASE)
            else:
                icalls += 1
        elif ins.mnemonic == "jmp" and ins.operands[0].type == x86.X86_OP_IMM:
            t = ins.operands[0].imm - BASE
            if not (b <= t < e):
                jmps_out.append(t)
    seen[rva] = (e - b, calls, icalls, jmps_out)
    order.append((depth, rva))
    for c in dict.fromkeys(calls + jmps_out):
        if c not in stop and depth < maxdepth:
            visit(c, depth + 1)


for r in roots:
    visit(r, 0)
total = 0
for depth, rva in order:
    size, calls, icalls, jo = seen[rva]
    total += size
    print(f"{'  ' * depth}{rva:#x} {size}B calls {len(set(calls))} icalls {icalls}" + (f" tailjmp {[hex(j) for j in jo]}" if jo else ""))
print(f"{len(order)} functions, {total} bytes")
print(".data operands (record these):")
for t in sorted(data):
    print(f"  {t:#x} {im.section_of(t)} " + " ".join(sorted(f"{f:#x}:{m}/{n}" for f, m, n in data[t])))
