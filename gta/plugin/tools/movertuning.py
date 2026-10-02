#!/usr/bin/env python3
"""Hero MoverStandard snapshot for the GTA host (msm2host/ported.cpp moverReset): the whole 0x780 mover from the
first landing-hook dump (fn_1455380 'mover', phase 1) in an MSM2 recording. HostMover overwrites the per-frame
fields; the snapshot supplies the hero's constants (settle rates +0x6f8..+0x708, turn, modes, +0x77c 0x8020).

  movertuning.py <out> <session>

File: "TSMV0001", then the 0x780 bytes.
"""
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[3]
sys.path.insert(0, str(ROOT / "harness"))
import recording  # noqa: E402

SIZE = 0x780


def main():
    out, session = Path(sys.argv[1]), Path(sys.argv[2])
    rec = recording.load(str(session if session.is_absolute() else ROOT / "data/recordings" / session),
                         hooks={"fn_1455380"})
    hook = next(h for h in rec.hooks.values() if h.name == "fn_1455380")
    ids = {d.id for d in hook.dumps if d.label == "mover" and d.phase == 1}
    for c in rec.calls:
        for d in c.dumps:
            if d.id in ids and d.ok and len(d.data) == SIZE:
                out.parent.mkdir(parents=True, exist_ok=True)
                out.write_bytes(b"TSMV0001" + d.data)
                print(f"{out}: frame {c.frame}, +0x77c {int.from_bytes(d.data[0x77c:0x780], 'little'):#x}")
                return
    sys.exit(f"no 0x780 fn_1455380 mover dump in {session}")


if __name__ == "__main__":
    main()
