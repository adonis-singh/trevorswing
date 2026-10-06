#!/usr/bin/env python3
"""Hit-reaction snapshot for the GTA host (msm2host/hitreact.h).

  hitreact_tuning.py <out> <session>   e.g. data/gta/tuning/hitreact.tshr dev/hitref-cfg

From a recording with the hook tm_hit at TransitionHitReact 0x1115bc0 (called every frame) dumping, before the call:
react   SharedHeroConfig +0x9c8 (HeroReactConfig, 0x310),
shealth SharedHeroConfig +0x880 (SharedHeroHealthConfig, 0x148),
uhealth UniqueHeroConfig +0x38 (UniqueHeroHealthConfig, 0x98),
hh      HeroHealth [cache+0x90] (0x238)
(data/scratch/claude-hitreact/hrcfg.spec). Every call's configs must agree; HeroHealth's starting fields come from the
first call (no hit yet).

File (little endian): "TSHR0001", React +0x00..+0x230 with the type headers zeroed (+0x00, the level datas' +0x08 and
+0x20, the air datas' +0x38 + 0x48 * i), ConsecutiveHitTime (f32: UniqueHealth +0x74 when +0x70 is set, else Health
+0x48), HeroHealth +0x1fc (f32), +0x80 and +0x1f0 (f64).
"""
import struct
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[3]
sys.path.insert(0, str(ROOT / "harness"))
import recording  # noqa: E402


def main():
    out, sess = Path(sys.argv[1]), sys.argv[2]
    src = Path(sess) if Path(sess).is_absolute() else ROOT / "data/recordings" / sess
    it = recording.stream(src, {"tm_hit"})
    rec = next(it)
    first = None
    for c in it:
        if not isinstance(c, recording.Call) or c.phase != 0:
            continue
        labels = {d.id: d.label for d in rec.hooks[c.hook].dumps}
        d = {labels[x.id]: bytes(x.data) for x in c.dumps if x.ok}
        cfg = (d["react"][:0x230], d["shealth"][0x48:0x4c], d["uhealth"][0x70:0x78])
        if first is None:
            first = (cfg, d["hh"])
        elif cfg != first[0]:
            raise SystemExit(f"{sess} frame {c.frame}: the configs changed")
    if first is None:
        raise SystemExit(f"{sess}: no tm_hit calls")
    (react, shared, unique), hh = first
    react = bytearray(react)
    headers = [0x00, 0x08, 0x20] + [0x38 + 0x48 * i for i in range(7)]
    for h in headers:
        react[h:h + 8] = bytes(8)
    window = unique[4:8] if unique[0] else shared
    blob = (b"TSHR0001" + bytes(react) + window + hh[0x1fc:0x200] + hh[0x80:0x88] + hh[0x1f0:0x1f8])
    out.write_bytes(blob)
    w, = struct.unpack("<f", window)
    t, = struct.unpack("<f", hh[0x1fc:0x200])
    a, = struct.unpack("<d", hh[0x80:0x88])
    r, = struct.unpack("<d", hh[0x1f0:0x1f8])
    print(f"wrote {out} ({len(blob)} bytes): consecutive hit time {w}, stagger threshold {t}, applied {a}, reacted {r}")


if __name__ == "__main__":
    main()
