#!/usr/bin/env python3
"""Wall crawl snapshot for the GTA host (HostWallCrawl, msm2host/wallcrawl.h), taken from MSM2 recordings made with
harness/hook/specs/testset/wallcrawl.spec. Each item is the first one found over the sessions in the order given.

  wallcrawl_tuning.py <out> <session> [<session> ...]      e.g. data/gta/tuning/wallcrawl.twc5 testset/zip_wall
                                                           dev/ground_jump dev/peter_wallcrawl

File (little endian): "TSWC0005", the air entry config (WallRunConfig +0x1c0, 0x18: CrawlAirConfig, getter 0x107dd60
from 0x112bed0), the crawl config (HeroTraversalConfig.WallClimbConfig +0x08..+0x2c, 0x24: CrawlConfig, getter
0x107e070 from 0x13e8d60; the actor override 0x1452f60 must be null in every call), the speed config (driver vf30
0x13ed0b0 +0x20, 0x28: SpeedConfig), the camera steer mode i32 .data 0xb25ad30 and the alternate clip byte .data
0x99e8375 (u8, 3 pad) as Move 0x13eb1f0 read them, then the speed enum the Move shared state maps speed modes
through (0x30bcfd0 on [0x9e9ba70]): i32 count (+0xc, 574 in v1.131), the u32 before the array (Move's shared OnEnter reads entry -1) and the first
32 u32 values (+0x20; the modes the crawl uses are 0x17..0x19), then HeroTraversalConfig.WallGraspConfig (+0x80, 0x10:
GraspConfig) from the whole config the gj_cfg hook dumps (dev/ground_jump), then the ground engage config
(WallRunConfig +0x1a8, 0x18: CrawlGroundConfig, the same getter from 0x112b700 / 0x112baf0).
"""
import struct
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[3]
sys.path.insert(0, str(ROOT / "harness"))
import recording  # noqa: E402

HOOKS = {"wc_aircfg", "wc_travcfg", "wc_cfgovr", "wc_cfg", "wc_move_m", "gj_cfg"}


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
        yield names[c.hook], c.phase, d


def main():
    out = Path(sys.argv[1])
    found = {}
    for s in sys.argv[2:]:
        src = Path(s) if Path(s).is_absolute() else ROOT / "data/recordings" / s
        for name, phase, d in calls(src):
            def take(key, label, lo, hi):
                v = d[label][lo:hi]
                if len(v) != hi - lo:
                    raise SystemExit(f"{label} is {len(d[label]):#x} bytes, need {hi:#x} ({s})")
                if found.setdefault(key, v) != v:
                    raise SystemExit(f"{key} differs between calls ({s})")
            if name == "wc_aircfg" and phase == 1:
                take("air", "post cfg", 0, 0x18)
                if "post ground" in d:
                    take("ground", "post ground", 0, 0x18)
            elif name == "wc_travcfg" and phase == 1:
                take("crawl", "post cfg", 0x08, 0x2c)
            elif name == "wc_cfgovr" and phase == 1:
                if recording.regs(d["post regs"])["rax"]:
                    raise SystemExit(f"actor crawl config override present ({s})")
                found["noovr"] = True
            elif name == "wc_cfg" and phase == 1:
                take("speed", "post cfg", 0x20, 0x48)
            elif name == "wc_move_m" and phase == 0:
                take("mode", "pre mode", 0, 4)
                take("alt", "pre alt", 0, 1)
                take("spdn", "pre spdn", 0, 4)
                take("spdtbl", "pre spdtbl", 0, 0x84)
            elif name == "gj_cfg" and phase == 0:
                take("grasp", "pre cfg", 0x80, 0x90)
    need = ["air", "crawl", "noovr", "speed", "mode", "alt", "spdn", "spdtbl", "grasp", "ground"]
    missing = [k for k in need if k not in found]
    if missing:
        raise SystemExit(f"not in the sessions: {missing}")
    n = struct.unpack("<i", found["spdn"])[0]
    if n <= 0x19:
        raise SystemExit(f"speed enum count {n}: modes 0x17..0x19 outside the enum")
    b = (b"TSWC0005" + found["air"] + found["crawl"] + found["speed"] + found["mode"] + found["alt"] + b"\0\0\0"
         + found["spdn"] + found["spdtbl"] + found["grasp"] + found["ground"])
    out.parent.mkdir(parents=True, exist_ok=True)
    out.write_bytes(b)
    air = struct.unpack("<6f", found["air"])
    crawl = struct.unpack("<9f", found["crawl"])
    tbl = struct.unpack("<32I", found["spdtbl"][4:])
    print(f"{out}: {len(b)} bytes, air {air}, crawl {crawl}, mode {struct.unpack('<i', found['mode'])[0]}, "
          f"alt {found['alt'][0]}, speed enum {n}: -1 = {struct.unpack('<I', found['spdtbl'][:4])[0]:#x}, "
          f"0x17..0x19 = {[hex(v) for v in tbl[0x17:0x1a]]}, grasp {struct.unpack('<4f', found['grasp'])}, "
          f"ground {struct.unpack('<6f', found['ground'])}")


if __name__ == "__main__":
    main()
