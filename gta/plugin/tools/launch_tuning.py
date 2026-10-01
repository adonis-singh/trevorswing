#!/usr/bin/env python3
"""Point launch tuning snapshot for the GTA host (HostLaunch, msm2host/launch.h), taken from MSM2 recordings made
with the launch spec (pl_*, pe_enter hooks). Each item is the first found over the sessions in the order given.

  launch_tuning.py <out> <session> [<session> ...]      e.g. data/gta/tuning/launch.tpl dev/launch-sets-1

File (little endian): "TSPL0003", HeroPointLaunchConfig 0xf8 (pl_obstacle r14), u32 global byte 0x9e8329
(ObstacleAdjust enable), then the hero config's exit data sets by ApplyMode (+8: 0 kDefault, 1 kIndoor,
2 kOutdoor, 3 kAutoVault, 4 kPerchToPerch; from the getters' returns and pl_set_elem, every array element the
getters 0x107c920 / 0x107d6a0 / 0x107ddf0 visit): u32 present, PointLaunchExitDataSet 0x130, momentum array 0x180
(zero when absent); the driver at its first OnEnter 0x13a5300 (0x3b0, pl_enter) and the processor at its first
OnEnter 0x1399e70 (0x540, pe_enter).
"""
import struct
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[3]
sys.path.insert(0, str(ROOT / "harness"))
import recording  # noqa: E402

SETS = {"pl_set_default", "pl_set_3a5", "pl_set_3a9", "pl_set_elem"}
HOOKS = {"pl_obstacle", "pl_enter", "pe_enter"} | SETS
MODES = 5


def scan(session, out):
    rec = recording.load(ROOT / "data/recordings" / session, HOOKS)
    names = {h.id: h.name for h in rec.hooks.values()}
    labels = {(h.id, d.id): (d.phase, d.label) for h in rec.hooks.values() for d in h.dumps}
    for c in rec.calls:
        name = names[c.hook]
        d = {}
        for x in c.dumps:
            if x.ok:
                d[labels[(c.hook, x.id)][1]] = x.data
        if c.phase == 0:
            if name == "pl_obstacle" and "plcfg" not in out:
                out["plcfg"] = d["plcfg"]
                out["obstacle"] = d["flag"][0]
            elif name == "pl_enter" and "drv" not in out:
                out["drv"] = d["drv"]
            elif name == "pe_enter" and "proc" not in out:
                out["proc"] = d["proc"]
        elif name in SETS and "set" in d:
            mode = struct.unpack_from("<I", d["set"], 8)[0]
            if mode >= MODES:
                raise SystemExit(f"{session}: {name} set with ApplyMode {mode}")
            out.setdefault(("set", mode), (d["set"], d.get("mom", b"")))


def main():
    if len(sys.argv) < 3:
        raise SystemExit(__doc__)
    out = {}
    for s in sys.argv[2:]:
        scan(s, out)
    for k in ("plcfg", "drv", "proc"):
        if k not in out:
            raise SystemExit(f"no {k} in {sys.argv[2:]}")
    b = bytearray(b"TSPL0003")
    b += out["plcfg"][:0xf8]
    b += struct.pack("<I", out["obstacle"])
    for mode in range(MODES):
        if ("set", mode) in out:
            st, mom = out[("set", mode)]
            b += struct.pack("<I", 1) + st[:0x130] + mom[:0x180].ljust(0x180, b"\0")
        else:
            b += struct.pack("<I", 0) + bytes(0x130 + 0x180)
    b += out["drv"][:0x3b0] + out["proc"][:0x540]
    Path(sys.argv[1]).parent.mkdir(parents=True, exist_ok=True)
    Path(sys.argv[1]).write_bytes(bytes(b))
    print(f"{sys.argv[1]}: {len(b)} bytes, ApplyModes {[m for m in range(MODES) if ('set', m) in out]}")


if __name__ == "__main__":
    main()
