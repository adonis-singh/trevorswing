#!/usr/bin/env python3
"""camera-port's GTA capture of the gameplay director's update for tse_camera_replay (docs/re-gta/camera.md): under
the lock of GTA_INSTANCE, boots GTA with the TrevorSwingRE hook, loads the frame and camera specs, puts Trevor
(invincible) at Legion Square, runs gta-re/pads/camera_probe.pad (right stick, then walking and running while
turning), saves six gameplay screenshots and, 400 frames in, records 30 frames of cam_input_query (cam_step_input,
the answer tse_camera_replay gives for another module's object) and captures one held cam_director call:
data/recordings/gta/cam_step (the
recording with the held call, pre.bin, post.bin at the call's return). Then it stops the game.

  python3 engine/tools/gta_camera_session.py <tse_camera_replay> --name cam_step_1003

Exit code 3 if another agent holds the lock.
"""
import argparse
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
RECORDINGS = REPO / "data/recordings/gta"


def main(replay, step):
    session.OWNER = OWNER
    session.ENV = dict(os.environ, GTA_OWNER=OWNER)
    try:
        session.start(False)
        for s in ("frame", "camera"):
            ctl.send("load", str(REPO / f"gta-re/hook/specs/{s}.spec"))
        session.reset()
        gtactl.send("god 1")
        ctl.send("wait_frames", "60")
        shots = step / "shots"
        shots.mkdir(parents=True, exist_ok=True)

        def shot(frame):
            subprocess.run([str(REPO / "gta/harness/gta.sh"), "shot", str(shots / f"{frame:04d}.png")],
                           check=True, env=session.ENV, timeout=30)

        shot(0)
        print("script", ctl.send("script", str(REPO / "gta-re/pads/camera_probe.pad")), flush=True)
        for frame in range(80, 401, 80):
            ctl.send("wait_frames", "80")
            shot(frame)
        ctl.send("rec_start", step.name + "_input")
        ctl.send("wait_frames", "30")
        print(step.name + "_input", ctl.send("rec_stop"), flush=True)
        gta_held_step.capture(step, "cam_director", replay)
        print("wait_script", ctl.send("wait_script", timeout=120), flush=True)
    finally:
        session.stop()


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("replay", type=Path)
    parser.add_argument("--name", default="cam_step")
    args = parser.parse_args()
    if Path(args.name).name != args.name:
        parser.error("--name must be a recording directory name")
    step = RECORDINGS / args.name
    if (step / "rec.bin").exists():
        parser.error(f"{step} already has a recording; choose a new --name")
    status = subprocess.run([sys.executable, str(REPO / "gta/harness/gtalock.py"), "status"],
                            check=True, capture_output=True, text=True).stdout
    if not status.startswith(f"held by {OWNER} "):
        if subprocess.run([sys.executable, str(REPO / "gta/harness/gtalock.py"), "lock", OWNER]).returncode != 0:
            sys.exit(3)
    main(args.replay.resolve(), step)
