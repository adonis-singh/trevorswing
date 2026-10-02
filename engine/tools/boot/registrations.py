"""registrations.py ROOT... --inits INIT... : what the parser needs to load the structures registered from ROOT...
Line 1: the structure registrations reachable from ROOT... by direct calls and by registrations taken with lea (a
registration calls the structure constructor 0xae9640 and registers its members' structures by calling their
registrations; 0x15d7d0 takes fwAllConfigs' with lea). lift_boot.sh lifts what each takes (the structure's new,
placement new, delete, get structure).
Line 2: the static initializers among INIT... that take one of those registrations (they put them on the parser's
registration list and store the factories of their members' containers); lift_boot.sh lifts what each takes.
Line 3: the vtables (.rdata, first qword in .text) built by the functions that the registrations and those
initializers take and by their direct callees (outside the parser and operator new/delete): the structures' classes
(placement new runs the constructor) and the containers the factories build."""
import re
import sys
sys.path.insert(0, 'gta-re')
from capstone import Cs, CS_ARCH_X86, CS_MODE_64
from gta5 import img, BASE

STRUCTURE_NEW = 0xae9640
OPERATOR_NEW_DELETE = (0x16b0, 0x18a0, 0x18b0, 0x18d0)
im = img()
md = Cs(CS_ARCH_X86, CS_MODE_64)


def refs(f):
    """(direct call and jump targets, lea rip-relative targets) of f's pdata range; none for a pdata-less leaf."""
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


def follow(t):
    return t != STRUCTURE_NEW and im.section_of(t) == '.text' and not 0xa90000 <= t < 0xb20000


split = sys.argv.index('--inits')
seen, todo, registrations = set(), [int(a, 16) for a in sys.argv[1:split]], set()
while todo:
    f = todo.pop()
    if f in seen:
        continue
    seen.add(f)
    calls, taken = refs(f)
    if STRUCTURE_NEW in calls:
        registrations.add(f)
    todo += [t for t in calls if follow(t)]
    todo += [t for t in taken if follow(t) and STRUCTURE_NEW in refs(t)[0]]
inits = sorted({f for f in (int(a, 16) for a in sys.argv[split + 1:]) if refs(f)[1] & registrations})
seen, vtables = set(OPERATOR_NEW_DELETE), set()
todo = [t for f in registrations | set(inits) for t in refs(f)[1] if follow(t)]
while todo:
    f = todo.pop()
    if f in seen:
        continue
    seen.add(f)
    calls, taken = refs(f)
    vtables |= {t for t in taken if im.section_of(t) == '.rdata'
                and im.section_of((im.u64(t) - BASE) % 2**64) == '.text'}
    todo += [t for t in calls if follow(t)]
for row in (registrations, inits, vtables):
    print(' '.join(f'{f:x}' for f in sorted(row)))
