#!/usr/bin/env python3
"""engine-world's GTA recording session with the TrevorSwingRE hook DLL (gta-re/session.py's start/reset/stop under
the gta5 lock owner engine-world): loads frame, loco, phys, mover, clipeval and pedphys specs, records the locomotion
pads of gta-re/pads/testset as data/recordings/gta/ew_<pad>, runs engine/tools/gta_framewatch.py, stops the game.

  python3 engine/tools/gta_ew_session.py [pad ...]     (default: walk_stop run_stop sprint_stop turns terrain)
"""
import os
import subprocess
import sys
from pathlib import Path

REPO = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(REPO / "gta-re"))
sys.path.insert(0, str(REPO / "gta/harness"))
sys.path.insert(0, str(REPO / "engine/tools"))
import ctl  # noqa: E402
import gta_framewatch  # noqa: E402
import gtactl  # noqa: E402
import session  # noqa: E402

OWNER = "engine-world"
SPECS = ["frame", "loco", "phys", "mover", "clipeval", "pedphys"]
PADS = REPO / "gta-re/pads/testset"


def main():
    pads = sys.argv[1:] or ["walk_stop", "run_stop", "sprint_stop", "turns", "terrain"]
    session.OWNER = OWNER
    session.ENV = dict(os.environ, GTA_OWNER=OWNER)
    try:
        session.start(False)
        for s in SPECS:
            print(s, ctl.send("load", str(REPO / f"gta-re/hook/specs/{s}.spec")), flush=True)
        for n in pads:
            session.reset()
            setup = PADS / f"{n}.gtactl"
            if setup.exists():
                for line in setup.read_text().splitlines():
                    print(" ", line, "->", gtactl.send(line), flush=True)
            ctl.send("live", "0", "0", "0", "0", "0", "0", "0")
            ctl.send("wait_frames", "30")
            ctl.send("rec_start", f"ew_{n}")
            ctl.send("script", str(PADS / f"{n}.pad"))
            ctl.send("wait_script", timeout=600)
            print(n, ctl.send("rec_stop"), flush=True)
        session.reset()
        sys.argv = [sys.argv[0]]
        gta_framewatch.main()
    finally:
        session.stop()


if __name__ == "__main__":
    subprocess.run([sys.executable, str(REPO / "gta/harness/gtalock.py"), "lock", OWNER], check=True)
    main()
