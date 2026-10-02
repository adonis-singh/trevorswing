#!/usr/bin/env python3
"""Charged-jump tuning snapshot for the GTA host (HostCharge, msm2host/charge.h).

  charge_tuning.py <out> <session> [<session> ...]   e.g. data/gta/tuning/charge.tscj testset/abilities_ground

HeroTraversalConfig ChargeJumpStandard (+0x1ce8) and ChargeJumpIndoors (+0x1d88), two HeroChargeJumpSetup of 0xa0
bytes, as the charge launch 0x1135770 reads them (hook cj_launch of harness/hook/specs/testset/abilities_charge_jump.spec,
dump `setups`). They must be the same in every call of every session.

File (little endian): "TSCJ0001", the 0x140 bytes.
"""
import struct
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[3]
sys.path.insert(0, str(ROOT / "harness"))
import recording  # noqa: E402


def main():
    out = Path(sys.argv[1])
    setups = None
    for s in sys.argv[2:]:
        src = Path(s) if Path(s).is_absolute() else ROOT / "data/recordings" / s
        rec = recording.load(src, {"cj_launch"})
        labels = {(h.id, d.id): (d.phase, d.label) for h in rec.hooks.values() for d in h.dumps}
        for c in rec.calls:
            if c.phase:
                continue
            d = {labels[(c.hook, x.id)][1]: x.data for x in c.dumps if x.ok}
            if setups is not None and d["setups"] != setups:
                raise SystemExit(f"{s} frame {c.frame}: setups differ from the first call")
            setups = d["setups"]
    if setups is None:
        raise SystemExit("no cj_launch calls in the sessions")
    out.parent.mkdir(parents=True, exist_ok=True)
    out.write_bytes(b"TSCJ0001" + setups)
    for name, base in (("standard", 0), ("indoors", 0xa0)):
        charge_time, min_charge = struct.unpack_from("<2f", setups, base + 8)
        vert_full = struct.unpack_from("<3f", setups, base + 0x28 + 8)
        horz_full = struct.unpack_from("<4f", setups, base + 0x70 + 8)
        print(f"{out}: {name} ChargeTime {charge_time:g} MinCharge {min_charge:g} VertFull {vert_full} "
              f"HorzFull {horz_full}")


if __name__ == "__main__":
    main()
