#!/usr/bin/env python3
"""Peter's HeroMeleeConfig image for the GTA host's WAM pick (msm2host/wam.cpp): the object 0x10b7370([cache+0x178])
returns ([[[melee manager +0x48]+0x80]+0x48]+0x558), which the WAM context's +0x18 points at (the graph's nodes read
it: WAMStickInput +0x708, ...) and HeroWAMTargetPicker reads (ranges +0x58 / +0x80 / +0xf8 / +0x1c0, InputAccuracy
+0x718..+0x737). Taken from MSM2 recordings: bytes 0..0x71f from the graph runs' `cfg` dump of dev/wam-5 (hook
wam_eval, spec data/scratch/claude-wam/take/wam5.spec), bytes 0x718..0x737 from dev/wamtgt-3's rp_cfg `acc` dump
(spec data/scratch/claude-wam-targets/take/rp.spec); the overlap and wamtgt-3's ranges (`rng`, +0x58..+0x1e7) must
equal wam-5's. Every dump of a session must be the same bytes.

  wam_config.py <out>     e.g. data/gta/tuning/wam_meleecfg.bin (0x740 bytes)
"""
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[3]
sys.path.insert(0, str(ROOT / "harness"))
import recording  # noqa: E402


def dumps(session, hook, label):
    rec = recording.load(ROOT / "data/recordings" / session, {hook})
    hd = next(h for h in rec.hooks.values() if h.name == hook)
    ids = {d.id: d.label for d in hd.dumps}
    out = set()
    for c in rec.calls:
        for d in c.dumps:
            if ids.get(d.id) == label and d.ok:
                out.add(bytes(d.data))
    if len(out) != 1:
        raise SystemExit(f"{session} {hook} {label}: {len(out)} distinct dumps")
    return out.pop()


def main():
    out = Path(sys.argv[1])
    a = dumps("dev/wam-5", "wam_eval", "cfg")
    acc = dumps("dev/wamtgt-3", "rp_cfg", "acc")
    rng = dumps("dev/wamtgt-3", "rp_cfg", "rng")
    assert len(a) == 0x720 and len(acc) == 0x20 and len(rng) == 0x190
    if a[0x718:0x720] != acc[:8] or a[0x58:0x1e8] != rng:
        raise SystemExit("dev/wam-5 and dev/wamtgt-3 configs differ")
    img = a + acc[8:]
    assert len(img) == 0x738
    img += bytes(0x740 - len(img))
    out.write_bytes(img)
    print(f"{out}: {len(img)} bytes")


if __name__ == "__main__":
    main()
