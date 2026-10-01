#!/usr/bin/env python3
"""Phase 2 oracle shots: the engine-world reference cameras (engine/tools/cameras.txt) captured in GTA at several
times of day and weathers, for engine-world to diff its renderer against. Run through session.py (after boot).

World state for every shot: `freeze 1` (no ambient peds or vehicles, clock paused, no wind, player hidden), HUD,
radar, feed and help text hidden, scripted camera set exactly (`oracle_cam look`: position, rotation order 2 with
roll 0, vertical FOV) with the streaming focus moved to the camera and a load scene along the view direction.

Output: data/gta/oracle_shots/<camera>/<HHMM>_<WEATHER>.png (1920x1080, gamescope) and
data/gta/oracle_shots/oracle_shots.json with, per camera, the cameras.txt parameters, the rotation set and the
rendered camera read back from the game (GET_FINAL_RENDERED_CAM_*), and per shot the clock and weather read back.

Order: weather, then time, then camera, so no dry-weather shot follows rain (GTA keeps the ground wet after rain
while the clock is paused; the 2026-09-30 capture, camera-outer, had wet EXTRASUNNY shots from the second camera on).
Each weather is held --soak seconds before its first shot. GET_RAIN_LEVEL is read back per shot.
The camera cut comes after the clock set: with PAUSE_CLOCK on, the light direction (render timecycle frame +0x6f0,
used for the directional light and the CSM shadows) is re-taken only at a camera cut, so a clock change after the
cut leaves the shot lit by the previous clock (data/engine/oracle/sun_peek.json, the 2026-10-01 04:41 capture).

With --peek (TrevorSwingRE.asi from gta-re/hook loaded next to the plugin) every shot also records GTA's sky cloud state
and cloud hat state just before and after the screenshot (engine/tools/gta_lights_peek.py sky_state, hat_state).

Usage: oracle_shots.py [--cameras NAME,...] [--times 0800,1300,...] [--weathers EXTRASUNNY,...] [--out DIR] [--soak S] [--peek]
"""
import argparse
import json
import math
import os
import subprocess
import sys
import time
from pathlib import Path

from PIL import Image

import gtactl

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "engine/tools"))
sys.path.insert(0, str(ROOT / "gta-re"))
OUT = ROOT / "data" / "gta" / "oracle_shots"
CAMERAS = ROOT / "engine" / "tools" / "cameras.txt"
TIMES = ["0800", "1300", "1930", "2300"]
WEATHERS = ["EXTRASUNNY", "OVERCAST", "RAIN"]
SETTLE_FRAMES = 90
SOAK_SECONDS = 30.0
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
    ap.add_argument("--out", default=str(OUT))
    ap.add_argument("--soak", type=float, default=SOAK_SECONDS, help="seconds in each weather before its first shot")
    ap.add_argument("--peek", action="store_true", help="record sky and cloud hat state per shot (needs TrevorSwingRE.asi)")
    args = ap.parse_args()
    if args.peek:
        import ctl
        import gta_lights_peek as glp
        glp.IMG[0] = int(ctl.send("base", timeout=60).split()[1], 16)
        peek_state = lambda: {"sky": glp.sky_state(), "hats": glp.hat_state()}
    out = Path(args.out)
    cams = read_cameras()
    if args.cameras:
        keep = set(args.cameras.split(","))
        cams = [c for c in cams if c["name"] in keep]
    times, weathers = args.times.split(","), args.weathers.split(",")

    out.mkdir(parents=True, exist_ok=True)
    send("swing 0")
    send("hud 0")
    send("god 1")
    print("freeze", send("freeze 1"))
    record = {"session": os.environ.get("TS_SESSION_DIR", ""), "cameras_file": str(CAMERAS.relative_to(ROOT)),
              "settle_frames": SETTLE_FRAMES, "soak_seconds": args.soak, "order": "weather, time, camera (cut after the clock set)",
              "rotation_convention": "GTA cam rot order 2 (pitch, roll, yaw) degrees; "
              "forward = (-sin yaw cos pitch, cos yaw cos pitch, sin pitch); fov is vertical, degrees",
              "cameras": []}
    # month is 0-based; the moon orbit depends on the date (timecycle days)
    record["clock_date"] = {k: int(gtactl.send(f"native GET_CLOCK_{k.upper()} i", 10).split()[-1]) for k in ("year", "month", "day_of_month")}
    print("clock date", record["clock_date"], flush=True)
    entries = {}
    for w in weathers:
        wr = send(f"weather {w}")
        time.sleep(args.soak)
        for hhmm in times:
            clock = parse(send(f"time {int(hhmm[:2])} {int(hhmm[2:])} 0 freeze"))["clock"]
            for cam in cams:
                e, t = cam["eye"], cam["target"]
                t0 = time.time()
                r = gtactl.send(f"oracle_cam look {e[0]} {e[1]} {e[2]} {t[0]} {t[1]} {t[2]} {cam['vfov']}", 60)
                rc = parse(r)
                print(f"{w} {hhmm} {cam['name']}: {r} ({time.time() - t0:.1f}s)", flush=True)
                rendered = {"coord": [float(v) for v in rc["coord"].split(",")], "rot": [float(v) for v in rc["rot"].split(",")],
                            "fov": float(rc["fov"]), "near": float(rc["near"]), "far": float(rc["far"])}
                if cam["name"] not in entries:
                    entries[cam["name"]] = dict(cam, rotation_set=look_rotation(e, t), rendered=rendered,
                                                load_scene={"loaded": rc["loaded"] == "1", "frames": int(rc["frames"])}, shots=[])
                    record["cameras"].append(entries[cam["name"]])
                entry = entries[cam["name"]]
                drift = max(abs(a - b) for k in ("coord", "rot") for a, b in zip(rendered[k], entry["rendered"][k]))
                assert drift < 1e-3 and rendered["fov"] == entry["rendered"]["fov"], (rendered, entry["rendered"])
                (out / cam["name"]).mkdir(exist_ok=True)
                frames(SETTLE_FRAMES)
                path = out / cam["name"] / f"{hhmm}_{w}.png"
                before = peek_state() if args.peek else None
                subprocess.run([str(ROOT / "gta/harness/gta.sh"), "shot", str(path)], check=True)
                after = peek_state() if args.peek else None
                size = Image.open(path).size
                st = parse(send("state"))
                rain = gtactl.send("native GET_RAIN_LEVEL f", 10).split()[-1]
                entry["shots"].append({"file": str(path.relative_to(ROOT)), "time": hhmm, "weather": w,
                                       "weather_readback": parse(wr)["weather"], "clock_readback": clock,
                                       "clock_after": st["clock"], "frame": int(st["frame"]), "rain_level": float(rain),
                                       "size": list(size), "peek_before": before, "peek_after": after})
                assert size == (cam["width"], cam["height"]), size
            (out / "oracle_shots.json").write_text(json.dumps(record, indent=1))
        print(f"{w}: {len(cams) * len(times)} shots", flush=True)
    send("oracle_cam off")
    send("freeze 0")
    send("hud 1")
    n = sum(len(c["shots"]) for c in record["cameras"])
    print(f"oracle shots: {n} images, {len(record['cameras'])} cameras -> {out / 'oracle_shots.json'}")


if __name__ == "__main__":
    main()
