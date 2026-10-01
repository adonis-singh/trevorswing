#!/usr/bin/env python3
"""Breadth-first search, in the running game (ctl peek), for pointer paths from a root expression to any of the
given values.

  ptrpath.py <root expr> <depth> <chunk bytes> <value hex> [...]

Prints each path as a spec expression, e.g. `[[[[img+0x434a958]+8]+0x50]+0x40]+0x1a8 -> value`.
"""
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import ctl  # noqa: E402


def peek(expr, size):
    try:
        r = ctl.send("peek", expr, str(size), timeout=10)
    except RuntimeError:
        return None
    _, addr, hexs = r.split()
    return int(addr, 16), bytes.fromhex(hexs)


def main():
    root, depth, chunk = sys.argv[1], int(sys.argv[2]), int(sys.argv[3], 0)
    want = {int(v, 16) for v in sys.argv[4:]}
    seen = set()
    level = [root]
    for d in range(depth):
        nxt = []
        for e in level:
            r = peek(e, chunk)
            if not r:
                continue
            a, b = r
            if a in seen:
                continue
            seen.add(a)
            for off in range(0, len(b) - 7, 8):
                v = struct.unpack_from("<Q", b, off)[0]
                if v in want:
                    print(f"{e}+{off:#x} -> {v:#x}", flush=True)
                if 0x10000 <= v < 0x7fffffffffff and v % 8 == 0:
                    nxt.append(f"[{e}+{off:#x}]")
        print(f"depth {d + 1}: {len(level)} peeked, {len(nxt)} pointers", file=sys.stderr, flush=True)
        level = nxt


main()
