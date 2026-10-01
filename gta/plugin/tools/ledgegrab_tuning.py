#!/usr/bin/env python3
"""Ledge grab tuning snapshot for the GTA host (HostLedgeGrab and HostScaledLedge, msm2host/ledgegrab.h).

  ledgegrab_tuning.py <out> <session> [<session> ...]   e.g. data/gta/tuning/ledgegrab.tslg testset/low_swings

From recordings made with harness/hook/specs/testset/scaled_ledge.spec, the same in every call of every session:
TransitionLedgeGrab 0x1110150's HeroTraversalConfig block (0x107e070([cache+0x80]) + 0x38, 0x30 bytes), the globals
0x99c181c and 0x99e7a90, whether [cache+0x1c0] is set, and the ScaledAnimToLedge transition data type id (global
0xb238e5c, the first u32 of every request).
The jump type 7 motion config 0xf3c0d0(actor, 7) (jump height, time to peak, time to fall), which the
ScaledAnimToLedge exit over the ledge reads through 0xf3ba60, is solved from the recorded 0xf3ba60 results: T = vy /
gravity, height = vy T / 2 - h, rise = T / (1 + 0.66 h / height), fall = sqrt(2 height / jumpGravity), each rounded to
3 decimals; every recorded call must reproduce bit for bit (JumpSwingData, port/state/wall_attach_jump.cpp).

File (little endian): "TSLG0002", the block, f32 0x99c181c, f32 0x99e7a90, u8 [cache+0x1c0] != 0, u32 type id,
f32 jump height, time to peak, time to fall.
"""
import math
import struct
import sys
from pathlib import Path

import numpy as np

ROOT = Path(__file__).resolve().parents[3]
sys.path.insert(0, str(ROOT / "harness"))
import recording  # noqa: E402

HOOKS = {"sal_grab", "sal_grab_cfg", "sal_grab_req", "sal_drv_ledgejump"}
f32 = np.float32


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


# JumpSwingData's float32 sequence with fall > 0: (vy, gravity, jumpGravity).
def jump_swing(top, rise, fall, h):
    top, rise, fall, h = f32(top), f32(rise), f32(fall), f32(h)
    extra = ((h / top) * f32(0.66)) * rise if top > 0 else f32(0)
    inv = f32(1) / (extra + rise)
    a = top + h
    vy = (a + a) * inv
    inv2 = f32(1) / rise
    g = ((top + top) * inv2) * inv2
    return vy, vy * inv, ((rise * rise) / (fall * fall)) * g


def solve_jump(jumps):
    h, vy, g, jg = jumps[0]
    T = vy / g
    top = vy * T / 2 - h
    cfg = (round(top, 3), round(T / (1 + 0.66 * h / top), 3), round(math.sqrt(2 * top / jg), 3))
    for h, vy, g, jg in jumps:
        got = jump_swing(*cfg, h)
        if got != (f32(vy), f32(g), f32(jg)):
            raise SystemExit(f"jump type 7 config {cfg} gives {got} for height {h}, recorded {(vy, g, jg)}")
    return cfg


def main():
    out = Path(sys.argv[1])
    got = {}
    jumps = []
    n = 0

    def same(key, value, where):
        if got.setdefault(key, value) != value:
            raise SystemExit(f"{where}: {key} {value.hex()} differs from {got[key].hex()}")

    for s in sys.argv[2:]:
        src = Path(s) if Path(s).is_absolute() else ROOT / "data/recordings" / s
        height = None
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
            elif name == "sal_drv_ledgejump" and phase == 0:
                r = recording.regs(d["pre regs"])
                if r["rdx"] & 0xffffffff != 7:
                    raise SystemExit(f"{where}: 0xf3ba60 jump type {r['rdx'] & 0xffffffff}, expected 7")
                height = struct.unpack("<f", r["xmm"][3][:4])[0]
            elif name == "sal_drv_ledgejump" and phase == 1:
                vy, g, jg = struct.unpack_from("<3f", d["post sj"], 0x14)
                jumps.append((height, vy, g, jg))
    missing = [k for k in ("cfg", "g181c", "g7a90", "f1c0", "type") if k not in got]
    if not jumps:
        missing.append("0xf3ba60 calls")
    if missing:
        raise SystemExit("not in the sessions: " + ", ".join(missing))
    jump = solve_jump(jumps)
    b = (b"TSLG0002" + got["cfg"] + got["g181c"] + got["g7a90"] + got["f1c0"] + got["type"] +
         struct.pack("<3f", *jump))
    out.parent.mkdir(parents=True, exist_ok=True)
    out.write_bytes(b)
    cfg = struct.unpack("<12f", got["cfg"])
    print(f"wrote {out}: {len(b)} bytes from {n} TransitionLedgeGrab calls; config {cfg}, [cache+0x1c0] "
          f"{'set' if got['f1c0'][0] else 'null'}, type id {got['type'].hex()}; jump type 7 config {jump} "
          f"from {len(jumps)} 0xf3ba60 calls")


if __name__ == "__main__":
    main()
