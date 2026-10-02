#!/usr/bin/env python3
"""Web-line sway tuning for the GTA host (WebRopes, msm2host/webropes.h), taken from MSM2 recordings made with
harness/hook/specs/testset/webline.spec (wl_rope_update). The rope configs themselves are HeroSwingConfig's, in the
host's .tst; this file has what they point to: the sway switch u8 0x9939db0, the default sway block 0xae8ae40, and
per config the type hash [[c+0x160]+8] and the block [c+0x158]. A config's HeroSwingConfig offset comes from the
swing line (kind 2, created without a config: Hero vf+0x80 0x10e99f0 gives HeroSwingConfig +0x280).

  webline_tuning.py <out> <tst> <session> [<session> ...]
      e.g. data/gta/tuning/webline.tswl data/gta/tuning/high_swings.tst dev/webline-3

Each recorded rope config must equal the .tst's HeroSwingConfig bytes at its offset (the host's rope configs).
File (little endian): "TSWL0001", u8 sway on, pad[3], default block 0x3c, u32 n, n x {u32 HeroSwingConfig offset,
u32 type hash, block 0x3c}.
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
    sway_on, default, configs = None, None, {}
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
            if not 0 <= off <= SWING_CONFIG - CONFIG:
                sys.exit(f"{s}: rope config {d['cfg'].addr:#x} outside HeroSwingConfig {base:#x}")
            if d["cfg"].data[:CONFIG] != swing[off:off + CONFIG]:
                sys.exit(f"{s}: HeroSwingConfig +{off:#x} differs from {sys.argv[2]}")
            entry = (struct.unpack_from("<I", d["swayt"].data)[0], d["swayp"].data[:BLOCK])
            if configs.setdefault(off, entry) != entry:
                sys.exit(f"{s}: HeroSwingConfig +{off:#x} sway differs between sessions")
    if sway_on is None:
        sys.exit("no wl_rope_update calls with the sway dumps")
    b = bytearray(b"TSWL0001")
    b += struct.pack("<B3x", sway_on) + default + struct.pack("<I", len(configs))
    for off in sorted(configs):
        t, block = configs[off]
        b += struct.pack("<II", off, t) + block
    out.write_bytes(bytes(b))
    print(f"{out}: sway {'on' if sway_on else 'off'}, configs " + ", ".join(f"+{o:#x}" for o in sorted(configs)))


if __name__ == "__main__":
    main()
