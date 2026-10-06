#!/usr/bin/env python3
"""Rewrites the LOCK-prefixed read-modify-writes (and XCHG with memory) of committed lift.py translations into the
atomic forms engine/tools/lift.py now emits (tse/simd.h lockedAdd / lockedCmpxchg / lockedXchg / lockedUpdate),
in place, instruction block by instruction block (the block after each '// <rva>: <instruction>' comment).

  python3 engine/tools/lift_lockfix.py <file.inc> [...]   rewrites the files; prints the counts per instruction
Used for translations whose command no longer regenerates with the current lift.py (lift_regen.py fails or drifts).
"""
import re
import sys
from collections import Counter

SIZE = {"uint8_t": 1, "uint16_t": 2, "uint32_t": 4, "uint64_t": 8}
RD = r"static_cast<uint64_t>\(rd<(uint\d+_t)>\((.+?)\)\)"


def ptr(addr, ty):
    return f"reinterpret_cast<void*>(P({addr}, {SIZE[ty]}))"


def fix(mn, block):
    """block: the instruction's translated lines (one or more); returns the atomic form, or None when unchanged."""
    text = "\n".join(block)
    if "liftUnreached(" in text or "simd::locked" in text or "simd::cmpxchg16b<true>" in text:
        return None   # not translated, or already atomic
    if mn == "xadd":
        m = re.match(r"(\s*)\{ uint64_t a = " + RD + r", b = (.+?), r = \(a \+ b\) & (\S+); (.*)$", block[0])
        ind, ty, addr, b, mask, flags = m.groups()
        assert block[2].strip() == f"wr<{ty}>({addr}, static_cast<{ty}>(r));", block[2]
        first = (f"{ind}{{ uint64_t b = {b}, a = simd::lockedAdd<{ty}>({ptr(addr, ty)}, static_cast<{ty}>(b)), "
                 f"r = (a + b) & {mask}; {flags}")
        return [first, block[1]] + block[3:]
    if mn == "cmpxchg":
        m = re.match(r"(\s*)\{ uint64_t a = (\(g\[0\] & \S+\)), b = " + RD + r", r = (.*)$", block[0])
        ind, acc, ty, addr, rest = m.groups()
        w = re.match(r"(\s*)if \(zf\) \{ wr<" + ty + r">\((.+?), static_cast<" + ty + r">\((.+)\)\); \} else \{ (.+) \}$", block[2])
        wind, waddr, src, accw = w.groups()
        assert waddr == addr, (waddr, addr)
        first = (f"{ind}{{ uint64_t a = {acc}, b = simd::lockedCmpxchg<{ty}>({ptr(addr, ty)}, static_cast<{ty}>(a), "
                 f"static_cast<{ty}>({src})), r = {rest}")
        return [first, block[1], f"{wind}if (!zf) {{ {accw} }}"] + block[3:]
    if mn == "xchg":
        m = re.match(r"(\s*)\{ uint64_t a = (.+?), b = (.+?); (.+?;) (.+?;) \}$", block[0])
        ind, ra, rb, wd, ws = m.groups()
        md = re.fullmatch(RD, ra)
        if md:   # memory destination: a = mem, b = reg; write mem = b, reg = a
            ty, addr = md.groups()
            assert wd == f"wr<{ty}>({addr}, static_cast<{ty}>(b));", wd
            return [f"{ind}{{ uint64_t a = simd::lockedXchg<{ty}>({ptr(addr, ty)}, static_cast<{ty}>({rb})); {ws} }}"]
        ms = re.fullmatch(RD, rb)
        ty, addr = ms.groups()   # memory source: a = reg, b = mem; reg = b, mem = a
        assert ws == f"wr<{ty}>({addr}, static_cast<{ty}>(a));", ws
        return [f"{ind}{{ uint64_t b = simd::lockedXchg<{ty}>({ptr(addr, ty)}, static_cast<{ty}>({ra})); {wd} }}"]
    if mn in ("add", "sub", "and", "or", "xor"):
        op = {"add": "+", "sub": "-", "and": "&", "or": "|", "xor": "^"}[mn]
        m = re.match(r"(\s*)\{ uint64_t a = " + RD + r", b = (.+?), r = \(a " + re.escape(op) + r" b\) & (\S+); (.*)$", block[0])
        ind, ty, addr, b, mask, flags = m.groups()
        assert block[2].strip() == f"wr<{ty}>({addr}, static_cast<{ty}>(r));", block[2]
        upd = f"simd::lockedUpdate<{ty}>({ptr(addr, ty)}, [b](uint64_t a) {{ return static_cast<{ty}>(a {op} b); }})"
        return [f"{ind}{{ uint64_t b = {b}, a = {upd}, r = (a {op} b) & {mask}; {flags}", block[1]] + block[3:]
    if mn in ("inc", "dec"):
        m = re.match(r"(\s*)\{ uint64_t a = " + RD + r", r = \(a ([+-]) 1\) & (\S+);(.*)$", block[0])
        ind, ty, addr, sign, mask, rest = m.groups()
        write = [k for k, line in enumerate(block) if line.strip() == f"wr<{ty}>({addr}, static_cast<{ty}>(r));"]
        assert len(write) == 1, block
        delta = "1" if sign == "+" else mask
        first = f"{ind}{{ uint64_t a = simd::lockedAdd<{ty}>({ptr(addr, ty)}, static_cast<{ty}>({delta})), r = (a {sign} 1) & {mask};{rest}"
        return [first] + [line for k, line in enumerate(block[1:], 1) if k != write[0]]
    if mn == "cmpxchg16b":
        return None   # already through simd::cmpxchg16b<true>
    raise SystemExit(f"no rewrite for lock {mn}")


INSN = re.compile(r"^\s*// [0-9a-f]+: (lock ([a-z0-9]+)|xchg) (.*)$")


def rewrite(lines):
    out, counts, i = [], Counter(), 0
    while i < len(lines):
        line = lines[i]
        out.append(line)
        i += 1
        m = INSN.match(line)
        if not m:
            continue
        mn = m.group(2) or "xchg"
        if mn == "xchg" and "ptr" not in m.group(3):
            continue
        # the instruction's block: up to the next instruction comment or label
        j = i
        while j < len(lines) and not INSN.match(lines[j]) and not re.match(r"^\s*// [0-9a-f]+: ", lines[j]) \
                and not re.match(r"^L[0-9a-f]+:", lines[j]) and not lines[j].startswith("}"):
            j += 1
        new = fix(mn, lines[i:j])
        if new is None:
            continue
        out.extend(new)
        counts[mn] += 1
        i = j
    return out, counts


if __name__ == "__main__":
    for f in sys.argv[1:]:
        text = open(f).read()
        lines, counts = rewrite(text.split("\n"))
        open(f, "w").write("\n".join(lines))
        print(f, dict(counts))
