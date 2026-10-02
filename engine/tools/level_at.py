#!/usr/bin/env python3
"""The physics level objects of a GTA memory dump whose world box contains a point (0.5 m margin): level index,
instance, bound and its type, the archetype's type/include flags, the static bounds store slot holding the bound (or
the composite root it is a child of) with its .ybn name from collision.tsc, and the box. For locating what a GTA
probe hit that the engine does not have (gta_ew_session.py --dumps).

  python3 engine/tools/level_at.py <memory.bin> <collision.tsc> x y z
"""
import struct
import sys
from pathlib import Path

import numpy as np

sys.path.insert(0, str(Path(__file__).resolve().parent))
from gta_memory import GtaMemory  # noqa: E402
import tsc  # noqa: E402

# phLevelNew [img+0x44696b8], objects +0x50 of 0x30 bytes, +0x20 instance | state; the static bounds store
# (docs/re-gta/bounds.md): slot pool +0x40, 16-byte slots {+0 object, u32 +8 name hash}
LEVEL, STORE, SLOTS = 0x44696b8, 0x3ed8d80, 0x40


def main(memory, cache, x, y, z):
    m = GtaMemory(memory)
    col = tsc.Cache(cache)
    names = {int(b["hash"]): col.s(b["name"]) for b in col["bounds"]}
    point = np.array([float(x), float(y), float(z)])

    def q(a, f="<Q"):
        p = m.page(a & ~0xFFF)
        n = struct.calcsize(f)
        return None if p is None or (a & 0xFFF) + n > 0x1000 else struct.unpack_from(f, p, a & 0xFFF)[0]

    pool = q(m.image_base + STORE + SLOTS)
    count = q(m.image_base + STORE + 0x50, "<I")
    slot_of = {}
    for i in range(count):
        o = q(pool + 16 * i)
        if not o:
            continue
        slot = (i, q(pool + 16 * i + 8, "<I"))
        slot_of[o] = slot
        if q(o + 0x10, "<B") == 10:
            children = q(o + 0x70)
            for k in range(q(o + 0xA0, "<H")):
                slot_of[q(children + 8 * k)] = slot
    objects = q(q(m.image_base + LEVEL) + 0x50)
    for i in range(0x10000):
        inst = q(objects + 0x30 * i + 0x20)
        if inst is None:
            break
        # +0x20 holds instance | state in a used entry (phInsts are 16-aligned)
        if not inst & ~3 or inst & 0xC:
            continue
        inst &= ~3
        arch = q(inst + 0x10)
        bound = q(arch + 0x20) if arch else None
        if not bound:
            continue
        mat = np.array([[q(inst + 0x20 + 16 * r + 4 * c, "<f") for c in range(3)] for r in range(4)])
        lo = np.array([q(bound + 0x20 + 4 * c, "<f") for c in range(3)])
        hi = np.array([q(bound + 0x30 + 4 * c, "<f") for c in range(3)])
        if None in mat or None in lo or None in hi:  # pages the dump does not hold
            continue
        corners = np.array([[a, b, c] for a in (lo[0], hi[0]) for b in (lo[1], hi[1]) for c in (lo[2], hi[2])])
        w = corners @ mat[:3] + mat[3]
        if np.all(w.min(0) - 0.5 <= point) and np.all(w.max(0) + 0.5 >= point):
            slot = slot_of.get(bound)
            name = (names.get(slot[1], f"{slot[1]:#010x}") if slot else "-")
            print(f"level {i}: instance {inst:#x} bound {bound:#x} type {q(bound + 0x10, '<B')} archetype type/include "
                  f"{q(arch + 0x28, '<I'):#x}/{q(arch + 0x2C, '<I'):#x} slot {slot[0] if slot else '-'} {name} "
                  f"box {w.min(0).round(2)} {w.max(0).round(2)}")


if __name__ == "__main__":
    if len(sys.argv) != 6:
        sys.exit(__doc__)
    main(*sys.argv[1:])
