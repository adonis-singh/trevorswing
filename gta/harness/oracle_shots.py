#!/usr/bin/env python3
"""Phase 2 oracle shots: the engine-world reference cameras (engine/tools/cameras.txt) captured in GTA at several
times of day and weathers, for engine-world to diff its renderer against. Run through session.py (after boot).

World state for every shot: `freeze 1` (no ambient peds or vehicles, clock paused, no wind, player hidden), HUD,
radar, feed and help text hidden, scripted camera set exactly (`oracle_cam look`: position, rotation order 2 with
roll 0, vertical FOV) with the streaming focus moved to the camera and a load scene along the view direction.

Output: data/gta/oracle_shots/<camera>/<HHMM>_<WEATHER>.png (1920x1080, gamescope) and
data/gta/oracle_shots/oracle_shots.json with, per camera, the cameras.txt parameters, the rotation set and the
rendered camera read back from the game (GET_FINAL_RENDERED_CAM_*), and per shot the clock and weather read back.

Usage: oracle_shots.py [--cameras NAME,...] [--times 0800,1300,...] [--weathers EXTRASUNNY,...]
"""
import argparse
import json
import math
import os
import subprocess
import time
from pathlib import Path

from PIL import Image

import gtactl

ROOT = Path(__file__).resolve().parents[2]
OUT = ROOT / "data" / "gta" / "oracle_shots"
CAMERAS = ROOT / "engine" / "tools" / "cameras.txt"
TIMES = ["0800", "1300", "1930", "2300"]
WEATHERS = ["EXTRASUNNY", "OVERCAST", "RAIN"]
SETTLE_FRAMES = 90
send, parse = gtactl.send, gtactl.parse


def frames(n: int) -> None:
    start = int(parse(send("ping"))["frame"])
    while int(parse(send("ping"))["frame"]) < start + n:
        time.sleep(0.02)


def read_cameras() -> list[dict]:
    cams = []
    for line in CAMERAS.read_text().splitlines():
        if not line.strip() or line.startswith("#"):
            continue
        f = line.split()
        cams.append({"name": f[0], "eye": [float(v) for v in f[1:4]], "target": [float(v) for v in f[4:7]],
                     "vfov": float(f[7]), "width": int(f[8]), "height": int(f[9]), "reference": f[10]})
    return cams


def look_rotation(eye: list[float], target: list[float]) -> list[float]:
    """GTA camera rotation (order 2, degrees): pitch about X, roll 0, yaw about Z; forward =
    (-sin yaw cos pitch, cos yaw cos pitch, sin pitch)."""
    d = [t - e for t, e in zip(target, eye)]
    return [math.degrees(math.atan2(d[2], math.hypot(d[0], d[1]))), 0.0, math.degrees(math.atan2(-d[0], d[1]))]


def main() -> None:
    ap = argparse.ArgumentParser()
    ap.add_argument("--cameras", default="")
    ap.add_argument("--times", default=",".join(TIMES))
    ap.add_argument("--weathers", default=",".join(WEATHERS))
    args = ap.parse_args()
    cams = read_cameras()
    if args.cameras:
        keep = set(args.cameras.split(","))
        cams = [c for c in cams if c["name"] in keep]
    times, weathers = args.times.split(","), args.weathers.split(",")

    OUT.mkdir(parents=True, exist_ok=True)
    send("swing 0")
    send("hud 0")
    send("god 1")
    print("freeze", send("freeze 1"))
    record = {"session": os.environ.get("TS_SESSION_DIR", ""), "cameras_file": str(CAMERAS.relative_to(ROOT)),
              "settle_frames": SETTLE_FRAMES, "rotation_convention": "GTA cam rot order 2 (pitch, roll, yaw) degrees; "
              "forward = (-sin yaw cos pitch, cos yaw cos pitch, sin pitch); fov is vertical, degrees",
              "cameras": []}
    for cam in cams:
        rot = look_rotation(cam["eye"], cam["target"])
        e, t = cam["eye"], cam["target"]
        t0 = time.time()
        r = gtactl.send(f"oracle_cam look {e[0]} {e[1]} {e[2]} {t[0]} {t[1]} {t[2]} {cam['vfov']}", 60)
        rc = parse(r)
        print(f"{cam['name']}: {r} ({time.time() - t0:.1f}s)", flush=True)
        entry = dict(cam, rotation_set=rot, rendered={"coord": [float(v) for v in rc["coord"].split(",")],
                     "rot": [float(v) for v in rc["rot"].split(",")], "fov": float(rc["fov"]),
                     "near": float(rc["near"]), "far": float(rc["far"])},
                     load_scene={"loaded": rc["loaded"] == "1", "frames": int(rc["frames"])}, shots=[])
        (OUT / cam["name"]).mkdir(exist_ok=True)
        for w in weathers:
            wr = send(f"weather {w}")
            for hhmm in times:
                clock = parse(send(f"time {int(hhmm[:2])} {int(hhmm[2:])} 0 freeze"))["clock"]
                frames(SETTLE_FRAMES)
                path = OUT / cam["name"] / f"{hhmm}_{w}.png"
                subprocess.run([str(ROOT / "gta/harness/gta.sh"), "shot", str(path)], check=True)
                size = Image.open(path).size
                st = parse(send("state"))
                entry["shots"].append({"file": str(path.relative_to(ROOT)), "time": hhmm, "weather": w,
                                       "weather_readback": parse(wr)["weather"], "clock_readback": clock,
                                       "clock_after": st["clock"], "frame": int(st["frame"]), "size": list(size)})
                assert size == (cam["width"], cam["height"]), size
            print(f"  {w}: {len(times)} shots", flush=True)
        record["cameras"].append(entry)
        (OUT / "oracle_shots.json").write_text(json.dumps(record, indent=1))
    send("oracle_cam off")
    send("freeze 0")
    send("hud 1")
    n = sum(len(c["shots"]) for c in record["cameras"])
    print(f"oracle shots: {n} images, {len(record['cameras'])} cameras -> {OUT / 'oracle_shots.json'}")


if __name__ == "__main__":
    main()
