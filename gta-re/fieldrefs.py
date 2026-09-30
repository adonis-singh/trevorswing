"""Find instructions using a given memory displacement (struct field offset) in a code range.

Usage:
  python3 gta-re/fieldrefs.py <disp_hex>[,<disp_hex>...] <start_rva> <end_rva> [-w]
    -w   only writes (memory operand is the destination)
Prints function, address and instruction for every memory operand [reg + disp] with a non-RIP base.
"""
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import capstone.x86 as x86  # noqa: E402
from gta5 import BASE, img  # noqa: E402
import xref  # noqa: E402


def scan(disps, start, end, writes_only=False):
    im = img()
    md = xref._disasm()
    p = im.pdata
    rows = p[(p[:, 0] >= start) & (p[:, 0] < end)]
    for b, e, _ in rows:
        b, e = int(b), int(e)
        for ins in md.disasm(im.bytes(b, e - b), BASE + b):
            for k, op in enumerate(ins.operands):
                if op.type == x86.X86_OP_MEM and op.mem.base not in (0, x86.X86_REG_RIP) and \
                        op.mem.disp in disps:
                    if writes_only and not (k == 0 and op.access & 2):
                        continue
                    root = im.func_of(b)[0]
                    yield root, ins.address - BASE, f"{ins.mnemonic} {ins.op_str}"


def main():
    disps = {int(x, 16) for x in sys.argv[1].split(",")}
    start, end = int(sys.argv[2], 16), int(sys.argv[3], 16)
    w = "-w" in sys.argv
    for root, a, text in scan(disps, start, end, w):
        print(f"fn_{root:x}  {a:x}: {text}")


if __name__ == "__main__":
    main()
