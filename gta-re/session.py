#!/usr/bin/env python3
"""GTA session for the gta-re workstream through gta/harness (lock: gta/harness/gtalock.py).

  gta-re/session.py start [--menu]   take the gta5 lock, install TrevorSwingRE.asi(+.ini) into the game folder,
                                     boot with gta/harness/boot.py (Trevor downtown) or, with --menu, only
                                     gta.sh start (landing page; enough for dumps)
  gta-re/session.py stop             gta/harness/gta.sh stop, remove TrevorSwingRE.asi, release the lock

The .asi is only in the game folder during gta-re sessions, so other workstreams' games never load it.
"""
import os
import subprocess
import sys
import time
from pathlib import Path

REPO = Path(__file__).resolve().parents[1]
OWNER = "gta-re"
HARNESS = REPO / "gta/harness"
GTA = Path.home() / "Games/GTAV"
ENV = dict(os.environ, GTA_OWNER=OWNER)
sys.path.insert(0, str(Path(__file__).resolve().parent))
import ctl  # noqa: E402


def start(menu):
    subprocess.run([sys.executable, str(HARNESS / "gtalock.py"), "lock", OWNER], check=True)
    subprocess.run(["make", "-s", "-C", str(REPO / "gta-re/hook"), "install"], check=True)
    if menu:
        subprocess.run([str(HARNESS / "gta.sh"), "start"], check=True, env=ENV)
    else:
        subprocess.run([sys.executable, str(HARNESS / "boot.py")], check=True, cwd=HARNESS, env=ENV)
    for _ in range(300):
        try:
            print("TrevorSwingRE:", ctl.send("base"))
            return
        except OSError:
            time.sleep(0.5)
    raise SystemExit("TrevorSwingRE control server did not answer")


def stop():
    subprocess.run([str(HARNESS / "gta.sh"), "stop"], check=True, env=ENV)
    (GTA / "TrevorSwingRE.asi").unlink()
    (GTA / "TrevorSwingRE.ini").unlink()
    subprocess.run([sys.executable, str(HARNESS / "gtalock.py"), "unlock"], check=True)


if __name__ == "__main__":
    if sys.argv[1] == "start":
        start("--menu" in sys.argv)
    else:
        stop()
