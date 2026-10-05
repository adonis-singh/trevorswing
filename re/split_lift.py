#!/usr/bin/env python3
"""Splits one engine/tools/lift.py translation (.inc) into translation units that compile separately.

  python3 re/split_lift.py <tree.inc> <out dir> <parts>

The tree's functions lose `static` (they are shared across the units inside the tree's namespace):
  <out>/decls.inc       the namespace's declarations (functions, liftDispatch)
  <out>/part<k>.inc     function bodies, about equal bytes per part
  <out>/main.inc        liftDispatch and the entries
Each .inc is included inside the same namespace as the original (after engine/src/core/lifted/runtime.h); every
unit includes decls.inc first.
"""
import os
import re
import sys


def dispatch_table(lines):
    """liftDispatch's switch over every translated function becomes a sorted table searched by binary search (a
    switch of that many cases is beyond what the compiler handles in reasonable time); other cases stay a switch."""
    out, functions, i = [], [], 0
    while i < len(lines):
        line = lines[i]
        if line.startswith("void liftDispatch(Cpu& c, uint64_t site, uint64_t target) {"):
            body, j = [], i + 1
            while lines[j] != "}":
                body.append(lines[j])
                j += 1
            cases = []
            for b in body:
                m = re.match(r"    case (0x[0-9a-f]+): (f[0-9a-f]+)\(c\); return;$", b)
                if m:
                    functions.append((int(m.group(1), 16), m.group(2)))
                else:
                    cases.append(b)
            functions.sort()
            out.append("struct LiftFunction { uint32_t rva; void (*fn)(Cpu&); };")
            out.append(f"static const LiftFunction kLiftFunctions[{len(functions)}] = {{")
            out.extend(f"    {{{rva:#x}, {fn}}}," for rva, fn in functions)
            out.append("};")
            out.append(line)
            out.append("    {")
            out.append(f"        size_t lo = 0, hi = {len(functions)};")
            out.append("        while (lo < hi) { const size_t mid = (lo + hi) / 2; if (kLiftFunctions[mid].rva < target) lo = mid + 1; else hi = mid; }")
            out.append(f"        if (lo < {len(functions)} && kLiftFunctions[lo].rva == target) {{ kLiftFunctions[lo].fn(c); return; }}")
            out.append("    }")
            out.extend(cases)
            out.append("}")
            i = j + 1
            continue
        out.append(line)
        i += 1
    return out


def main():
    src, out, parts = sys.argv[1], sys.argv[2], int(sys.argv[3])
    lines = open(src).read().split("\n")
    head, decls, bodies, tail = [], [], [], []
    i = 0
    while not lines[i].startswith("namespace "):
        head.append(lines[i])
        i += 1
    namespace = lines[i]
    i += 1
    if lines[i] != "using Cpu = LiftCpu;":
        raise SystemExit("unexpected translation header")
    i += 1
    prelude = []  # constants and extern declarations before the forward declarations
    while not re.match(r"static void \w+\(Cpu& c\);$", lines[i]):
        prelude.append(lines[i])
        i += 1
    while re.match(r"static void \w+\(Cpu& c(, uint64_t site, uint64_t target)?\);$", lines[i]):
        decls.append(lines[i][len("static "):])
        i += 1
    # bodies: 'static void fX(Cpu& c) {' .. '}' at column 0; liftDispatch and the entries follow
    while i < len(lines):
        line = lines[i]
        m = re.match(r"static void (f[0-9a-f]+)\(Cpu& c\) \{$", line)
        if not m:
            break
        j = i + 1
        while lines[j] != "}":
            j += 1
        bodies.append("\n".join([line[len("static "):]] + lines[i + 1:j + 1]))
        i = j + 1
    tail = lines[i:]
    if not tail or not tail[0].startswith("static void liftDispatch("):
        raise SystemExit(f"unexpected text after the bodies: {tail[:1]}")
    tail[0] = tail[0][len("static "):]
    os.makedirs(out, exist_ok=True)
    stamp = "\n".join(head)
    with open(os.path.join(out, "decls.inc"), "w") as f:
        f.write(stamp + f"\n// declarations ({len(decls)} functions)\nusing Cpu = LiftCpu;\n" + "\n".join(prelude + decls) + "\n")
    total = sum(len(b) for b in bodies)
    per = total / parts
    k, size, chunk = 0, 0, []

    def flush(k, chunk):
        with open(os.path.join(out, f"part{k}.inc"), "w") as f:
            f.write(stamp + f"\n// part {k}: {len(chunk)} functions\n" + "\n".join(chunk) + "\n")

    for b in bodies:
        chunk.append(b)
        size += len(b)
        if size >= per * (k + 1) and k < parts - 1:
            flush(k, chunk)
            k, chunk = k + 1, []
    flush(k, chunk)
    for r in range(k + 1, parts):
        flush(r, [])
    # the closing '}  // namespace' line is dropped: the including unit owns the namespace
    if tail[-1] == "":
        tail = tail[:-1]
    if not tail[-1].startswith("}  // namespace"):
        raise SystemExit("unexpected end of translation")
    with open(os.path.join(out, "main.inc"), "w") as f:
        f.write(stamp + "\n" + "\n".join(dispatch_table(tail[:-1])) + "\n")
    print(f"{len(bodies)} functions, {parts} parts, namespace '{namespace}'")


if __name__ == "__main__":
    main()
