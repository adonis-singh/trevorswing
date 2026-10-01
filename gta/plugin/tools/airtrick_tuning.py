#!/usr/bin/env python3
"""Air trick (HeroStateAirTrick2) tuning snapshot for the GTA host (HostAirTrick, msm2host/airtrick.h), taken from MSM2
recordings made with harness/hook/specs/testset/abilities_air_tricks.spec. Each item is the first one found over the
sessions in the order given.

  airtrick_tuning.py <out> <session> [<session> ...]   e.g. data/gta/tuning/air_tricks.tstrick testset.new/air_tricks

File (little endian): "TSTRICK1", HeroTrickConfig (processor +0x4c0, 0x4b0 bytes, the clip name hashes of
configs/hero/hero_trickconfig_<hero>.config), the HeroStateAirTrick2 transition data type id .data 0xb242f8c (u32).
"""
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[3]
sys.path.insert(0, str(ROOT / "harness"))
import recording  # noqa: E402

HOOKS = {"at_tm", "at_chain"}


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
            def take(key, label, size):
                if key not in found and label in d:
                    found[key] = d[label][:size]
            if name == "at_chain" and phase == 0:
                take("cfg", "pre cfg", 0x4b0)
            elif name == "at_tm" and phase == 0:
                take("tid", "pre tid", 4)
    need = ["cfg", "tid"]
    missing = [k for k in need if k not in found]
    if missing:
        raise SystemExit(f"not in the sessions: {missing}")
    b = bytearray(b"TSTRICK1")
    for k in need:
        b += found[k]
    out.parent.mkdir(parents=True, exist_ok=True)
    out.write_bytes(bytes(b))
    print(f"wrote {out}: {len(b)} bytes")


if __name__ == "__main__":
    main()
