#!/usr/bin/env python3
"""GTA session for the engine-vehicle workstream: the gta-re recorder (TrevorSwingRE.asi) plus the TrevorSwing plugin.

  engine/tools/vehicle/session.py start    take the GTA_INSTANCE's lock (gtalock.py; recordings run on gta5b), install
                                           TrevorSwingRE.asi(+.ini), boot (Trevor downtown)
  engine/tools/vehicle/session.py stop     gta.sh stop, remove TrevorSwingRE.asi(+.ini), release the lock

Python use: `from session import re, gta` -> re("peek img+0x10 4") (recorder), gta("native PLAYER_PED_ID i") (plugin).
"""
import os
import subprocess
import sys
import time
from pathlib import Path

REPO = Path(__file__).resolve().parents[3]
OWNER = os.environ.get("GTA_OWNER", "engine-ambient")
HARNESS = REPO / "gta/harness"
ENV = dict(os.environ, GTA_OWNER=OWNER)
sys.path.insert(0, str(REPO / "gta-re"))
sys.path.insert(0, str(HARNESS))
import ctl  # noqa: E402
import gtactl  # noqa: E402

GTA = ctl.gtalock.GAME


def re(cmd, timeout=30):
    return ctl.send(*cmd.split(), timeout=timeout)


def gta(cmd, timeout=30):
    return gtactl.send(cmd, timeout)


def start():
    if subprocess.run([sys.executable, str(HARNESS / "gtalock.py"), "require"], env=ENV, capture_output=True).returncode != 0:
        subprocess.run([sys.executable, str(HARNESS / "gtalock.py"), "lock", OWNER], check=True)
    subprocess.run(["make", "-s", "-C", str(REPO / "gta-re/hook"), "install"], check=True)
    for f in ("in.txt", "out.txt"):
        (ctl.CTL / f).unlink(missing_ok=True)
    subprocess.run([sys.executable, str(HARNESS / "boot.py")], check=True, cwd=HARNESS, env=ENV)
    for _ in range(600):
        if (ctl.CTL / "out.txt").exists():
            break
        time.sleep(0.5)
    print("TrevorSwingRE:", re("base", timeout=60))


def stop():
    subprocess.run([sys.executable, str(HARNESS / "gtalock.py"), "require"], check=True, env=ENV)
    subprocess.run([str(HARNESS / "gta.sh"), "stop"], check=True, env=ENV)
    (GTA / "TrevorSwingRE.asi").unlink()
    (GTA / "TrevorSwingRE.ini").unlink()
    subprocess.run([sys.executable, str(HARNESS / "gtalock.py"), "unlock"], check=True)


if __name__ == "__main__":
    {"start": start, "stop": stop}[sys.argv[1]]()
