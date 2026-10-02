#!/usr/bin/env python3
"""traffic_capture.py <held dump> <GTA5_Enhanced.exe> <out.tscap> TOUCHED...: the traffic state a held population
call reads, as a TSCAP002 capture (engine/src/physics/gta_capture.cpp) for tse_traffic_host_replay.

Blocks: the heap pages the call read from the held dump (tse_traffic_replay --held --touched lists), at their game
addresses, from the dump. .data words: every qword of the exe's .data whose value in the dump is not the exe file's
(what tse::mapGtaImage maps): a pointer into the image as its RVA, a pointer into a block as is, else the differing
4-byte halves.
"""
import sys
from pathlib import Path

import numpy as np

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
from gta_memory import GtaMemory  # noqa: E402
from ped_image import exe_data  # noqa: E402


def main(dump, exe, out, touched):
    mem = GtaMemory(dump)
    base, size = mem.image_base, mem.image_size
    pages = sorted({int(line.split()[1], 16) for fn in touched for line in open(fn)})
    runs = []
    for p in pages:
        if runs and runs[-1][1] == p:
            runs[-1][1] = p + 0x1000
        else:
            runs.append([p, p + 0x1000])
    blocks = [(lo, b"".join(mem.page(p) for p in range(lo, hi, 0x1000))) for lo, hi in runs]
    in_block = lambda v: np.any([(v >= lo) & (v < lo + len(b)) for lo, b in blocks], axis=0)

    relocs = []
    for lo, b in blocks:
        q = np.frombuffer(b, np.uint64)
        for i in np.nonzero((q >= base) & (q < base + size))[0]:
            relocs.append((lo + 8 * int(i), int(q[i]) - base))

    va, raw, vsize = exe_data(exe)
    vsize = (vsize + 7) & ~7
    file_q = np.frombuffer(raw.ljust(vsize, b"\0")[:vsize], np.uint64)
    live = b"".join(mem.page(base + va + o) for o in range(0, (vsize + 0xfff) & ~0xfff, 0x1000))
    dump_q = np.frombuffer(live[:vsize], np.uint64)
    data = []
    for i in np.nonzero(dump_q != file_q)[0]:
        v, f, rva = int(dump_q[i]), int(file_q[i]), va + 8 * int(i)
        if base <= v < base + size:
            data.append((rva, 2, v - base))
        elif in_block(v):
            data.append((rva, 1, v))
        else:
            for h in (0, 4):
                if (v >> 8 * h) & 0xffffffff != (f >> 8 * h) & 0xffffffff:
                    data.append((rva + h, 0, (v >> 8 * h) & 0xffffffff))

    with open(out, "wb") as f:
        f.write(b"TSCAP002" + np.array([base], np.uint64).tobytes() +
                np.array([len(blocks), len(relocs), len(data), 0], np.uint32).tobytes())
        for lo, b in blocks:
            f.write(np.array([lo, len(b)], np.uint64).tobytes() + b)
        f.write(np.array(relocs, np.uint64).reshape(-1, 2).tobytes())
        rec = np.zeros(len(data), dtype=[("rva", "<u4"), ("kind", "<u4"), ("v", "<u8")])
        rec["rva"], rec["kind"], rec["v"] = zip(*data) if data else ((), (), ())
        f.write(rec.tobytes())
    print(f"wrote {out}: {len(blocks)} blocks ({len(pages)} pages), {len(relocs)} image relocations, "
          f"{len(data)} .data words")


if __name__ == "__main__":
    if len(sys.argv) < 5:
        sys.exit(__doc__)
    main(sys.argv[1], sys.argv[2], sys.argv[3], sys.argv[4:])
