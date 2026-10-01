#!/usr/bin/env python3
"""Tag synchronizer steps of the player's motion tree in a GTA recording (spec mvsync, hook 0x22d1e10).

  mvsync_rec.py <session> [a b]

Per frame and synchronizer call: the sync address, firstEver, then one line per target (newest first): clip,
phase before -> after the move, delta before -> after, weight, flags (N new, F fresh, S set start, I immutable,
K skip, Z zero weight), tag position range and the phase -> tag map. Clip names come from
data/gta-re/mvsync_clips.txt (`<clip ptr hex> <name>`, written in the session), else the pointer is shown.
"""
import struct
import sys
from pathlib import Path

REPO = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(REPO / "harness"))
import recording as R  # noqa: E402


def clip_names():
    p = REPO / "data/gta-re/mvsync_clips.txt"
    if not p.exists():
        return {}
    return {int(a, 16): b for a, b in (l.split(None, 1) for l in p.read_text().splitlines() if l.strip())}


def targets(dumps, phase_pre):
    """dumps: label -> data for one call record; returns per target dicts (stops at the first unreadable)."""
    out = []
    for i in range(10):
        t, n = dumps.get(f"t{i}"), dumps.get(f"n{i}")
        if not t or not n:
            break
        d = {
            "weight": struct.unpack_from("<f", t, 0x30)[0],
            "flags": "".join(c for c, o in (("Z", 0x34), ("K", 0x35), ("N", 0x36), ("F", 0x38), ("S", 0x39),
                                             ("I", 0x3a)) if t[o]),
            "map_n": struct.unpack_from("<H", t, 0x48)[0],
            "min": struct.unpack_from("<f", t, 0x50)[0],
            "max": struct.unpack_from("<f", t, 0x54)[0],
            "clip": struct.unpack_from("<Q", n, 0)[0],
            "time": struct.unpack_from("<f", n, 0x28)[0],
            "tag_start": struct.unpack_from("<f", n, 0x34)[0],
            "delta": struct.unpack_from("<f", n, 0x38)[0],
            "rate": struct.unpack_from("<f", n, 0x44)[0],
            "dur": struct.unpack_from("<f", n, 0x48)[0],
        }
        m = dumps.get(f"m{i}") if phase_pre else None
        if m:
            d["map"] = [struct.unpack_from("<ff", m, 8 * k) for k in range(min(d["map_n"], 16))]
        out.append(d)
    return out


def main():
    path = REPO / "data/recordings/gta" / sys.argv[1]
    a, b = (int(sys.argv[2]), int(sys.argv[3])) if len(sys.argv) > 3 else (0, 1 << 62)
    rec = R.load(str(path), {"sync_pf"})
    hook = next(h for h in rec.hooks.values() if h.name == "sync_pf")
    label = {d.id: d.label for d in hook.dumps}
    names = clip_names()
    pre = {}
    for c in rec.calls:
        if not a <= c.frame <= b:
            continue
        dumps = {label[x.id]: x.data for x in c.dumps if x.ok}
        if c.phase == 0:
            pre[(c.tid, c.seq)] = (c, dumps)
            continue
        c0, d0 = pre.pop((c.tid, c.seq))
        regs = R.regs(d0["regs"])
        sync_addr = next(x.addr for x in c0.dumps if label[x.id] == "sync")
        print(f"{c.frame} sync {sync_addr:x} first={regs['rdx'] & 0xff}")
        t0, t1 = targets(d0, True), targets(dumps, False)
        for x, y in zip(t0, t1):
            nm = names.get(x["clip"], f"{x['clip']:x}")
            ph0, ph1 = x["time"] / x["dur"], y["time"] / y["dur"]
            mp = " ".join(f"{p:.3f}:{q:.3f}" for p, q in x.get("map", []))
            print(f"  {nm:24} ph {ph0:.5f}->{ph1:.5f} d {x['delta']:.4f}->{y['delta']:.4f} w={x['weight']:.3f} "
                  f"{x['flags'] or '-'}->{y['flags'] or '-'} rate={x['rate']:.3f} dur={x['dur']:.4f} "
                  f"range {x['min']:g}..{x['max']:g} map {mp}")


main()
