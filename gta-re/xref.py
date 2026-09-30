"""String index, RIP-relative / absolute xref scanner and direct call graph for GTA5_Enhanced.exe (runtime dump).

Usage:
  python3 gta-re/xref.py build                      # build data/gta-re/{strings.tsv,riprel.npz,calls.npz,absptr.npz}
  python3 gta-re/xref.py str <regex>                # strings matching regex (rva, section, text)
  python3 gta-re/xref.py refs <rva|regex> [...]     # code refs (RIP-relative) + data refs (abs ptr) to rva or
                                                # to every string matching regex, with containing function
  python3 gta-re/xref.py callers <func_rva>         # direct call/jmp sites targeting a function
  python3 gta-re/xref.py callees <func_rva>         # direct call targets inside a function
  python3 gta-re/xref.py func <rva>                 # containing .pdata function

RIP-relative candidates: every .text offset i with (byte[i-1] & 0xC7) == 0x05 (ModRM mod=00 rm=101);
computed target = i + 4 + disp32. Instructions with an immediate after the displacement have a real target
of computed + imm_size, so queries search computed in [T-4, T] and confirm with capstone.
"""
import os
import re
import sys

import numpy as np

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from gta5 import BASE, DATA, img  # noqa: E402

STR_TSV = os.path.join(DATA, "strings.tsv")
RIP_NPZ = os.path.join(DATA, "riprel.npz")
CALL_NPZ = os.path.join(DATA, "calls.npz")
ABS_NPZ = os.path.join(DATA, "absptr.npz")


def _i32_all(b):
    """int32 read at every byte offset of b (len(b)-3 values)."""
    n = len(b) - 3
    out = np.empty(n, dtype=np.int64)
    for k in range(4):
        m = (len(b) - k) // 4
        v = np.frombuffer(b[k:k + 4 * m], dtype="<i4")
        out[k::4][:len(v)] = v[: len(out[k::4])]
    return out


def build():
    im = img()
    # strings
    with open(STR_TSV, "w") as f:
        for sec in (".rdata", ".data"):
            va, vs = im.section(sec)
            blob = im.bytes(va, vs)
            for m in re.finditer(rb"[\x20-\x7e\t]{4,}\x00", blob):
                s = m.group()[:-1].decode()
                f.write(f"{va + m.start():x}\t{sec}\t{s}\n")
            # UTF-16LE strings
            for m in re.finditer(rb"(?:[\x20-\x7e]\x00){4,}\x00\x00", blob):
                if m.start() % 2:
                    continue
                s = m.group()[:-2].decode("utf-16le")
                f.write(f"{va + m.start():x}\t{sec}:w\t{s}\n")
    print("strings done")

    starts = np.asarray(im.pdata[:, 0], dtype=np.int64)
    rp, rt, cs, ctg, ck = [], [], [], [], []
    for tva, tvs in im.all_sections(".text"):
        tb = im.bytes(tva, tvs)
        t8 = np.frombuffer(tb, dtype=np.uint8)
        d = _i32_all(tb)  # d[i] = int32 at text offset i
        # RIP-relative
        cand = np.nonzero((t8[:len(d) - 1] & 0xC7) == 0x05)[0] + 1
        tgt = tva + cand + 4 + d[cand]
        keep = (tgt >= 0) & (tgt < len(im.mem))
        rp.append(cand[keep] + tva)
        rt.append(tgt[keep])
        # direct calls/jmps (E8/E9 rel32) to .pdata function starts
        op = np.nonzero((t8[:len(d) - 1] == 0xE8) | (t8[:len(d) - 1] == 0xE9))[0]
        ct = tva + op + 5 + d[op + 1]
        ok = np.isin(ct, starts)
        cs.append((op[ok] + tva).astype(np.int64))
        ctg.append(ct[ok].astype(np.int64))
        ck.append(t8[op[ok]])
    cand, tgt = np.concatenate(rp), np.concatenate(rt)
    order = np.argsort(tgt, kind="stable")
    np.savez(RIP_NPZ, pos=cand[order].astype(np.int64), tgt=tgt[order].astype(np.int64))
    print("riprel", len(cand))
    src = np.concatenate(cs)
    np.savez(CALL_NPZ, src=src, tgt=np.concatenate(ctg), kind=np.concatenate(ck))
    print("calls", len(src))

    # absolute 8-aligned pointers in data sections (vtables, tables of strings, etc.)
    ps, pt = [], []
    for sec in (".rdata", ".data"):
        va, vs = im.section(sec)
        q = np.frombuffer(im.bytes(va, vs - vs % 8), dtype="<u8").astype(np.int64)
        r = q - BASE
        k = np.nonzero((r >= 0) & (r < len(im.mem)))[0]
        ps.append(va + 8 * k)
        pt.append(r[k])
    ps, pt = np.concatenate(ps), np.concatenate(pt)
    order = np.argsort(pt, kind="stable")
    np.savez(ABS_NPZ, pos=ps[order], tgt=pt[order])
    print("absptr", len(ps))


_cache = {}


def _load(path):
    if path not in _cache:
        _cache[path] = dict(np.load(path))
    return _cache[path]


def strings(pattern):
    pat = re.compile(pattern)
    out = []
    with open(STR_TSV) as f:
        for line in f:
            rva, sec, s = line.rstrip("\n").split("\t", 2)
            if pat.search(s):
                out.append((int(rva, 16), sec, s))
    return out


_md = None


def _disasm():
    global _md
    if _md is None:
        import capstone
        _md = capstone.Cs(capstone.CS_ARCH_X86, capstone.CS_MODE_64)
        _md.detail = True
    return _md


def decode_at(rva):
    im = img()
    return next(_disasm().disasm(im.bytes(rva, 16), BASE + rva), None)


def sweep_start(rva):
    """Instruction-boundary start for a linear sweep covering rva: the .pdata range begin, or for
    code outside .pdata (leaf functions) the end of the preceding range."""
    im = img()
    i = int(np.searchsorted(im._pbegin, rva, side="right")) - 1
    if rva < im.pdata[i, 1]:
        return int(im.pdata[i, 0])
    return int(im.pdata[i, 1])


def insn_containing(rva):
    im = img()
    start = sweep_start(rva)
    code = im.bytes(start, rva - start + 16)
    for ins in _disasm().disasm(code, BASE + start):
        if ins.address + ins.size > BASE + rva:
            return ins if ins.address <= BASE + rva else None
    return None


def confirm_rip(disp_pos, target):
    """The instruction whose RIP-relative displacement is at disp_pos and resolves to target."""
    import capstone.x86 as x86
    ins = insn_containing(disp_pos)
    if ins is None or ins.address + ins.disp_offset != BASE + disp_pos:
        return None
    for op in ins.operands:
        if op.type == x86.X86_OP_MEM and op.mem.base == x86.X86_REG_RIP and \
                ins.address + ins.size + op.mem.disp == BASE + target:
            return ins
    return None


def code_refs(target, span=1, confirm=True):
    """RIP-relative references to [target, target+span)."""
    r = _load(RIP_NPZ)
    lo = np.searchsorted(r["tgt"], target - 4)
    hi = np.searchsorted(r["tgt"], target + span)
    out = []
    for p, t in zip(r["pos"][lo:hi], r["tgt"][lo:hi]):
        p, t = int(p), int(t)
        if confirm:
            for real in range(max(t, target), min(t + 5, target + span)):
                ins = confirm_rip(p, real)
                if ins is not None:
                    out.append((ins.address - BASE, real, f"{ins.mnemonic} {ins.op_str}"))
                    break
        elif target <= t < target + span:
            out.append((p, t, ""))
    return out


def data_refs(target, span=1):
    a = _load(ABS_NPZ)
    lo = np.searchsorted(a["tgt"], target)
    hi = np.searchsorted(a["tgt"], target + span)
    return [(int(p), int(t)) for p, t in zip(a["pos"][lo:hi], a["tgt"][lo:hi])]


def callers(func):
    c = _load(CALL_NPZ)
    idx = np.nonzero(c["tgt"] == func)[0]
    return [(int(c["src"][i]), "call" if c["kind"][i] == 0xE8 else "jmp") for i in idx]


def callees(func):
    im = img()
    b, e = im.func_of(func, root=False)
    c = _load(CALL_NPZ)
    idx = np.nonzero((c["src"] >= b) & (c["src"] < e))[0]
    return [(int(c["src"][i]), int(c["tgt"][i]), "call" if c["kind"][i] == 0xE8 else "jmp") for i in idx]


def funcname(rva):
    im = img()
    f = im.func_of(rva)
    return f"fn_{f[0]:x}" if f else "?"


def main():
    cmd = sys.argv[1]
    im = img()
    if cmd == "build":
        build()
    elif cmd == "str":
        for rva, sec, s in strings(sys.argv[2]):
            print(f"{rva:x}\t{sec}\t{s}")
    elif cmd == "refs":
        for arg in sys.argv[2:]:
            if re.fullmatch(r"(0x)?[0-9a-fA-F]+", arg):
                targets = [(int(arg, 16), "")]
            else:
                targets = [(rva, s) for rva, _, s in strings(arg)]
            for t, s in targets:
                print(f"== 0x{t:x} {s!r}")
                for p, real, text in code_refs(t):
                    print(f"  code 0x{p:x} in {funcname(p)}: {text}")
                for p, _ in data_refs(t):
                    print(f"  data 0x{p:x} ({im.section_of(p)})")
    elif cmd == "callers":
        f = int(sys.argv[2], 16)
        for s, k in callers(f):
            print(f"  {k} at 0x{s:x} in {funcname(s)}")
    elif cmd == "callees":
        f = int(sys.argv[2], 16)
        for s, t, k in callees(f):
            print(f"  0x{s:x} {k} 0x{t:x}")
    elif cmd == "func":
        r = int(sys.argv[2], 16)
        print(im.func_of(r, root=False), im.func_of(r))


if __name__ == "__main__":
    main()
