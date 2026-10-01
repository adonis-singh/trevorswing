#!/usr/bin/env python3
"""Rewrite x86 intrinsic code to engine/include/tse/simd.h, in place: tools/simd_rename.py FILE...

_mm_X(args, imm) becomes simd::X<imm>(args) for the ops simd.h takes an immediate for, other _mm_X becomes simd::X,
__m128 / __m128d / __m128i become simd::f32x4 / f64x2 / i32x4, __m64 becomes uint64_t, the _MM_FROUND_* constants
become simd::kRound*, and the first <*mmintrin.h> include becomes "tse/simd.h" (the others are removed).
Intrinsics simd.h does not have are listed and left as they are. Inline asm is not touched.
"""
import re
import sys
from pathlib import Path

HEADER = Path(__file__).resolve().parent.parent / "engine/include/tse/simd.h"


def simd_ops():
    """(names, names taking an immediate) from simd.h's native section."""
    native = HEADER.read_text().split("namespace native {", 1)[1]
    names, imm = set(), set()
    for kind, name in re.findall(r"^TSE_SIMD_(\w+)\(\w+, (\w+)", native, re.M):
        names.add(name)
        if kind.startswith("I"):
            imm.add(name)
    for c in re.findall(r"^TSE_SIMD_CMP\((\w+)\)", native, re.M):
        names |= {f"cmp{c}_ps", f"cmp{c}_ss"}
    names |= set(re.findall(r"^TSE_SIMD_INLINE \w+ (\w+)\(", native, re.M))
    return names, imm


ALIASES = {"cvtt_ss2si": "cvttss_si32", "cvt_ss2si": "cvtss_si32"}
TYPES = {"__m128i": "simd::i32x4", "__m128d": "simd::f64x2", "__m128": "simd::f32x4", "__m64": "uint64_t"}
ROUND = {"FLOOR": "kRoundFloor", "TO_NEG_INF": "kRoundFloor", "CEIL": "kRoundCeil", "TO_POS_INF": "kRoundCeil",
         "TRUNC": "kRoundTrunc", "TO_ZERO": "kRoundTrunc", "NINT": "kRoundNearest", "TO_NEAREST_INT": "kRoundNearest",
         "CUR_DIRECTION": "kRoundCurrent", "RINT": "kRoundCurrent"}


def split_args(s, start):
    """Arguments of the call whose '(' is at s[start]; returns (args, index after ')')."""
    depth, args, cur = 0, [], start + 1
    for k in range(start, len(s)):
        ch = s[k]
        if ch in "([{":
            depth += 1
        elif ch in ")]}":
            depth -= 1
            if depth == 0:
                args.append(s[cur:k])
                return args, k + 1
        elif ch == "," and depth == 1:
            args.append(s[cur:k])
            cur = k + 1
    raise SystemExit("unbalanced parentheses")


def convert(src, names, imm, unknown):
    out, k = [], 0
    call = re.compile(r"\b_mm_(\w+)\s*\(")
    while True:
        m = call.search(src, k)
        if not m:
            out.append(src[k:])
            break
        out.append(src[k:m.start()])
        name = ALIASES.get(m.group(1), m.group(1))
        if name not in names:
            unknown.add("_mm_" + m.group(1))
            out.append(m.group(0))
            k = m.end()
            continue
        open_paren = m.end() - 1
        args, end = split_args(src, open_paren)
        args = [convert(a, names, imm, unknown) for a in args]
        if name in imm:
            value = args.pop().strip()
            if not re.fullmatch(r"[\w:]+", value):
                value = f"({value})"
            out.append(f"simd::{name}<{value}>({','.join(args).strip()})")
        else:
            out.append(f"simd::{name}({','.join(args) if args != [''] else ''})")
        k = end
    return "".join(out)


def rewrite(text, names, imm, unknown):
    text = convert(text, names, imm, unknown)
    for t, r in TYPES.items():
        text = re.sub(rf"\b{t}\b", r, text)
    text = re.sub(r"\b_MM_FROUND_(\w+)\b", lambda m: "simd::" + ROUND[m.group(1)], text)
    lines = text.split("\n")
    intrin = [k for k, line in enumerate(lines) if re.fullmatch(r"\s*#\s*include\s*<\w*mmintrin\.h>\s*", line)]
    if not intrin:
        return text
    lines = [line for k, line in enumerate(lines) if k not in intrin]
    # with the file's quoted includes, else after its last system include
    quoted = [k for k, line in enumerate(lines) if re.match(r'\s*#\s*include\s*"', line)]
    system = [k for k, line in enumerate(lines) if re.match(r"\s*#\s*include\s*<", line)]
    at = quoted[0] if quoted else system[-1] + 1 if system else intrin[0]
    lines.insert(at, '#include "tse/simd.h"')
    if not quoted and system:
        lines.insert(at, "")
    return "\n".join(lines)


def main():
    names, imm = simd_ops()
    for path in map(Path, sys.argv[1:]):
        unknown = set()
        text = path.read_text()
        new = rewrite(text, names, imm, unknown)
        if new != text:
            path.write_text(new)
            print(f"{path}: converted")
        for u in sorted(unknown):
            print(f"{path}: {u} is not in tse/simd.h, left unchanged")


if __name__ == "__main__":
    main()
