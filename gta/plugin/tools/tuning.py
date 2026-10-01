#!/usr/bin/env python3
"""Swing tuning snapshot for the GTA host, taken from an MSM2 recording (swing-physics.spec and state-machine.spec
dumps). The host's ported swing reads the same bytes MSM2 read at that moment.

  tuning.py <session> [out]      default out: data/gta/tuning/<session name>.tst

File (little endian): "TSTUNE01", HeroTraversalTracker 0x780 (first swing_physics call), HeroSwingConfig 0x10a0
(the one 0x107dd00 returned), f32 hero gravity (0xf2fcf0), u8 redirect enabled (0x99e81e8), f32 jump boost perk
(NaN without the perk), f32 game setting 0x5b (driver +0x474), then u32 count + 0x20-byte SwingJumpRedirectZone
records for the slow and fast zones, u32 count + 0x18-byte SwingJumpWindow records (HeroSwingConfig +0xba8), then
the pre-state of the first swing entry: HeroStateSwingLocal 0x730, its transition data 0x84, HeroStateSwing processor
0x2f0, globals 0xb24b632 (2) and 0xb24b63c (0x2c), anim var table [[0x9e9ba70]+0x20]+0x88 (0x100), tracker +0x730 f32,
hero graph bytes +0xa0..+0xaf (16) and globals 0x99e81d8..0x99e81e7 (16) at the first swing animation update.
"""
import math
import mmap
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[3] / "harness"))
import recording  # noqa: E402

ROOT = Path(__file__).resolve().parents[3]
HOOKS = {"swing_physics", "Swing_ComputeRelease", "fn_1f945f0", "fn_1596290", "HeroStateSwingLocal_OnEnter",
         "HeroStateSwing_OnEnter", "anim_swing_update", "anim_swing_vars"}
# First recorded swing entry: pre-state images the host starts from (label -> size kept).
ENTRY = {"HeroStateSwingLocal_OnEnter": {"pre drv": 0x730, "pre data": 0x84},
         "HeroStateSwing_OnEnter": {"pre proc": 0x2f0, "pre g632": 2, "pre gcnt": 0x2c, "pre vtbl": 0x100,
                                    "pre trk730": 4},
         "anim_swing_update": {"pre hca0": 16},
         "anim_swing_vars": {"pre g81d8": 16}}


def records(path):
    with open(path / "rec.bin", "rb") as f, mmap.mmap(f.fileno(), 0, access=mmap.ACCESS_READ) as b:
        assert b[:8] == b"TSREC001"
        o = 32
        while o + 8 <= len(b):
            typ, ln = struct.unpack_from("<II", b, o)
            if o + 8 + ln > len(b):
                return
            yield typ, b[o + 8:o + 8 + ln]
            o += 8 + ln


def main():
    session = Path(sys.argv[1])
    src = session if session.is_absolute() else ROOT / "data/recordings" / session
    out = Path(sys.argv[2]) if len(sys.argv) > 2 else ROOT / "data/gta/tuning" / (session.name + ".tst")
    hooks, labels = {}, {}
    trk = cfg = drv = None
    release = None
    windows = {}
    win_pending = {}
    perk = math.nan
    entry = {}
    for typ, p in records(src):
        if typ == recording.HOOKDEF:
            hid, _, _ = struct.unpack_from("<IQB", p, 0)
            name, q = recording._str(p, 13)
            (nd,) = struct.unpack_from("<H", p, q)
            q += 2
            for _ in range(nd):
                did, phase, _, _ = struct.unpack_from("<HBBI", p, q)
                label, q = recording._str(p, q + 8)
                _, q = recording._str(p, q)
                labels[did] = ("post " if phase else "pre ") + label
            hooks[hid] = name
            continue
        if typ != recording.CALL:
            continue
        hid, phase, _, _, tid, seq = struct.unpack_from("<IBBHIQ", p, 0)
        name = hooks[hid]
        if name not in HOOKS:
            continue
        (nd,) = struct.unpack_from("<H", p, 36)
        q, d = 38, {}
        for _ in range(nd):
            did, ok, _, ln2, addr = struct.unpack_from("<HBBIQ", p, q)
            q += 16
            d[labels[did]] = (ok, addr, bytes(p[q:q + ln2]))
            q += ln2
        if name == "swing_physics" and phase == 0 and trk is None:
            trk = d["pre trk"][2]
            alt = d["pre swflag"][2][0] != 0
            cfg = d["pre swcfg1" if alt else "pre swcfg0"][2]
            drv = d["pre drv"][2]
        elif name == "Swing_ComputeRelease" and phase == 0 and release is None:
            release = d
        elif name in ENTRY and phase == 0:
            for label, size in ENTRY[name].items():
                if label in d and (name, label) not in entry:
                    assert d[label][0], (name, label)
                    entry[(name, label)] = d[label][2][:size]
        elif name == "fn_1596290" and phase == 1:
            perk = struct.unpack_from("<f", d["post perk"][2])[0]
        elif name == "fn_1f945f0":
            if phase == 0:
                r = recording.regs(d["pre regs"][2])
                win_pending[(tid, seq)] = r["rdx"] & 0xffffffff
            else:
                i = win_pending.pop((tid, seq), None)
                if i is not None:
                    windows.setdefault(i, d["post e"][2])
    if trk is None or release is None:
        sys.exit(f"{src}: no swing_physics or Swing_ComputeRelease call")
    alt = release["pre swflag"][2][0] != 0
    tun = release["pre tun1" if alt else "pre tun0"][2]
    assert tun == cfg[:len(tun)], "ComputeRelease config differs from the Physics config"

    def zones(ref_off, count_off, label):
        ref = struct.unpack_from("<q", cfg, ref_off)[0]
        n = struct.unpack_from("<I", cfg, count_off)[0]
        if not n:
            return b""
        ok, addr, data = release[label]
        assert ok and addr == ref and n * 0x20 <= len(data), (label, hex(ref), hex(addr))
        return data[:n * 0x20]

    slow = zones(0xbc0, 0xbc8, "pre zs1" if alt else "pre zs0")
    fast = zones(0xbd0, 0xbd8, "pre zf1" if alt else "pre zf0")
    nwin = struct.unpack_from("<I", cfg, 0xbe8)[0]
    missing = [i for i in range(nwin) if i not in windows]
    assert not missing, f"jump windows {missing} never read in this session"
    gravity = struct.unpack_from("<f", release["pre trkg"][2])[0]
    redirect = release["pre redir"][2][0]
    assist = struct.unpack_from("<f", drv, 0x474)[0]
    images = [entry[(n, l)] for n, labels_ in ENTRY.items() for l in labels_]
    out.parent.mkdir(parents=True, exist_ok=True)
    with open(out, "wb") as f:
        f.write(b"TSTUNE01" + trk + cfg + struct.pack("<fBff", gravity, redirect, perk, assist))
        f.write(struct.pack("<I", len(slow) // 0x20) + slow + struct.pack("<I", len(fast) // 0x20) + fast)
        f.write(struct.pack("<I", nwin) + b"".join(windows[i] for i in range(nwin)))
        f.write(b"".join(images))
    print(f"{out}: gravity {gravity}, redirect {redirect}, perk {perk}, setting 0x5b {assist}, "
          f"zones {len(slow) // 0x20}+{len(fast) // 0x20}, windows {nwin}")


if __name__ == "__main__":
    main()
