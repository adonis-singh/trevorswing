"""What GTA's functions reference, decoded with capstone from the dump image (gta-re/gta5.py).
  refs(f): (direct call and jump targets, lea rip-relative targets) of f's pdata range; none for a pdata-less leaf
  closure(roots): the functions reachable from roots by direct calls outside the parser (0xa90000-0xb20000) and
    operator new/delete, and the vtables (.rdata, first qword in .text) they take with lea
  python3 code_refs.py ROOT... prints closure(ROOT...)'s vtables."""
import os
import re
import sys
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), '../../../gta-re'))
from capstone import Cs, CS_ARCH_X86, CS_MODE_64
from gta5 import img, BASE

OPERATOR_NEW_DELETE = (0x16b0, 0x18a0, 0x18b0, 0x18d0)
im = img()
md = Cs(CS_ARCH_X86, CS_MODE_64)


def refs(f):
    r = im.func_of(f)
    if r is None:
        return set(), set()
    a, b = r
    calls, taken = set(), set()
    for i in md.disasm(im.bytes(a, b - a), a):
        if i.mnemonic in ('call', 'jmp') and i.op_str.startswith('0x'):
            calls.add(int(i.op_str, 16))
        elif i.mnemonic == 'lea' and (m := re.search(r'\[rip ([+-]) (0x[0-9a-f]+)\]', i.op_str)):
            taken.add(i.address + i.size + (1 if m[1] == '+' else -1) * int(m[2], 16))
    return calls, taken


def outside_parser(t):
    return im.section_of(t) == '.text' and not 0xa90000 <= t < 0xb20000


def closure(roots):
    functions, vtables, todo = set(), set(), list(roots)
    while todo:
        f = todo.pop()
        if f in functions or f in OPERATOR_NEW_DELETE:
            continue
        functions.add(f)
        calls, taken = refs(f)
        vtables |= {t for t in taken if im.section_of(t) == '.rdata'
                    and im.section_of((im.u64(t) - BASE) % 2**64) == '.text'}
        todo += [t for t in calls if outside_parser(t)]
    return functions, vtables


if __name__ == '__main__':
    print(' '.join(f'{v:x}' for v in sorted(closure(int(a, 16) for a in sys.argv[1:])[1])))
