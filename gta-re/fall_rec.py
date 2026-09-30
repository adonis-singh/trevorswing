#!/usr/bin/env python3
"""Record Trevor dropped from set heights over Legion Square, for the fall speech and landing study.

  gta-re/fall_rec.py [--mortal] <height_m> [...]

Needs a running gta-re session. Loads frame, loco and speech specs when no hooks are installed. Per height: reset to Legion
Square, rec_start fall_<h>m[_mortal], teleport to (x, y, z + h) through the gta plugin, record until landed
plus 4 s, rec_stop. Invincible unless --mortal. Sessions land in data/recordings/gta/fall_*.
"""
import math
import subprocess
import sys
from pathlib import Path

REPO = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(REPO / "gta-re"))
sys.path.insert(0, str(REPO / "gta/harness"))
import boot  # noqa: E402
import ctl  # noqa: E402
import gtactl  # noqa: E402

SPECS = ["frame", "loco", "speech", "fall"]


def main():
    args = sys.argv[1:]
    mortal = "--mortal" in args
    heights = [float(a) for a in args if a != "--mortal"]
    if " | " not in ctl.send("stats"):
        for s in SPECS:
            ctl.send("load", str(REPO / f"gta-re/hook/specs/{s}.spec"))
    x, y, z, h = boot.LOCATIONS["legion"]
    for hgt in heights:
        subprocess.run([sys.executable, str(REPO / "gta-re/session.py"), "reset"], check=True, capture_output=True)
        gtactl.send(f"god {0 if mortal else 1}")
        gtactl.send("ragdoll 1")
        ctl.send("wait_frames", "60")
        name = f"fall_{hgt:g}m" + ("_mortal" if mortal else "")
        ctl.send("rec_start", name)
        ctl.send("wait_frames", "30")
        print(gtactl.send(f"tp {x} {y} {z + hgt} {h}", 60)[:80], flush=True)
        ctl.send("wait_frames", str(int(60 * (math.sqrt(2 * hgt / 9.81) * 1.3 + 5))), timeout=120)
        print(name, ctl.send("rec_stop"), gtactl.send("state")[:160], flush=True)
    gtactl.send("god 0")


if __name__ == "__main__":
    main()
