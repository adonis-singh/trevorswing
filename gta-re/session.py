#!/usr/bin/env python3
"""GTA session for the gta-re workstream through gta/harness (lock: gta/harness/gtalock.py).

  gta-re/session.py start [--menu]   take the lock, install TrevorSwingRE.asi(+.ini) into the game folder,
                                     boot with gta/harness/boot.py (Trevor downtown) or, with --menu, only
                                     gta.sh start (landing page; enough for dumps)
  gta-re/session.py reset            teleport Trevor back to the boot spot (Legion Square) and snap the camera behind him
  gta-re/session.py stop             gta/harness/gta.sh stop, remove TrevorSwingRE.asi, release the lock

The .asi is only in the game folder during gta-re sessions, so other workstreams' games never load it. GTA_INSTANCE
(gta/harness/gtalock.py) picks the game: gta5 (default) or gta5b.
"""
import os
import subprocess
import time
import sys
from pathlib import Path

REPO = Path(__file__).resolve().parents[1]
OWNER = "gta-re"
HARNESS = REPO / "gta/harness"
ENV = dict(os.environ, GTA_OWNER=OWNER)
sys.path.insert(0, str(Path(__file__).resolve().parent))
import ctl  # noqa: E402

GTA = ctl.gtalock.GAME


def start(menu):
    status = subprocess.run([sys.executable, str(HARNESS / "gtalock.py"), "status"], check=True,
                            capture_output=True, text=True).stdout
    if not status.startswith(f"held by {OWNER} "):
        subprocess.run([sys.executable, str(HARNESS / "gtalock.py"), "lock", OWNER], check=True)
    subprocess.run(["make", "-s", "-C", str(REPO / "gta-re/hook"), "install"], check=True)
    for f in ("in.txt", "out.txt"):
        (ctl.CTL / f).unlink(missing_ok=True)
    if menu:
        subprocess.run([str(HARNESS / "gta.sh"), "start"], check=True, env=ENV)
    else:
        subprocess.run([sys.executable, str(HARNESS / "boot.py")], check=True, cwd=HARNESS, env=ENV)
    for _ in range(600):
        if (ctl.CTL / "out.txt").exists():
            break
        time.sleep(0.5)
    print("TrevorSwingRE:", ctl.send("base", timeout=60))


def reset():
    sys.path.insert(0, str(HARNESS))
    import boot
    import gtactl
    # Sessions must not inherit a weapon or a movement clip set (a second boot starts Trevor drunk,
    # move_m@drunk@moderatedrunk): the motion task sends network flags and clip set bindings only when they change,
    # so a recording cannot show state set before it starts.
    gtactl.send("native PLAYER_PED_ID i")
    print(gtactl.send("native REMOVE_ALL_PED_WEAPONS v l: b:1"))
    gtactl.send("native PLAYER_PED_ID i")
    print(gtactl.send("native RESET_PED_MOVEMENT_CLIPSET v l: f:0"))
    x, y, z, h = boot.LOCATIONS["legion"]
    print(gtactl.send(f"tp {x} {y} {z} {h}", 60))
    gtactl.send("native SET_GAMEPLAY_CAM_RELATIVE_HEADING v f:0")
    gtactl.send("native SET_GAMEPLAY_CAM_RELATIVE_PITCH v f:0 f:1")
    time.sleep(2)
    print(gtactl.send("state"))


def stop():
    subprocess.run([sys.executable, str(HARNESS / "gtalock.py"), "require"], check=True, env=ENV)
    subprocess.run([str(HARNESS / "gta.sh"), "stop"], check=True, env=ENV)
    (GTA / "TrevorSwingRE.asi").unlink()
    (GTA / "TrevorSwingRE.ini").unlink()
    subprocess.run([sys.executable, str(HARNESS / "gtalock.py"), "unlock"], check=True)


if __name__ == "__main__":
    {"start": lambda: start("--menu" in sys.argv), "reset": reset, "stop": stop}[sys.argv[1]]()
