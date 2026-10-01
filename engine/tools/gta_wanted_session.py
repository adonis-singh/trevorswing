#!/usr/bin/env python3
"""engine-ambient's GTA recording session for CWanted (gta-re/hook/specs/wanted.spec, docs/re-gta/wanted.md): under
the gta5 lock, boots GTA with the TrevorSwingRE hook, loads the frame and wanted specs and records, from Legion
Square with the player invincible:

  wanted_run1   1 star, sprinting in curves (gta-re/pads/wanted/run_curves.pad)
  wanted_run3   3 stars, the same pad
  wanted_still  2 stars standing for 30 s, then the level cleared, 5 s more
  wanted_crime  no stars, REPORT_CRIME twice, then the run pad
  wanted_shoot  no stars, a pistol fired 16 times among the pedestrians, then 25 s standing (gta-re/pads/wanted/shoot.pad)

into data/recordings/gta/<name>, then stops the game. Before the recordings it runs engine/tools/audio_peek.py.
Exit code 3 if another agent holds the lock.

  python3 engine/tools/gta_wanted_session.py [name ...]
"""
import os
import subprocess
import sys
from pathlib import Path

REPO = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(REPO / "gta/harness"))
sys.path.insert(0, str(REPO / "gta-re"))
import ctl  # noqa: E402
import gtactl  # noqa: E402
import session  # noqa: E402

OWNER = "engine-ambient"
SPECS = ["frame", "wanted"]
RUN = REPO / "gta-re/pads/wanted/run_curves.pad"
SHOOT = REPO / "gta-re/pads/wanted/shoot.pad"


def run_pad():
    ctl.send("script", str(RUN))
    ctl.send("wait_script", timeout=600)


def still():
    ctl.send("wait_frames", "1800", timeout=120)
    print("  wanted 0 ->", gtactl.send("wanted 0"), flush=True)
    ctl.send("wait_frames", "300", timeout=60)


def crime():
    for _ in range(2):
        print("  PLAYER_ID ->", gtactl.send("native PLAYER_ID i"), flush=True)
        print("  REPORT_CRIME ->", gtactl.send("native REPORT_CRIME v l: i:8 i:0"), flush=True)
        ctl.send("wait_frames", "120", timeout=60)
    run_pad()


def shoot():
    print("  PLAYER_PED_ID ->", gtactl.send("native PLAYER_PED_ID i"), flush=True)
    print("  GIVE_WEAPON_TO_PED ->", gtactl.send("native GIVE_WEAPON_TO_PED v l: u:453432689 i:250 b:0 b:1"), flush=True)
    ctl.send("script", str(SHOOT))
    ctl.send("wait_script", timeout=600)


SCENARIOS = {"wanted_run1": (1, run_pad), "wanted_run3": (3, run_pad), "wanted_still": (2, still),
             "wanted_crime": (0, crime), "wanted_shoot": (0, shoot)}


def main():
    names = sys.argv[1:] or list(SCENARIOS)
    session.OWNER = OWNER
    session.ENV = dict(os.environ, GTA_OWNER=OWNER)
    try:
        # the plugin from HEAD, built while this session holds the gta5 lock (no game has the DLL loaded)
        subprocess.run([str(REPO / "gta/plugin/tools/build.sh")], check=True)
        session.start(False)
        for s in SPECS:
            print(s, ctl.send("load", str(REPO / f"gta-re/hook/specs/{s}.spec")), flush=True)
        subprocess.run([sys.executable, str(REPO / "engine/tools/audio_peek.py")], check=True)
        print("god 1 ->", gtactl.send("god 1"), flush=True)
        print("maxwanted 5 ->", gtactl.send("maxwanted 5"), flush=True)
        for n in names:
            level, body = SCENARIOS[n]
            session.reset()
            print(n, "wanted 0 ->", gtactl.send("wanted 0"), flush=True)
            ctl.send("live", "0", "0", "0", "0", "0", "0", "0")
            ctl.send("wait_frames", "30")
            ctl.send("rec_start", n)
            if level:
                print(f"  wanted {level} ->", gtactl.send(f"wanted {level}"), flush=True)
            body()
            print(n, ctl.send("rec_stop"), "state:", gtactl.send("state"), flush=True)
        print("wanted 0 ->", gtactl.send("wanted 0"), flush=True)
    finally:
        session.stop()


if __name__ == "__main__":
    lock = subprocess.run([sys.executable, str(REPO / "gta/harness/gtalock.py"), "lock", OWNER])
    if lock.returncode != 0:
        sys.exit(3)
    main()
