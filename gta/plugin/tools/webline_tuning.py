#!/usr/bin/env python3
"""Web-line sway tuning for the GTA host (WebRopes, msm2host/webropes.h), taken from MSM2 recordings made with
harness/hook/specs/testset/webline.spec (wl_rope_update). The rope configs are HeroSwingConfig's, in the host's
.tst; this file has what they point to: the sway switch u8 0x9939db0, the default sway block 0xae8ae40, and per rope
config (Hero vf+0x80 0x10e99f0's +0x280 / +0x448 / +0x610 / +0x9a0 and the wall run corner's +0x7d8) its sway
type [[c+0x160]+8] and, for type 0xc5c00b23 (the only one the rope update reads besides 0xbe72fe4f, which none
has), the two floats [c+0x158]+8 / +0xc. All five point into one array of 16-byte entries and share one type
object; the values are read from the recorded memory at the .tst's pointers, so each recorded config must equal
the .tst's bytes (pointers included) at its offset. A config's offset comes from the swing line (kind 2, created
without a config: HeroSwingConfig +0x280).

  webline_tuning.py <out> <tst> <session> [<session> ...]
      e.g. data/gta/tuning/webline.tswl data/gta/tuning/high_swings.tst dev/webline-3

File (little endian): "TSWL0001", u8 sway on, pad[3], default block 0x3c, u32 n, n x {u32 HeroSwingConfig offset,
u32 type hash, f32 [c+0x158]+8, f32 [c+0x158]+0xc}.
"""
import struct
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[3]
sys.path.insert(0, str(ROOT / "harness"))
import recording  # noqa: E402

BLOCK = 0x3c
CONFIG = 0x1c8
SWING_CONFIG = 0x10a0
SWING_LINE = 0x280
ROPE_CONFIGS = (0x280, 0x448, 0x610, 0x7d8, 0x9a0)
SWAY_DEFAULT_TYPE = 0xc5c00b23


def updates(path):
    rec = recording.load(path, {"wl_rope_update"})
    labels = {(h.id, d.id): (d.phase, d.label) for h in rec.hooks.values() for d in h.dumps}
    for c in rec.calls:
        d = {}
        for x in c.dumps:
            phase, label = labels[(c.hook, x.id)]
            if phase == 0 and x.ok:
                d[label] = x
        if {"rope", "cfg", "sway", "swayg", "swayp", "swayt"} <= d.keys():
            yield d


def main():
    out = Path(sys.argv[1])
    tst = Path(sys.argv[2]).read_bytes()
    if tst[:8] != b"TSTUNE02":
        sys.exit(f"{sys.argv[2]}: not a TSTUNE02 tuning file")
    swing = tst[8 + 0x780:8 + 0x780 + SWING_CONFIG]  # after the magic and the tracker
    sway_on, default, mem, types = None, None, {}, {}
    for s in sys.argv[3:]:
        src = Path(s) if Path(s).is_absolute() else ROOT / "data/recordings" / s
        seen = list(updates(src))
        lines = {d["cfg"].addr for d in seen if struct.unpack_from("<i", d["rope"].data, 0x8c0)[0] == 2}
        if len(lines) != 1:
            sys.exit(f"{s}: expected one swing line config, found {sorted(map(hex, lines))}")
        base = lines.pop() - SWING_LINE
        for d in seen:
            on = d["sway"].data[0]
            if struct.unpack_from("<Q", d["swayg"].data, 0)[0] != 0:
                sys.exit(f"{s}: the global sway override [0xae8ae28] is set; the host has none")
            block = d["swayg"].data[0x18:0x18 + BLOCK]
            if sway_on is None:
                sway_on, default = on, block
            if (on, block) != (sway_on, default):
                sys.exit(f"{s}: the sway switch or default block changed")
            off = d["cfg"].addr - base
            if d["cfg"].data[:CONFIG] != swing[off:off + CONFIG]:
                sys.exit(f"{s}: HeroSwingConfig +{off:#x} differs from {sys.argv[2]}")
            for i, b in enumerate(d["swayp"].data):
                if mem.setdefault(d["swayp"].addr + i, b) != b:
                    sys.exit(f"{s}: sway memory at {d['swayp'].addr + i:#x} changed")
            asset = struct.unpack_from("<Q", d["cfg"].data, 0x160)[0]
            t = struct.unpack_from("<I", d["swayt"].data)[0]
            if types.setdefault(asset, t) != t:
                sys.exit(f"{s}: sway type of {asset:#x} changed")
    if sway_on is None:
        sys.exit("no wl_rope_update calls with the sway dumps")
    b = bytearray(b"TSWL0001")
    b += struct.pack("<B3x", sway_on) + default + struct.pack("<I", len(ROPE_CONFIGS))
    for off in ROPE_CONFIGS:
        block, asset = struct.unpack_from("<QQ", swing, off + 0x158)
        if asset not in types:
            sys.exit(f"HeroSwingConfig +{off:#x}: sway type object {asset:#x} not recorded")
        if types[asset] != SWAY_DEFAULT_TYPE:
            sys.exit(f"HeroSwingConfig +{off:#x}: sway type {types[asset]:#x}; the host reads only {SWAY_DEFAULT_TYPE:#x}")
        if any(block + i not in mem for i in range(8, 0x10)):
            sys.exit(f"HeroSwingConfig +{off:#x}: sway block {block:#x} +8..+0x10 not recorded")
        f = bytes(mem[block + i] for i in range(8, 0x10))
        b += struct.pack("<II", off, types[asset]) + f
        print(f"+{off:#x}: type {types[asset]:#x}, sway {struct.unpack('<ff', f)}")
    out.write_bytes(bytes(b))
    print(f"{out}: sway {'on' if sway_on else 'off'}")


if __name__ == "__main__":
    main()
