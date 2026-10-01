#!/usr/bin/env python3
"""Ledge grab tuning snapshot for the GTA host (HostLedgeGrab, msm2host/ledgegrab.h).

  ledgegrab_tuning.py <out> <session> [<session> ...]   e.g. data/gta/tuning/ledgegrab.tslg testset/low_swings

From recordings made with harness/hook/specs/testset/scaled_ledge.spec, the same in every call of every session:
TransitionLedgeGrab 0x1110150's HeroTraversalConfig block (0x107e070([cache+0x80]) + 0x38, 0x30 bytes), the globals
0x99c181c and 0x99e7a90, whether [cache+0x1c0] is set, and the ScaledAnimToLedge transition data type id (global
0xb238e5c, the first u32 of every request).

File (little endian): "TSLG0001", the block, f32 0x99c181c, f32 0x99e7a90, u8 [cache+0x1c0] != 0, u32 type id.
"""
import struct
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[3]
sys.path.insert(0, str(ROOT / "harness"))
import recording  # noqa: E402

HOOKS = {"sal_grab", "sal_grab_cfg", "sal_grab_req"}


def calls(path):
    rec = recording.load(path, HOOKS)
    names = {h.id: h.name for h in rec.hooks.values()}
    labels = {(h.id, d.id): (d.phase, d.label) for h in rec.hooks.values() for d in h.dumps}
    for c in rec.calls:
        d = {}
        for x in c.dumps:
            if x.ok:
                phase, label = labels[(c.hook, x.id)]
                d[("post " if phase else "pre ") + label] = x.data
        yield names[c.hook], c.phase, c.frame, d


def main():
    out = Path(sys.argv[1])
    got = {}
    n = 0

    def same(key, value, where):
        if got.setdefault(key, value) != value:
            raise SystemExit(f"{where}: {key} {value.hex()} differs from {got[key].hex()}")

    for s in sys.argv[2:]:
        src = Path(s) if Path(s).is_absolute() else ROOT / "data/recordings" / s
        for name, phase, frame, d in calls(src):
            where = f"{s} frame {frame}"
            if name == "sal_grab" and phase == 0:
                same("g181c", d["pre g181c"], where)
                same("g7a90", d["pre g7a90"], where)
                same("f1c0", bytes([any(d["pre f1c0"])]), where)
                n += 1
            elif name == "sal_grab_cfg" and phase == 1:
                same("cfg", d["post cfg"], where)
            elif name == "sal_grab_req" and phase == 0:
                same("type", d["pre data"][:4], where)
    missing = [k for k in ("cfg", "g181c", "g7a90", "f1c0", "type") if k not in got]
    if missing:
        raise SystemExit("not in the sessions: " + ", ".join(missing))
    b = b"TSLG0001" + got["cfg"] + got["g181c"] + got["g7a90"] + got["f1c0"] + got["type"]
    out.parent.mkdir(parents=True, exist_ok=True)
    out.write_bytes(b)
    cfg = struct.unpack("<12f", got["cfg"])
    print(f"wrote {out}: {len(b)} bytes from {n} TransitionLedgeGrab calls; config {cfg}, [cache+0x1c0] "
          f"{'set' if got['f1c0'][0] else 'null'}, type id {got['type'].hex()}")


if __name__ == "__main__":
    main()
