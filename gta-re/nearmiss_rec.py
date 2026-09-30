#!/usr/bin/env python3
"""Record Trevor's reaction to a car passing close by, for the near-miss speech study.

  gta-re/nearmiss_rec.py <lateral_m> [...]

Needs a running gta-re session with the frame, speech and nearmiss specs loaded. Per lateral distance: Trevor
stands at the road node nearest Legion Square offset sideways by lateral_m, a driverless car is spawned 30 m up the
road and pushed to 20 m/s along it (SET_VEHICLE_FORWARD_SPEED), 5 s are recorded, the car is deleted. Sessions
land in data/recordings/gta/nearmiss_<lateral>m.
"""
import math
import subprocess
import sys
from pathlib import Path

REPO = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(REPO / "gta-re"))
sys.path.insert(0, str(REPO / "gta/harness"))
import ctl  # noqa: E402
import gtactl  # noqa: E402

NODE = (142.25, -924.25, 29.0625)
HEADING = 340.769
SPEED = 20.0


def main():
    fwd = (-math.sin(math.radians(HEADING)), math.cos(math.radians(HEADING)))
    right = (fwd[1], -fwd[0])
    for lat in (float(a) for a in sys.argv[1:]):
        subprocess.run([sys.executable, str(REPO / "gta-re/session.py"), "reset"], check=True, capture_output=True)
        gtactl.send("god 1")
        px, py = NODE[0] + right[0] * lat, NODE[1] + right[1] * lat
        gtactl.send(f"tp {px} {py} {NODE[2] + 1.0} {HEADING + 90}", 60)
        ctl.send("wait_frames", "60")
        cx, cy = NODE[0] - fwd[0] * 30, NODE[1] - fwd[1] * 30
        veh = int(gtactl.send(f"spawn_vehicle sultan {cx} {cy} {NODE[2] + 0.5} {HEADING}", 60).split("=")[1])
        ctl.send("wait_frames", "30")
        name = f"nearmiss_{lat:g}m"
        ctl.send("rec_start", name)
        gtactl.send(f"native SET_VEHICLE_FORWARD_SPEED v i:{veh} f:{SPEED}")
        ctl.send("wait_frames", "300", timeout=120)
        print(name, ctl.send("rec_stop"), gtactl.send(f"entity {veh}")[:100], flush=True)
        gtactl.send(f"delete {veh}")
    gtactl.send("god 0")


if __name__ == "__main__":
    main()
