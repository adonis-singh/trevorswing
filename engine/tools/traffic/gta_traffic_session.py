#!/usr/bin/env python3
"""engine-traffic's GTA recording session (gta-re/session.py start/reset/stop under the gta5 lock owner engine-traffic):
loads frame.spec, traffic_ai.spec and population.spec, teleports Trevor to Legion Square with the wanted level held at 0,
waits for the ambient population, records SECONDS of traffic with the pad neutral as data/recordings/gta/<name>, then
holds the main thread in the next recorded vehicle population call (the hook's hold), writes the game's memory there
(the hook's dump_memory, every other thread suspended: <name>/memory.bin, which tse_traffic_replay runs the calls on),
stops the recording, so the held call is the last one, releases it and stops the game.

  python3 engine/tools/traffic/gta_traffic_session.py <name> [seconds (90)]
"""
import os
import subprocess
import sys
from pathlib import Path

REPO = Path(__file__).resolve().parents[3]
sys.path.insert(0, str(REPO / "gta/harness"))
sys.path.insert(0, str(REPO / "gta-re"))
import session  # noqa: E402  (gta-re's; before ctl, which puts gta/harness and its session.py first on the path)
import ctl  # noqa: E402
import gtactl  # noqa: E402

OWNER = "engine-traffic"


def main(name, seconds):
    session.OWNER = OWNER
    session.ENV = dict(os.environ, GTA_OWNER=OWNER)
    try:
        subprocess.run([str(REPO / "gta/plugin/tools/build.sh")], check=True)
        session.start(False)
        for s in ("frame", "traffic_ai", "population"):
            print(s, ctl.send("load", str(REPO / f"gta-re/hook/specs/{s}.spec")), flush=True)
        print("maxwanted 0 ->", gtactl.send("maxwanted 0"), flush=True)
        session.reset()
        print("wanted 0 ->", gtactl.send("wanted 0"), flush=True)
        ctl.send("live", "0", "0", "0", "0", "0", "0", "0")
        ctl.send("wait_frames", "600", timeout=120)
        print("rec_start", ctl.send("rec_start", name), flush=True)
        ctl.send("wait_frames", str(30 * seconds), timeout=30 + 4 * seconds)
        print("hold", ctl.send("hold", "veh_population", timeout=60), flush=True)
        print("dump_memory", ctl.send("dump_memory", str(REPO / f"data/recordings/gta/{name}/memory.bin"), timeout=600),
              flush=True)
        print("rec_stop", ctl.send("rec_stop", timeout=300), flush=True)
        ctl.send("release")
        print("stats", ctl.send("stats"), flush=True)
    finally:
        session.stop()


if __name__ == "__main__":
    lock = [sys.executable, str(REPO / "gta/harness/gtalock.py")]
    if subprocess.run(lock + ["require"], env=dict(os.environ, GTA_OWNER=OWNER)).returncode != 0:
        subprocess.run(lock + ["lock", OWNER], check=True)
    main(sys.argv[1], int(sys.argv[2]) if len(sys.argv) > 2 else 90)
