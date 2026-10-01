#!/usr/bin/env python3
"""camera-port's GTA capture of the gameplay director's update for tse_camera_replay (docs/re-gta/camera.md): under
the lock of GTA_INSTANCE, boots GTA with the TrevorSwingRE hook, loads the frame and camera specs, puts Trevor
(invincible) at Legion Square, runs gta-re/pads/camera_probe.pad (right stick, then walking and running while
turning) and, 400 frames in, records 30 frames of cam_input_query (cam_step_input, the answer tse_camera_replay
gives for another module's object) and captures one held cam_director call: data/recordings/gta/cam_step (the
recording with the held call, pre.bin, post.bin at the call's return). Then it stops the game.

  python3 engine/tools/gta_camera_session.py <tse_camera_replay>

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

OWNER = "camera-port"
STEP = REPO / "data/recordings/gta/cam_step"


def main(replay):
    session.OWNER = OWNER
    session.ENV = dict(os.environ, GTA_OWNER=OWNER)
    try:
        session.start(False)
        for s in ("frame", "camera"):
            ctl.send("load", str(REPO / f"gta-re/hook/specs/{s}.spec"))
        session.reset()
        gtactl.send("god 1")
        ctl.send("wait_frames", "60")
        print("script", ctl.send("script", str(REPO / "gta-re/pads/camera_probe.pad")), flush=True)
        ctl.send("wait_frames", "400")
        ctl.send("rec_start", STEP.name + "_input")
        ctl.send("wait_frames", "30")
        print(STEP.name + "_input", ctl.send("rec_stop"), flush=True)
        gta_held_step.capture(STEP, "cam_director", replay)
        print("wait_script", ctl.send("wait_script", timeout=120), flush=True)
    finally:
        session.stop()


if __name__ == "__main__":
    if subprocess.run([sys.executable, str(REPO / "gta/harness/gtalock.py"), "lock", OWNER]).returncode != 0:
        sys.exit(3)
    main(Path(sys.argv[1]).resolve())
