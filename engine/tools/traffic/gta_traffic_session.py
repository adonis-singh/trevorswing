#!/usr/bin/env python3
"""engine-traffic's GTA recording session (gta-re/session.py start/reset/stop under the gta5 lock owner engine-traffic):
loads frame.spec and traffic.spec, teleports Trevor to Legion Square with the wanted level held at 0, waits for the
ambient population, records SECONDS of traffic with the pad neutral as data/recordings/gta/<name>, runs engine-ambient's
read-only engine/tools/weather_peek.py, stops the game.

  python3 engine/tools/traffic/gta_traffic_session.py <name> [seconds (90)]
"""
import os
import subprocess
import sys
from pathlib import Path

REPO = Path(__file__).resolve().parents[3]
sys.path.insert(0, str(REPO / "gta-re"))
sys.path.insert(0, str(REPO / "gta/harness"))
import ctl  # noqa: E402
import gtactl  # noqa: E402
import session  # noqa: E402

OWNER = "engine-traffic"


def main(name, seconds):
    session.OWNER = OWNER
    session.ENV = dict(os.environ, GTA_OWNER=OWNER)
    try:
        subprocess.run([str(REPO / "gta/plugin/tools/build.sh")], check=True)
        session.start(False)
        for s in ("frame", "traffic"):
            print(s, ctl.send("load", str(REPO / f"gta-re/hook/specs/{s}.spec")), flush=True)
        print("maxwanted 0 ->", gtactl.send("maxwanted 0"), flush=True)
        session.reset()
        print("wanted 0 ->", gtactl.send("wanted 0"), flush=True)
        ctl.send("live", "0", "0", "0", "0", "0", "0", "0")
        ctl.send("wait_frames", "600", timeout=120)
        print("rec_start", ctl.send("rec_start", name), flush=True)
        ctl.send("wait_frames", str(30 * seconds), timeout=30 + 4 * seconds)
        print("rec_stop", ctl.send("rec_stop", timeout=300), flush=True)
        print("stats", ctl.send("stats"), flush=True)
        subprocess.run([sys.executable, str(REPO / "engine/tools/weather_peek.py")], check=True)
    finally:
        session.stop()


if __name__ == "__main__":
    subprocess.run([sys.executable, str(REPO / "gta/harness/gtalock.py"), "lock", OWNER], check=True)
    main(sys.argv[1], int(sys.argv[2]) if len(sys.argv) > 2 else 90)
