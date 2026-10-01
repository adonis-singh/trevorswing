#!/usr/bin/env python3
"""Tag synchronizer steps of the player's motion trees in a GTA recording (spec mvsync, hook 0x22d1e10).

  mvsync_rec.py <session> [a b]

Per frame and synchronizer call: the sync address, firstEver, then one line per target (newest first): clip,
phase before -> after the move, delta before -> after, weight, flags (N new, F fresh, S set start, I immutable,
K skip, Z zero weight), tag position range and the phase -> tag map. The recording holds every ped's syncs;
only calls whose target clips are all in data/gta-re/mrf/clipinfo_trevor.txt are printed, as <dict>/<name>. A
target is identified by its duration and its map phases, which include the clip's heel tags.
"""
import struct
import sys
from pathlib import Path

REPO = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(REPO / "harness"))
import recording as R  # noqa: E402


FOOT, HEEL = "b82e430b", "2bc03824"


def known_clips():
    """duration rounded to 1e-3 -> [(heel phases rounded to 1e-3, `<clip hash> <dict hash>/<name>`)]."""
    durs, names, heels = {}, {}, {}
    for l in (REPO / "data/gta-re/mrf/clipinfo_trevor.txt").read_text().splitlines():
        f = l.split()
        k = (f[1], f[2])
        if f[0] == "clip":
            durs[k], names[k] = float(f[3]), f"{f[2]} {f[1]}/{f[4]}"
            heels[k] = set()
        elif f[0] == "tag" and f[3] == FOOT and f"{HEEL}=1" in f[6:]:
            heels[k].add(round(float(f[4]), 3))
    out = {}
    for k in names:
        out.setdefault(round(durs[k], 3), []).append((heels[k], names[k]))
    return out


def identify(known, x):
    """The clip of target x: same duration, map phases on most of its heels (a map also holds 0, 1 and
    extrapolated phases); None when no clip fits."""
    ph = {round(p, 3) for p, _ in x.get("map", [])}
    best, score = None, 0
    for heels, name in known.get(round(x["dur"], 3), []):
        s = len(heels & ph) if heels else (1 if not ph - {0.0, 1.0} else 0)
        if s > score:
            best, score = name, s
    return best


def targets(dumps, phase_pre):
    """dumps: label -> data for one call record; returns per target dicts (stops at the first unreadable)."""
    out = []
    for i in range(20):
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
    known = known_clips()
    pre, calls = {}, []
    for c in rec.calls:
        if not a <= c.frame <= b:
            continue
        dumps = {label[x.id]: x.data for x in c.dumps if x.ok}
        if c.phase == 0:
            pre[(c.tid, c.seq)] = (c, dumps)
            continue
        c0, d0 = pre.pop((c.tid, c.seq))
        t0, t1 = targets(d0, True), targets(dumps, False)
        nms = [identify(known, x) for x in t0]
        if not t0 or None in nms:
            continue
        sync_addr = next(x.addr for x in c0.dumps if label[x.id] == "sync")
        calls.append((c.frame, sync_addr, R.regs(d0["regs"])["rdx"] & 0xff, nms, t0, t1))
    # Time-sliced ambient peds with Trevor's clip sets update every few frames; the player's syncs run every frame.
    frames = {(f, s) for f, s, *_ in calls}
    for f, s, first, nms, t0, t1 in calls:
        if (f - 1, s) not in frames and (f + 1, s) not in frames:
            continue
        print(f"{f} sync {s:x} first={first}")
        for nm, x, y in zip(nms, t0, t1):
            ph0, ph1 = x["time"] / x["dur"], y["time"] / y["dur"]
            mp = " ".join(f"{p:.3f}:{q:.3f}" for p, q in x.get("map", []))
            print(f"  {nm:34} ph {ph0:.5f}->{ph1:.5f} d {x['delta']:.4f}->{y['delta']:.4f} w={x['weight']:.3f} "
                  f"{x['flags'] or '-'}->{y['flags'] or '-'} rate={x['rate']:.3f} dur={x['dur']:.4f} "
                  f"range {x['min']:g}..{x['max']:g} map {mp}")


if __name__ == "__main__":
    main()
