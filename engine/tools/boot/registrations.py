"""registrations.py ROOT... --inits INIT... : what the parser needs to load the structures registered from ROOT...
The registrations: reachable from ROOT... by direct calls and by registrations taken with lea (a registration calls
the structure constructor 0xae9640 and registers its members' structures by calling their registrations; 0x15d7d0
takes fwAllConfigs' with lea); each takes its structure's new, placement new, delete and get structure.
The config initializers: the static initializers among INIT... that take one of those registrations (they put them
on the parser's registration list and store the factories of their members' containers).
The callbacks: what the registrations and the config initializers take, with their direct callees (code_refs.closure;
placement new runs the structure's constructor, which installs its vtable and, for CGameConfig, the thread callback
[0x2e2edc0]).
Line 1: the registrations, the config initializers and the callbacks, whose taken functions lift_boot.sh lifts.
Line 2: the vtables the callbacks take."""
import sys
from code_refs import closure, im, outside_parser, refs

STRUCTURE_NEW = 0xae9640


def follow(t):
    return t != STRUCTURE_NEW and outside_parser(t)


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
inits = {f for f in (int(a, 16) for a in sys.argv[split + 1:]) if refs(f)[1] & registrations}
callbacks, vtables = closure(t for f in registrations | inits for t in refs(f)[1] if follow(t))
for row in (registrations | inits | callbacks, vtables):
    print(' '.join(f'{f:x}' for f in sorted(row)))
