#!/usr/bin/env python3
"""Find the call that gives the gameplay camera back after a bad Trevor switch scene.

Some character-wheel switch scenes (Vanilla Unicorn 131,-1296; 488,-1342) leave a scene camera rendering after the
switch and the teleport (IS_GAMEPLAY_CAM_RENDERING 0). Boots until boot.py's camera check fails (at most --boots
times), records the switch/cutscene/camera state, then tries each remedy in turn and checks the camera after it.
Holds the gta5 lock itself: python3 switch_probe.py  (GTA_OWNER=gta). Writes data/gta/sessions/switchprobe-*/.
"""
import argparse
import json
import os
import subprocess
import sys
import time
from pathlib import Path

import boot
import gtactl
import gtalock

ROOT = Path(__file__).resolve().parents[2]

STATE = [
    ("gameplay_cam_rendering", "IS_GAMEPLAY_CAM_RENDERING b"),
    ("rendering_cam", "GET_RENDERING_CAM i"),
    ("switch_in_progress", "IS_PLAYER_SWITCH_IN_PROGRESS b"),
    ("switch_state", "GET_PLAYER_SWITCH_STATE i"),
    ("cutscene_playing", "IS_CUTSCENE_PLAYING b"),
    ("cutscene_active", "IS_CUTSCENE_ACTIVE b"),
    ("faded_out", "IS_SCREEN_FADED_OUT b"),
    ("player_control", "IS_PLAYER_CONTROL_ON b i:0"),
    ("cinematic_rendering", "IS_CINEMATIC_CAM_RENDERING b"),
    ("gameplay_cam", "GET_GAMEPLAY_CAM_COORD v3"),
    ("final_cam", "GET_FINAL_RENDERED_CAM_COORD v3"),
]


def hold_key(key: str, seconds: float) -> None:
    boot.sh("keydown", key)
    time.sleep(seconds)
    boot.sh("keyup", key)


REMEDIES = [
    ("walk_w_2s", lambda: hold_key("w", 2.0)),
    ("render_script_cams_off", lambda: gtactl.send("native RENDER_SCRIPT_CAMS v b:0 b:0 i:0 b:1 b:0 i:0")),
    ("destroy_all_cams", lambda: gtactl.send("native DESTROY_ALL_CAMS v b:1")),
    ("stop_cutscene", lambda: gtactl.send("native STOP_CUTSCENE_IMMEDIATELY v")),
    ("stop_player_switch", lambda: gtactl.send("native STOP_PLAYER_SWITCH v")),
    ("clear_tasks_now", lambda: gtactl.send(f"native CLEAR_PED_TASKS_IMMEDIATELY v i:{ped()}")),
]


def ped() -> int:
    return int(gtactl.send("native PLAYER_PED_ID i"))


def state() -> dict[str, str]:
    return {k: gtactl.send(f"native {cmd}") for k, cmd in STATE}


def main() -> None:
    ap = argparse.ArgumentParser()
    ap.add_argument("--boots", type=int, default=5)
    a = ap.parse_args()
    os.environ["GTA_OWNER"] = "gta"
    if not gtalock.try_lock("gta"):
        sys.exit(3)
    sdir = ROOT / "data" / "gta" / "sessions" / f"switchprobe-{time.strftime('%Y%m%d-%H%M%S')}"
    sdir.mkdir(parents=True)
    out = {"boots": []}
    try:
        for i in range(a.boots):
            rec = {}
            out["boots"].append(rec)
            try:
                boot.boot("legion", str(sdir / f"boot{i}.png"))
                rec["bad"] = False
                rec["state"] = state()
                print(f"boot {i}: camera fine {rec['state']}", flush=True)
            except RuntimeError as e:
                rec["bad"] = True
                rec["error"] = str(e)
                rec["state"] = state()
                print(f"boot {i}: BAD {rec['state']}", flush=True)
                rec["remedies"] = []
                for name, fn in REMEDIES:
                    fn()
                    time.sleep(1.5)
                    st = state()
                    boot.sh("shot", str(sdir / f"boot{i}_{name}.png"))
                    rec["remedies"].append({"name": name, "state": st})
                    print(f"  {name}: {st}", flush=True)
                    if st["gameplay_cam_rendering"] == "1":
                        break
            (sdir / "probe.json").write_text(json.dumps(out, indent=2) + "\n")
            subprocess.run([str(boot.HARNESS), "stop"], check=False)
            if rec["bad"]:
                break
    finally:
        subprocess.run([str(boot.HARNESS), "stop"], check=False)
        gtalock.unlock()
        (sdir / "probe.json").write_text(json.dumps(out, indent=2) + "\n")
        print(f"probe {sdir}")


if __name__ == "__main__":
    main()
