"""Hero traversal state survey: ClassInfo, vtable overrides, per-frame functions, transitions, code size.

  python3 re/statedump.py htm                     # HeroTransitionManager slot table -> data/re/htm_slots.tsv
  python3 re/statedump.py state <HeroStateX> ...  # processor, Local and Remote classes of each state
  python3 re/statedump.py size <rva> [...]        # code closure size of functions (see closure())
  python3 re/statedump.py into <ClassName>        # HTM slots and other functions referencing its ClassInfo
  python3 re/statedump.py scopes <regex>          # functions referencing matching strings (profiler scopes)
  python3 re/statedump.py tree <rva> [...]        # direct-call tree of own code, shared functions not expanded
  python3 re/statedump.py slotcallers <off> [...]  # functions calling HeroTransitionManager slot at byte offset
  python3 re/statedump.py ability <HeroStateX|rva>... [-x <HeroStateY|rva>...]  # union closure, minus code reachable from -x

For each class of a state: ClassInfo (update phases +0x00/+0x10/+0x18/+0x20/+0x28, instance size +0x78,
parent +0x80), the instance functions called by each batch updater, every vtable slot that differs from
the parent class's vtable (vf11 OnEnter, vf12 CheckTransitions, vf13 OnExit for drivers), and for each own
function: size, ClassInfos and strings referenced, HeroTransitionManager virtual calls (by displacement,
kept only when the resolved slot function is an HTM function) and RequestTransition(ClassInfo) targets.
"""
import os
import re
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import capstone.x86 as x86  # noqa: E402
import numpy as np  # noqa: E402
from msm2 import BASE, DATA, img  # noqa: E402
import classinfo  # noqa: E402
import rtti  # noqa: E402
import xref  # noqa: E402
from disasm import label  # noqa: E402

HTM_VT = 0x542ebe0
HTM_SLOTS = 264
REQUEST_TRANSITION = 0x119fac0
HTM_TSV = os.path.join(DATA, "htm_slots.tsv")
LIB_FANIN = 25  # functions with at least this many direct callers are counted as shared engine code

VOLATILE = {x86.X86_REG_RAX, x86.X86_REG_RCX, x86.X86_REG_RDX, x86.X86_REG_R8, x86.X86_REG_R9,
            x86.X86_REG_R10, x86.X86_REG_R11}
_strs = None
_cis = None
_rt = None
_fanin = None


def strs():
    global _strs
    if _strs is None:
        _strs = {}
        with open(xref.STR_TSV) as fh:
            for line in fh:
                rva, _, text = line.rstrip("\n").split("\t", 2)
                _strs[int(rva, 16)] = text
    return _strs


def cis():
    global _cis
    if _cis is None:
        _cis = classinfo.lookup()
    return _cis


def rt():
    global _rt
    if _rt is None:
        _rt = {}
        for r in rtti.load():
            if r["offset"] == 0:
                _rt.setdefault(r["dem"].split("::")[-1], r)
    return _rt


def fanin():
    global _fanin
    if _fanin is None:
        c = xref._load(xref.CALL_NPZ)
        t, n = np.unique(c["tgt"], return_counts=True)
        _fanin = dict(zip(t.tolist(), n.tolist()))
    return _fanin


def chunks(fn):
    """.pdata chunks of fn, or for a leaf function without .pdata the range up to its first ret/jmp."""
    if img().func_of(fn):
        return img().chunks(fn)
    for ins in xref._disasm().disasm(img().bytes(fn, 512), BASE + fn):
        if ins.mnemonic in ("ret", "jmp"):
            return [(fn, ins.address + ins.size - BASE)]
    return [(fn, fn + 512)]


def all_callees(fn):
    out = []
    for b, _ in chunks(fn):
        if img().func_of(b, root=False):
            out += [t for _, t, _ in xref.callees(b)]
    return out


def fsize(fn):
    return sum(e - b for b, e in chunks(fn))


def scan(fn):
    """ClassInfo names, strings, HTM slot calls, RequestTransition targets, direct callees of fn."""
    im = img()
    md = xref._disasm()
    ci_refs, texts, htm, req, calls = [], [], [], [], []
    last_ci = None
    htm_fns = htm_table_fns()
    for b, e in chunks(fn):
        tm, tmvt = set(), set()  # registers holding the TransitionManager / its vtable (linear pass)
        for ins in md.disasm(im.bytes(b, e - b), BASE + b):
            for op in ins.operands:
                if op.type == x86.X86_OP_MEM and op.mem.base == x86.X86_REG_RIP:
                    t = ins.address + ins.size + op.mem.disp - BASE
                    if t in cis():
                        ci_refs.append(cis()[t])
                        last_ci = cis()[t]
                    elif t in strs():
                        texts.append(strs()[t])
            ops = ins.operands
            if ins.mnemonic == "mov" and len(ops) == 2 and ops[0].type == x86.X86_OP_REG:
                d = ops[0].reg
                tm.discard(d)
                tmvt.discard(d)
                if ops[1].type == x86.X86_OP_MEM and ops[1].mem.index == 0:
                    if ops[1].mem.disp in (0x110, 0xb8) and ops[1].mem.base != x86.X86_REG_RIP:
                        tm.add(d)
                    elif ops[1].mem.disp == 0 and ops[1].mem.base in tm:
                        tmvt.add(d)
                elif ops[1].type == x86.X86_OP_REG and ops[1].reg in tm:
                    tm.add(d)
            if ins.mnemonic in ("call", "jmp") and ins.operands:
                op = ins.operands[0]
                if op.type == x86.X86_OP_MEM and op.mem.base not in (0, x86.X86_REG_RIP) and \
                        op.mem.index == 0 and op.mem.disp < 8 * HTM_SLOTS and op.mem.disp % 8 == 0 and \
                        (op.mem.base in tmvt or op.mem.disp >= 0x100):
                    tgt = im.u64(HTM_VT + op.mem.disp) - BASE
                    if tgt in htm_fns:
                        htm.append((ins.address - BASE, op.mem.disp, tgt))
                elif op.type == x86.X86_OP_IMM:
                    t = op.imm - BASE
                    calls.append(t)
                    if t == REQUEST_TRANSITION:
                        req.append((ins.address - BASE, last_ci))
            if ins.mnemonic == "call":
                tm -= VOLATILE
                tmvt -= VOLATILE
    return ci_refs, texts, htm, req, calls


_htm_fns = None


def htm_table_fns():
    global _htm_fns
    if _htm_fns is None:
        _htm_fns = {}
        im = img()
        for s in range(HTM_SLOTS):
            fn = im.u64(HTM_VT + 8 * s) - BASE
            _htm_fns.setdefault(fn, s)
    return _htm_fns


def htm_name(fn):
    for t in scan_strings(fn):
        m = re.search(r"HeroTransitionManager::(\w+)\(", t)
        if m:
            return m.group(1)
    return ""


def scan_strings(fn):
    im = img()
    md = xref._disasm()
    out = []
    for b, e in chunks(fn):
        for ins in md.disasm(im.bytes(b, e - b), BASE + b):
            for op in ins.operands:
                if op.type == x86.X86_OP_MEM and op.mem.base == x86.X86_REG_RIP:
                    t = ins.address + ins.size + op.mem.disp - BASE
                    if t in strs():
                        out.append(strs()[t])
    return out


def htm_rows():
    rows = {}
    with open(HTM_TSV) as fh:
        next(fh)
        for line in fh:
            off, slot, fn, name, size, targets = line.rstrip("\n").split("\t")
            rows[int(off, 16)] = dict(slot=int(slot), fn=int(fn, 16), name=name, size=int(size),
                                      targets=targets)
    return rows


def cmd_htm():
    im = img()
    with open(HTM_TSV, "w") as fh:
        fh.write("offset\tslot\tfn\tname\tsize\ttarget_classinfos\n")
        for s in range(HTM_SLOTS):
            fn = im.u64(HTM_VT + 8 * s) - BASE
            names, texts = [], []
            ci_refs, texts, _, _, _ = scan(fn)
            nm = ""
            for t in texts:
                m = re.search(r"HeroTransitionManager::(\w+)\(", t)
                if m:
                    nm = m.group(1)
                    break
            tg = ",".join(n for n in dict.fromkeys(ci_refs) if n.startswith("HeroState"))
            fh.write(f"{8 * s:x}\t{s}\t{fn:x}\t{nm}\t{fsize(fn)}\t{tg}\n")
    print("wrote", HTM_TSV)


def closure(roots, stop=()):
    """Functions reachable by direct calls from roots. Functions with >= LIB_FANIN callers are not
    entered (shared engine code) and are reported separately. Returns (own, lib) as sets."""
    own, lib = set(), set()
    todo = list(roots)
    stop = set(stop)
    while todo:
        f = todo.pop()
        fo = img().func_of(f)
        if not fo:
            continue
        f = fo[0]
        if f in own or f in lib or f in stop:
            continue
        if f not in roots and fanin().get(f, 0) >= LIB_FANIN:
            lib.add(f)
            continue
        own.add(f)
        todo += all_callees(f)
    return own, lib


def size_line(roots, stop=()):
    own, lib = closure(roots, stop)
    return (f"closure: {len(own)} functions, {sum(fsize(f) for f in own)} bytes own code; "
            f"{len(lib)} shared engine functions (>= {LIB_FANIN} callers) not counted")


def classinfo_fields(ci_name):
    """Registration stores of a ClassInfo: {offset: value}."""
    for f in classinfo.registration(ci_name):
        stores = classinfo.parse(f)
        ci = classinfo.classinfo_of(ci_name, f, stores)
        if ci is None:
            continue
        return ci, {d - ci: v for d, v in stores}
    return None, {}


PHASES = {0x00: "phaseA", 0x10: "phase10", 0x18: "phaseB", 0x20: "phase20", 0x28: "phase28"}
VF_NAMES = {11: "OnEnter", 12: "CheckTransitions", 13: "OnExit"}


def describe_fn(tag, fn, out):
    ci_refs, texts, htm, req, _ = scan(fn)
    out.append(f"  {tag}: 0x{fn:x} size {fsize(fn)}  [{label(fn)}]")
    c = [n for n in dict.fromkeys(ci_refs)]
    if c:
        out.append(f"      ClassInfo: {', '.join(c)}")
    t = [x for x in dict.fromkeys(texts) if len(x) < 160]
    if t:
        out.append(f"      strings: {'; '.join(repr(x) for x in t[:12])}")
    if htm:
        rows = htm_rows()
        seen = []
        for a, d, tgt in htm:
            r = rows[d]
            seen.append(f"+0x{d:x} 0x{tgt:x} {r['name'] or '->' + (r['targets'] or '?')}")
        out.append(f"      HTM calls: {', '.join(dict.fromkeys(seen))}")
    if req:
        out.append(f"      RequestTransition: {', '.join(dict.fromkeys(str(c) for _, c in req))}")


def parent_vt(r):
    for b in r["bases"][1:]:
        nm = b.split("@")[0].split("::")[-1]
        if nm in rt():
            return rt()[nm]
    return None


def cmd_state(names):
    im = img()
    for base in names:
        for name in (base, base + "Local", base + "Remote"):
            ci, fields = classinfo_fields(name)
            if ci is None:
                continue
            out = [f"== {name}  ClassInfo 0x{ci:x}"]
            size = fields.get(0x78)
            par = fields.get(0x80)
            pname = cis().get(par - 0x0, "?") if isinstance(par, int) else "?"
            out.append(f"  instance size {hex(size[1]) if isinstance(size, tuple) else '?'}, parent "
                       f"{pname if isinstance(par, int) else '?'}")
            roots = []
            for off, ph in PHASES.items():
                v = fields.get(off)
                if isinstance(v, int):
                    inst = all_callees(v)
                    inst = [t for t in dict.fromkeys(inst) if fanin().get(t, 0) < LIB_FANIN]
                    out.append(f"  {ph} batch 0x{v:x} -> {', '.join(label(t) for t in inst) or '(inline)'}")
                    for t in inst:
                        describe_fn(f"{ph} instance", t, out)
                        roots.append(t)
            r = rt().get(name)
            if r:
                pr = parent_vt(r)
                pslots = rtti.vtable(pr["vt"], pr["nslots"]) if pr else []
                slots = rtti.vtable(r["vt"], r["nslots"])
                out.append(f"  vtable 0x{r['vt']:x} ({r['nslots']} slots), parent "
                           f"{pr['dem'] if pr else '-'}; overridden slots:")
                for s, fn in enumerate(slots):
                    if s < len(pslots) and pslots[s] == fn:
                        continue
                    if s in (0, 1, 2, 5, 9, 10):
                        continue  # dtor, class info getters, size
                    describe_fn(f"vf{s} {VF_NAMES.get(s, '')}".rstrip(), fn, out)
                    roots.append(fn)
            out.append("  " + size_line(roots))
            print("\n".join(out))
        print()


def state_roots(name):
    """Phase-batch instance functions and overridden vtable slots of one state class."""
    _, fields = classinfo_fields(name)
    roots = []
    for off in PHASES:
        v = fields.get(off)
        if isinstance(v, int):
            roots += [t for t in dict.fromkeys(all_callees(v)) if fanin().get(t, 0) < LIB_FANIN]
    r = rt().get(name)
    if r:
        pr = parent_vt(r)
        pslots = rtti.vtable(pr["vt"], pr["nslots"]) if pr else []
        for s, fn in enumerate(rtti.vtable(r["vt"], r["nslots"])):
            if (s < len(pslots) and pslots[s] == fn) or s in (0, 1, 2, 5, 9, 10):
                continue
            roots.append(fn)
    return roots


def ability_roots(items):
    roots = []
    for it in items:
        if it.startswith("HeroState"):
            roots += state_roots(it) + state_roots(it + "Local")
        else:
            roots.append(int(it, 16))
    return roots


def cmd_ability(argv):
    """ability <item>... [-x <item>...]: union closure of state classes (processor + Local) and RVAs,
    not entering code reachable from the -x items."""
    inc, exc = (argv[:argv.index("-x")], argv[argv.index("-x") + 1:]) if "-x" in argv else (argv, [])
    stop, _ = closure(ability_roots(exc)) if exc else (set(), set())
    print(size_line(ability_roots(inc), stop))


def cmd_into(name):
    ci, _ = classinfo_fields(name)
    print(f"{name} ClassInfo 0x{ci:x}")
    rows = htm_rows()
    for off, r in sorted(rows.items()):
        if name in r["targets"].split(","):
            print(f"  HTM +0x{off:x} slot {r['slot']} 0x{r['fn']:x} {r['name']}")
    fns = set()
    for p, _, _ in xref.code_refs(ci):
        f = img().func_of(p)
        if f:
            fns.add(f[0])
    print("  all referencing functions: " + ", ".join(label(f) for f in sorted(fns)))


def cmd_scopes(pattern):
    """Functions referencing strings that match pattern (profiler scopes name their function)."""
    pat = re.compile(pattern)
    for srva, text in sorted(strs().items(), key=lambda kv: kv[1]):
        if not pat.search(text) or len(text) > 200:
            continue
        fns = set()
        for p, _, _ in xref.code_refs(srva):
            f = img().func_of(p)
            fns.add(f[0] if f else p)
        if fns:
            print(f"{text}\t" + ", ".join(f"0x{f:x}/{fsize(f)}" for f in sorted(fns)))


def cmd_tree(fn, depth=0, seen=None, maxdepth=4):
    """Direct-call tree of own code (shared engine functions shown once, not expanded)."""
    seen = set() if seen is None else seen
    lib = fanin().get(fn, 0) >= LIB_FANIN and depth > 0
    mark = " (shared)" if lib else (" (seen)" if fn in seen else "")
    texts = [t for t in scan_strings(fn) if "::" in t and len(t) < 160][:2] if not lib else []
    print(f"{'  ' * depth}{label(fn)} {fsize(fn)}B{mark}" + (f"  {texts}" if texts else ""))
    if lib or fn in seen or depth >= maxdepth:
        return
    seen.add(fn)
    for t in dict.fromkeys(all_callees(fn)):
        cmd_tree(t, depth + 1, seen, maxdepth)


def cmd_slotcallers(off):
    """Functions that call HeroTransitionManager slot `off` (byte pattern FF 9x disp32, confirmed by scan())."""
    im = img()
    va, size = im.section(".text")
    buf = np.frombuffer(im.bytes(va, size), dtype=np.uint8)
    d = off.to_bytes(4, "little")
    hits = set()
    for modrm in range(0x90, 0x98):
        if modrm == 0x94:
            continue
        pat = bytes([0xFF, modrm]) + d
        i = buf.tobytes().find(pat)
        while i >= 0:
            f = im.func_of(va + i)
            if f:
                hits.add(f[0])
            i = buf.tobytes().find(pat, i + 1)
    for f in sorted(hits):
        _, _, htm, _, _ = scan(f)
        if any(dd == off for _, dd, _ in htm):
            print(f"  {label(f)}")


def main(argv):
    if argv[0] == "ability":
        cmd_ability(argv[1:])
    elif argv[0] == "slotcallers":
        for a in argv[1:]:
            off = int(a, 16)
            r = htm_rows()[off]
            print(f"HTM +0x{off:x} slot {r['slot']} 0x{r['fn']:x} {r['name'] or r['targets']}")
            cmd_slotcallers(off)
    elif argv[0] == "tree":
        for a in argv[1:]:
            cmd_tree(int(a, 16))
    elif argv[0] == "scopes":
        cmd_scopes(argv[1])
    elif argv[0] == "htm":
        cmd_htm()
    elif argv[0] == "state":
        cmd_state(argv[1:])
    elif argv[0] == "size":
        print(size_line([int(a, 16) for a in argv[1:]]))
    elif argv[0] == "into":
        for n in argv[1:]:
            cmd_into(n)


if __name__ == "__main__":
    main(sys.argv[1:])
