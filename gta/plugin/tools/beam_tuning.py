#!/usr/bin/env python3
"""Perch tuning snapshot for the GTA host (HostBeam, msm2host/beam.h).

  beam_tuning.py <out> <session> [<session> ...]   e.g. data/gta/tuning/beam.tsbm3 dev/abilities-perch1 dev/abilities-perch3 testset/swing_jump_chain

HeroTraversalConfig.BeamWalkConfig (0x107e070([cache+0x80]) + 0x158..+0x173, hook pc_travcfg) and the transition
data type ids of HeroStateBeamMove / BeamIdle / PerchEnter (u32 globals 0xb237e0c / 0xb2378bc / 0xb24d1fc, hook
pc_tm6d0), and HeroStateBeamIdleChargeJump's (u32 global 0xb2379bc: the request's type id in BeamIdle OnEnter 0x1208350
when ChargeJump's OnEnter 0x1209de0 calls it, hook pc_bi_enter with the processor vtable 0x5445520) come from
recordings made with harness/hook/specs/testset/perch.spec, and must be the same in every call of every session. The BeamMove speeds (0x107cb80([cache+0x80], 10): the SpeedData of SpeedType 10, kBeam, from
the hero's UniqueHeroConfig UniqueMotion list, else the SharedHeroConfig Motion list) come from
data/msm2/configs/core/traversal.txt (assets/core_configs.py); Peter's UniqueHeroConfig has no kBeam item.

File (little endian): "TSBM0003", BeamWalkConfig (7 f32), the three type ids (u32), HeroSpeedConfig +0x20..+0x40
(9 f32: WalkRunStickThreshold, WalkSpeedMin/Max, RunSpeedMin/MaxMin/MaxMax, SprintSpeedMinMin/MinMax/MaxMin), the
ChargeJump type id (u32).
"""
import struct
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[3]
sys.path.insert(0, str(ROOT / "harness"))
import recording  # noqa: E402

HOOKS = {"pc_travcfg", "pc_tm6d0", "pc_bi_enter"}
CHARGE_JUMP_VTABLE = 0x5445520  # HeroStateBeamIdleChargeJump processor
ASSET = ROOT / "data/msm2/configs/core/traversal.txt"
SPEED_FIELDS = ["WalkRunStickThreshold", "WalkSpeedMin", "WalkSpeedMax", "RunSpeedMin", "RunSpeedMaxMin",
                "RunSpeedMaxMax", "SprintSpeedMinMin", "SprintSpeedMinMax", "SprintSpeedMaxMin"]


def beam_speeds():
    """kBeam SpeedData of SharedHeroConfig Motion.SpeedItemList; fails when Peter's UniqueHeroConfig has one."""
    sections, cur = {}, None
    for line in ASSET.read_text().splitlines():
        if line.startswith("### "):
            cur = line[4:].split()[0]
            sections[cur] = {}
        elif cur and " = " in line:
            key, rest = line.split(" = ", 1)
            sections[cur][key] = rest.split("\t")[0].strip('"')

    def item(sec, prefix):
        for key, v in sec.items():
            if key.startswith(prefix) and key.endswith("].SpeedType") and v == "kBeam":
                return key[:-len("SpeedType")]
        return None

    if item(sections["configs/hero/hero_uniqueheroconfig_peterparker.config"], "UniqueMotion.SpeedItemList["):
        raise SystemExit("Peter's UniqueHeroConfig has a kBeam speed item")
    shared = sections["configs/heroconfigshared/heroconfigshared.config"]
    base = item(shared, "Motion.SpeedItemList[")
    return [float(shared[f"{base}SpeedData.{f}"]) for f in SPEED_FIELDS]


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
        yield names[c.hook], c.phase, c.frame, d, rec.image_base


def main():
    out = Path(sys.argv[1])
    got = {}

    def same(key, value, where):
        if key in got and got[key] != value:
            raise SystemExit(f"{where}: {key} {value.hex()} differs from {got[key].hex()}")
        got[key] = value

    for s in sys.argv[2:]:
        src = Path(s) if Path(s).is_absolute() else ROOT / "data/recordings" / s
        for name, phase, frame, d, base in calls(src):
            where = f"{s} frame {frame}"
            if name == "pc_travcfg" and phase == 1:
                same("cfg", d["post cfg"][8:8 + 28], where)
            elif name == "pc_tm6d0" and phase == 0:
                same("ids", d["pre idmove"][:4] + d["pre ididle"][:4] + d["pre identer"][:4], where)
            elif name == "pc_bi_enter" and phase == 0:
                if struct.unpack_from("<Q", d["pre proc"])[0] - base == CHARGE_JUMP_VTABLE:
                    same("chargejump", d["pre data"][:4], where)
    missing = [k for k in ("cfg", "ids", "chargejump") if k not in got]
    if missing:
        raise SystemExit(f"no {', '.join(missing)} in the sessions")
    out.parent.mkdir(parents=True, exist_ok=True)
    speeds = beam_speeds()
    out.write_bytes(b"TSBM0003" + got["cfg"] + got["ids"] + struct.pack("<9f", *speeds) + got["chargejump"])
    cfg = struct.unpack("<7f", got["cfg"])
    print(f"{out}: BeamWalkConfig {', '.join(f'{v:g}' for v in cfg)}; type ids "
          f"{', '.join(f'{v:#x}' for v in struct.unpack('<3I', got['ids']))}; kBeam speeds "
          f"{', '.join(f'{v:g}' for v in speeds)}; ChargeJump type id {struct.unpack('<I', got['chargejump'])[0]:#x}")


if __name__ == "__main__":
    main()
