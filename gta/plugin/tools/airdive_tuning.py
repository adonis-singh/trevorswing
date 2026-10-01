#!/usr/bin/env python3
"""Swing-fail dive (HeroStateAirDive) tuning snapshot for the GTA host (AirDriver, msm2host/air.h), taken from MSM2
recordings made with harness/hook/specs/testset/abilities_dive.spec. Each item is the first one found over the
sessions in the order given.

  airdive_tuning.py <out> <session> [<session> ...]   e.g. data/gta/tuning/high_swings.tad testset/high_swings

File (little endian): "TSDIVE01", HeroTraversalConfig SwingFailDiveData +0x7b0 (0x10), the AirDive request type id
.data 0xb24286c (u32), the Air_ToDive early-transition event time HeroStateAirDiveLocal +0x144 after OnEnter (f32).
"""
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[3]
sys.path.insert(0, str(ROOT / "harness"))
import recording  # noqa: E402

HOOKS = {"dv_tm_airdive", "dv_airdive_enter"}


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
            def take(key, label, start, size):
                if key not in found and label in d:
                    found[key] = d[label][start:start + size]
            if name == "dv_tm_airdive" and phase == 0:
                take("cfg", "pre cfg", 0, 0x10)
                take("w0", "pre w0", 0, 4)
            elif name == "dv_airdive_enter" and phase == 1:
                take("exit", "post drv", 0x144, 4)
    need = ["cfg", "w0", "exit"]
    missing = [k for k in need if k not in found]
    if missing:
        raise SystemExit(f"not in the sessions: {missing}")
    b = bytearray(b"TSDIVE01")
    for k in need:
        b += found[k]
    out.parent.mkdir(parents=True, exist_ok=True)
    out.write_bytes(bytes(b))
    print(f"wrote {out}: {len(b)} bytes")


if __name__ == "__main__":
    main()
