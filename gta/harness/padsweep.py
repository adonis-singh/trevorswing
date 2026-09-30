#!/usr/bin/env python3
"""Injected pad value vs what GTA reports back (normal and unbound readers), for the left stick X, right
stick X and RT. Writes $TS_SESSION_DIR/padsweep.csv and prints it."""
import os
import time
from pathlib import Path

import gtactl

ROOT = Path(__file__).resolve().parents[2]
SDIR = Path(os.environ.get("TS_SESSION_DIR", ROOT / "data/gta/padsweep"))
send, parse = gtactl.send, gtactl.parse


def frames(n: int) -> None:
    start = int(parse(send("ping"))["frame"])
    while int(parse(send("ping"))["frame"]) < start + n:
        time.sleep(0.02)


def main() -> None:
    send("swing 0")
    rows = ["v,lx,ulx,rx,urx,rt,urt"]
    for i in range(-20, 21):
        v = i / 20
        send(f"pad lx={v} rx={v} rt={abs(v)}")
        frames(3)
        p = parse(send("padread"))
        rows.append(f"{v},{p['lx']},{p['ulx']},{p['rx']},{p['urx']},{p['rt']},{p['urt']}")
    send("pad off")
    (SDIR / "padsweep.csv").write_text("\n".join(rows) + "\n")
    print("\n".join(rows))


if __name__ == "__main__":
    main()
