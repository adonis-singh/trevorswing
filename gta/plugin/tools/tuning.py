#!/usr/bin/env python3
"""Swing tuning snapshot for the GTA host, taken from MSM2 recordings (swing-physics.spec, state-machine.spec and
tracker_update.spec dumps). The host's ported swing reads the same bytes MSM2 read at that moment.

  tuning.py <out> <session>...      each part from the first listed session that has it
  e.g. tuning.py data/gta/tuning/high_swings.tst testset/high_swings dev/tracker-upd-1

File (little endian): "TSTUNE02", HeroTraversalTracker 0x780 (first swing_physics call), HeroSwingConfig 0x10a0
(the one 0x107dd00 returned), f32 hero gravity (0xf2fcf0), u8 redirect enabled (0x99e81e8), f32 game setting 0x5b
(driver +0x474), then u32 count + 0x20-byte SwingJumpRedirectZone
records for the slow and fast zones, u32 count + 0x18-byte SwingJumpWindow records (HeroSwingConfig +0xba8), then
the pre-state of the first swing entry: HeroStateSwingLocal 0x730, its transition data 0x84, HeroStateSwing processor
0x2f0, globals 0xb24b632 (2) and 0xb24b63c (0x2c), anim var table [[0x9e9ba70]+0x20]+0x88 (0x100), tracker +0x730 f32,
hero graph bytes +0xa0..+0xaf (16) and globals 0x99e81d8..0x99e81e7 (16) at the first swing animation update.
Then the tracker update's data (first trk_update call): u32 count + records for the momentum decay lists
(HeroSwingConfig +0xc18/+0xc28/+0xc38/+0xc48, 0x18 each) and momentum stages (+0xc58, 0x28 each), and the swing
setups low (data +0xee8), high (+0xec8) and fixed (+0xf08), each replaced by +0xf48, or +0xf28 with the flag
img+0xb220202, when those are set: 0x3c0 bytes + u32 count + 0x30-byte drag items (setup +0x1c8), and u8 0x11392d0
(game setting 0x5a == 1). Last the swing OnExit's release momentum stages: u32 count + 0x40-byte records for the
manual (+0xdc0) and auto (+0xdd0) releases. Perks are not in the file; the host takes them from its perk set.
"""
import mmap
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[3] / "harness"))
import recording  # noqa: E402

ROOT = Path(__file__).resolve().parents[3]
HOOKS = {"swing_physics", "Swing_ComputeRelease", "fn_1f945f0", "fn_1596290", "HeroStateSwingLocal_OnEnter",
         "HeroStateSwing_OnEnter", "anim_swing_update", "anim_swing_vars", "HeroStateSwingLocal_OnExit", "trk_update",
         "trk_feat5a"}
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


def scan(src):
    """The parts one session has, from the first call that has each."""
    hooks, labels, part = {}, {}, {}
    windows, win_pending, entry = {}, {}, {}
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
        if name == "swing_physics" and phase == 0:
            part.setdefault("physics", d)
        elif name == "Swing_ComputeRelease" and phase == 0:
            part.setdefault("release", d)
        elif name == "HeroStateSwingLocal_OnExit" and phase == 0:
            part.setdefault("onexit", d)
        elif name == "trk_update" and phase == 0:
            part.setdefault("update", d)
        elif name == "trk_feat5a" and phase == 1:
            part.setdefault("feat5a", recording.regs(d["post regs"][2])["rax"] & 0xff)
        elif name in ENTRY and phase == 0:
            for label, size in ENTRY[name].items():
                if label in d and (name, label) not in entry:
                    assert d[label][0], (name, label)
                    entry[(name, label)] = d[label][2][:size]
        elif name == "fn_1f945f0":
            if phase == 0:
                r = recording.regs(d["pre regs"][2])
                win_pending[(tid, seq)] = r["rdx"] & 0xffffffff
            else:
                i = win_pending.pop((tid, seq), None)
                if i is not None:
                    windows.setdefault(i, d["post e"][2])
    if windows:
        part["windows"] = windows
    if len(entry) == sum(len(v) for v in ENTRY.values()):
        part["entry"] = entry
    return part


def array(d, cfg, ref_off, count_off, stride, label):
    """u32 count + the records of the dumped array cfg's int64 at ref_off points to."""
    n = struct.unpack_from("<I", cfg, count_off)[0]
    if not n:
        return struct.pack("<I", 0)
    ref = struct.unpack_from("<q", cfg, ref_off)[0]
    ok, addr, data = d[label]
    assert ok and addr == ref and n * stride <= len(data), (label, hex(ref), hex(addr))
    return struct.pack("<I", n) + data[:n * stride]


def main():
    out = Path(sys.argv[1])
    part = {}
    for session in sys.argv[2:]:
        src = Path(session) if Path(session).is_absolute() else ROOT / "data/recordings" / session
        for k, v in scan(src).items():
            part.setdefault(k, v)
    need = ["physics", "release", "entry", "windows", "onexit", "update", "feat5a"]
    missing = [k for k in need if k not in part]
    if missing:
        sys.exit(f"no session has {missing}")
    phys, release, windows, entry = part["physics"], part["release"], part["windows"], part["entry"]
    trk = phys["pre trk"][2]
    alt = phys["pre swflag"][2][0] != 0
    cfg = phys["pre swcfg1" if alt else "pre swcfg0"][2]
    drv = phys["pre drv"][2]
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

    upd = part["update"]
    ualt = upd["pre swflag"][2][0] != 0
    assert upd["pre swcfg1" if ualt else "pre swcfg0"][2] == cfg, "tracker update config differs from the Physics config"
    sfx = "1" if ualt else "0"
    momentum = b"".join(array(upd, cfg, 0xc18 + 0x10 * i, 0xc20 + 0x10 * i, 0x18, f"pre dk{sfx}{'abcd'[i]}")
                        for i in range(4))
    momentum += array(upd, cfg, 0xc58, 0xc60, 0x28, f"pre ms{sfx}")
    psp = upd["pre psp"][2]
    f28, f48 = struct.unpack_from("<QQ", psp, 0x60)[0], struct.unpack_from("<Q", psp, 0x80)[0]
    flag = upd["pre psflag"][2][0] != 0

    def setup(name):
        if f48:
            name = "f48"
        elif flag and f28:
            name = "f28"
        ok, _, s = upd[f"pre ps{name}"]
        assert ok, name
        return s + array(upd, s, 0x1c8, 0x1d0, 0x30, f"pre dr{name}")

    setups = setup("ee8") + setup("ec8") + setup("f08")

    ex = part["onexit"]
    assert ex["pre swflag"][2][0] == 0, "release momentum stages are dumped for HeroSwingConfig +0x5f8 only"
    assert ex["pre smc0"][2] == cfg[0xda8:0xde0], "OnExit momentum config differs from the Physics config"
    release_stages = array(ex, cfg, 0xdc0, 0xdc8, 0x40, "pre sms0") + array(ex, cfg, 0xdd0, 0xdd8, 0x40, "pre sma0")
    out.parent.mkdir(parents=True, exist_ok=True)
    with open(out, "wb") as f:
        f.write(b"TSTUNE02" + trk + cfg + struct.pack("<fBf", gravity, redirect, assist))
        f.write(struct.pack("<I", len(slow) // 0x20) + slow + struct.pack("<I", len(fast) // 0x20) + fast)
        f.write(struct.pack("<I", nwin) + b"".join(windows[i] for i in range(nwin)))
        f.write(b"".join(images))
        f.write(momentum + setups + struct.pack("<B", part["feat5a"]) + release_stages)
    print(f"{out}: gravity {gravity}, redirect {redirect}, setting 0x5b {assist}, zones {len(slow) // 0x20}+{len(fast) // 0x20}, windows {nwin}, "
          f"release stages {struct.unpack_from('<I', cfg, 0xdc8)[0]}+{struct.unpack_from('<I', cfg, 0xdd8)[0]}")


if __name__ == "__main__":
    main()
