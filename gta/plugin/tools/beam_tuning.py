#!/usr/bin/env python3
"""Perch tuning snapshot for the GTA host (HostBeam, msm2host/beam.h).

  beam_tuning.py <out> <session> [<session> ...]   e.g. data/gta/tuning/beam.tsbm dev/abilities-perch1
                                                    dev/abilities-perch3 dev/ground_jump

HeroTraversalConfig.BeamWalkConfig (0x107e070([cache+0x80]) + 0x158..+0x173, hook pc_travcfg) and the transition
data type ids of HeroStateBeamMove / BeamIdle / PerchEnter (u32 globals 0xb237e0c / 0xb2378bc / 0xb24d1fc, hook
pc_tm6d0) come from recordings made with harness/hook/specs/testset/perch.spec, and must be the same in every
call of every session. The perch jump's (type 0x1c) JumpMotionConfig 0xf3c0d0 (HeroTraversalConfig +0x1500, 3 f32)
and speed 0xf3c610 (+0x1af8, +0x1b10..+0x1b17) come from the whole config the gj_cfg hook dumps (dev/ground_jump).

File (little endian): "TSBM0002", BeamWalkConfig (7 f32), the three type ids (u32), JumpMotionConfig (3 f32),
GroundJumpSpeed (3 f32).
"""
import struct
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[3]
sys.path.insert(0, str(ROOT / "harness"))
import recording  # noqa: E402

HOOKS = {"pc_travcfg", "pc_tm6d0", "gj_cfg"}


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

    def same(key, value, where):
        if key in got and got[key] != value:
            raise SystemExit(f"{where}: {key} {value.hex()} differs from {got[key].hex()}")
        got[key] = value

    for s in sys.argv[2:]:
        src = Path(s) if Path(s).is_absolute() else ROOT / "data/recordings" / s
        for name, phase, frame, d in calls(src):
            where = f"{s} frame {frame}"
            if name == "pc_travcfg" and phase == 1:
                same("cfg", d["post cfg"][8:8 + 28], where)
            elif name == "pc_tm6d0" and phase == 0:
                same("ids", d["pre idmove"][:4] + d["pre ididle"][:4] + d["pre identer"][:4], where)
            elif name == "gj_cfg" and phase == 0:
                c = d["pre cfg"]
                same("jump", c[0x1500:0x150c] + c[0x1af8:0x1afc] + c[0x1b10:0x1b18], where)
    missing = [k for k in ("cfg", "ids", "jump") if k not in got]
    if missing:
        raise SystemExit(f"no {', '.join(missing)} in the sessions")
    out.parent.mkdir(parents=True, exist_ok=True)
    out.write_bytes(b"TSBM0002" + got["cfg"] + got["ids"] + got["jump"])
    cfg = struct.unpack("<7f", got["cfg"])
    print(f"{out}: BeamWalkConfig {', '.join(f'{v:g}' for v in cfg)}; type ids "
          f"{', '.join(f'{v:#x}' for v in struct.unpack('<3I', got['ids']))}; perch jump "
          f"{', '.join(f'{v:g}' for v in struct.unpack('<6f', got['jump']))}")


if __name__ == "__main__":
    main()
