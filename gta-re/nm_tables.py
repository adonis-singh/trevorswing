"""Euphoria's behaviour list and message set from the runtime dump (docs/re-gta/euphoria.md).

  python3 gta-re/nm_tables.py behaviours   # id, name, vtable, activate / deactivate / tick / parameter-update slots
  python3 gta-re/nm_tables.py messages     # script message id, message name and its parameter names, one per line

Behaviour names: the 34 pointers at .data 0x29490c0 (indexed by behaviour id). Vtables: the per-agent behaviour
constructor 0x217de40 stores each object's vtable, then the object into slot <id> of the agent's array (+8 + 8 id).
Messages: the name pointers from .data 0x29261f0 to nmstring_end (0x2928b40); a message name is followed by an
empty-string entry, or (catchFall, fallOverWall, highFall, pointGun, teeter) is a behaviour name followed by a second
pointer to itself, then its parameter names; shot declares ftkReleasePointGun twice. A message's script id (CREATE_NM_MESSAGE) is the index of its name in
that list: 0 stopAllBehaviours, 372 armsWindmill, 1151 staggerFall.
"""
import os
import re
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from gta5 import img  # noqa: E402
import xref  # noqa: E402

BEHAVIOUR_NAMES = 0x29490C0
BEHAVIOUR_COUNT = 34
BEHAVIOUR_CTOR = 0x217DE40
MESSAGES_BEGIN = 0x29261F0
MESSAGES_END = 0x2928B40
VTABLES = (0x2731600, 0x2732000)


def vtable_stores(im, rva, into_calls):
    """(instruction, vtable) over the function at rva, vtable being what the instruction stores at an object's +0
    (else None). highFall and smartFall also store a member's vtable at +0x40; pointGun is built by its own
    constructor 0x21e0790, so with into_calls a direct call yields its callee's first vtable (leaf callees without
    .pdata construct nothing)."""
    f = im.func_of(rva)
    if f is None:
        return
    lea = {}
    for ins in xref._disasm().disasm(im.bytes(f[0], f[1] - f[0]), 0x140000000 + f[0]):
        vt = None
        m = re.match(r"(\w+), \[rip \+ (0x[0-9a-f]+)\]$", ins.op_str)
        if ins.mnemonic == "lea" and m:
            t = ins.address + ins.size + int(m.group(2), 16) - 0x140000000
            if VTABLES[0] <= t < VTABLES[1]:
                lea[m.group(1)] = t
        m = re.match(r"qword ptr \[(\w+)\], (\w+)$", ins.op_str)
        if ins.mnemonic == "mov" and m and m.group(2) in lea:
            vt = lea.pop(m.group(2))
        if ins.mnemonic == "call" and into_calls and re.match(r"0x[0-9a-f]+$", ins.op_str):
            vt = next((v for _, v in vtable_stores(im, int(ins.op_str, 16) - 0x140000000, False) if v), None)
        yield ins, vt


def behaviours():
    im = img()
    names = [im.cstr(im.ptr_rva(BEHAVIOUR_NAMES + 8 * i)) for i in range(BEHAVIOUR_COUNT)]
    vt = None
    out = {}
    for ins, v in vtable_stores(im, BEHAVIOUR_CTOR, True):
        if v is not None:
            vt = v
        m = re.match(r"qword ptr \[r\w+ \+ r\w+ \+ (0x[0-9a-f]+|8)\], r\w+$", ins.op_str)
        if ins.mnemonic == "mov" and m and vt is not None:
            out[(int(m.group(1), 0) - 8) // 8] = vt
            vt = None
    return names, out


def messages():
    im = img()
    ents = [im.cstr(im.ptr_rva(a)) for a in range(MESSAGES_BEGIN, MESSAGES_END, 8)]
    names = set(behaviours()[0])
    msgs = []
    for i, s in enumerate(ents):
        if s == "" or (i and ents[i - 1] == s and s in names):
            continue
        if i + 1 < len(ents) and (ents[i + 1] == "" or (ents[i + 1] == s and s in names)):
            msgs.append([i, s])
        else:
            msgs[-1].append(s)
    return msgs


def main():
    what = sys.argv[1]
    if what == "behaviours":
        im = img()
        names, vts = behaviours()
        for i, n in enumerate(names):
            v = vts.get(i)
            slots = " ".join(f"{im.ptr_rva(v + 8 * k):x}" for k in (2, 3, 5, 6)) if v else "-"
            print(f"{i:2d} {n:28s} {v or 0:x} {slots}")
    elif what == "messages":
        for i, *names in messages():
            print(i, " ".join(names))
    else:
        sys.exit(f"unknown table {what}")


if __name__ == "__main__":
    main()
