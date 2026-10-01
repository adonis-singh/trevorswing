#!/usr/bin/env python3
"""Free-run targeting tuning snapshot for the GTA host (HostFreeRun, msm2host/freerun.h).

  freerun_tuning.py <out> <session> [<session> ...]   e.g. data/gta/tuning/freerun.tsfr dev/free-run-3

The free-run blocks of HeroTraversalConfig (0x107da50 +0x30 outdoors, +0x158 indoors, FreeRunConfig 0x128 bytes)
as 0x10a06c0 reads them, from recordings made with harness/hook/specs/testset/free_run.spec (hook fr_travcfg). They
must be the same in every call of every session. Los Santos has no FreeRunConfigOverrideVolume, so a session where
the hero stood in one (fr_ovvol returned a volume) is refused.

File (little endian): "TSFR0001", the outdoor block, the indoor block (each with its leading pointer zeroed).
"""
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[3]
sys.path.insert(0, str(ROOT / "harness"))
import recording  # noqa: E402

SIZE = 0x128


def main():
    out = Path(sys.argv[1])
    blocks = None
    n = 0
    for s in sys.argv[2:]:
        src = Path(s) if Path(s).is_absolute() else ROOT / "data/recordings" / s
        rec = recording.load(src, {"fr_travcfg", "fr_ovvol"})
        names = {h.id: h.name for h in rec.hooks.values()}
        labels = {(h.id, d.id): d.label for h in rec.hooks.values() for d in h.dumps}
        for c in rec.calls:
            if c.phase != 1:
                continue
            d = {labels[(c.hook, x.id)]: x.data for x in c.dumps if x.ok}
            if names[c.hook] == "fr_ovvol":
                if "ov" in d:
                    raise SystemExit(f"{s} frame {c.frame}: the hero is in a FreeRunConfigOverrideVolume")
                continue
            b = tuple(bytes(8) + d[k][8:SIZE] for k in ("cfg", "cfgin"))
            if len(b[0]) != SIZE or len(b[1]) != SIZE:
                raise SystemExit(f"{s} frame {c.frame}: short config dump")
            if blocks is not None and b != blocks:
                raise SystemExit(f"{s} frame {c.frame}: free-run config differs from the first read")
            blocks = b
            n += 1
    if blocks is None:
        raise SystemExit("no fr_travcfg reads in the sessions")
    out.write_bytes(b"TSFR0001" + blocks[0] + blocks[1])
    print(f"{out}: {n} config reads, indoor block {'equal to' if blocks[0] == blocks[1] else 'differs from'} outdoor")


if __name__ == "__main__":
    main()
