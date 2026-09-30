"""Floating-point instruction statistics over the .pdata functions in RVA ranges.

  python3 gta-re/insnstats.py <start> <end> [<start> <end> ...]   # histogram of FP/SIMD mnemonics
  python3 gta-re/insnstats.py -f <regex> <start> <end> ...         # list sites whose mnemonic matches
"""
import re
import sys

import numpy as np

from gta5 import img
from xref import _disasm

FP = re.compile(r"^v?(.*(ss|sd|ps|pd)|.*fmadd.*|.*fmsub.*|.*fnmadd.*|.*fnmsub.*|rsqrt.*|rcp.*|"
                r"blendv.*|round.*|cvt.*|comis.*|ucomis.*|dp.*|shuf.*|unpck.*|insert.*|extract.*|"
                r"perm.*|broadcast.*|zeroupper|fld.*|fst.*|fmul.*|fadd.*)$")


def functions(start, end):
    p = img().pdata
    sel = p[(p[:, 0] >= start) & (p[:, 0] < end)]
    return [(int(b), int(e)) for b, e, _ in sel]


def sweep(ranges, pattern=None):
    im = img()
    md = _disasm()
    hist = {}
    sites = []
    for start, end in ranges:
        for b, e in functions(start, end):
            for ins in md.disasm(im.bytes(b, e - b), b):
                m = ins.mnemonic
                if pattern is not None:
                    if pattern.search(m):
                        sites.append((ins.address, m, ins.op_str))
                elif FP.match(m):
                    hist[m] = hist.get(m, 0) + 1
    return hist, sites


def main(argv):
    pattern = None
    if argv[0] == "-f":
        pattern = re.compile(argv[1])
        argv = argv[2:]
    nums = [int(a, 16) for a in argv]
    ranges = list(zip(nums[0::2], nums[1::2]))
    hist, sites = sweep(ranges, pattern)
    if pattern is not None:
        fo = img().func_of
        for a, m, o in sites:
            print(f"{a:x}  fn_{fo(a)[0]:x}  {m} {o}")
        print(f"{len(sites)} sites")
        return
    for m, n in sorted(hist.items(), key=lambda kv: -kv[1]):
        print(f"{n:8d}  {m}")


if __name__ == "__main__":
    main(sys.argv[1:])
