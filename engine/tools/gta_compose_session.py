#!/usr/bin/env python3
"""anim-blend's GTA capture of the player's motion-tree compose job for tse_compose_held: under the lock of
GTA_INSTANCE, boots GTA with the TrevorSwingRE hook, loads the frame and compose specs, puts Trevor (invincible) at
Legion Square, runs gta-re/pads/loco_basic.pad and captures one held ab_job call standing, walking and running:
data/recordings/gta/compose_{idle,walk,run} (the recording with the held call, pre.bin, post.bin at the call's
return). Then it stops the game.

  python3 engine/tools/gta_compose_session.py <tse_compose_held>

Exit code 3 if another agent holds the lock.
"""
import os
import subprocess
import sys
from pathlib import Path

REPO = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(REPO / "gta/harness"))
sys.path.insert(0, str(REPO / "gta-re"))
sys.path.insert(0, str(REPO / "engine/tools"))
import session  # noqa: E402  (gta-re/session.py; ctl puts gta/harness, which has its own session.py, first)
import ctl  # noqa: E402
import gta_held_step  # noqa: E402
import gtactl  # noqa: E402

OWNER = "anim-blend"
# frames to wait before each capture, from the pad's start: idle 0-90, half stick 90-210, walk 210-360, run 360-510
CAPTURES = (("compose_idle", 60), ("compose_walk", 220), ("compose_run", 140))


def main(replay):
    session.OWNER = OWNER
    session.ENV = dict(os.environ, GTA_OWNER=OWNER)
    try:
        session.start(False)
        for s in ("frame", "compose"):
            ctl.send("load", str(REPO / f"gta-re/hook/specs/{s}.spec"))
        session.reset()
        gtactl.send("god 1")
        ctl.send("wait_frames", "60")
        print("script", ctl.send("script", str(REPO / "gta-re/pads/loco_basic.pad")), flush=True)
        for name, frames in CAPTURES:
            ctl.send("wait_frames", str(frames))
            gta_held_step.capture(REPO / "data/recordings/gta" / name, "ab_job", replay)
        print("wait_script", ctl.send("wait_script", timeout=120), flush=True)
    finally:
        session.stop()


if __name__ == "__main__":
    if subprocess.run([sys.executable, str(REPO / "gta/harness/gtalock.py"), "lock", OWNER]).returncode != 0:
        sys.exit(3)
    main(Path(sys.argv[1]).resolve())
