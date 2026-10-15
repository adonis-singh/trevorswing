#!/usr/bin/env python3
"""Stairs recorder (session script, run with session.py --attach --owner claude-stairs3 stairs_rec.py CASE...).
CASE = STAIR:DIR:LEVEL:MODE  (STAIR legion|s285|long|flat, DIR up|down, LEVEL jog|run|sprint|zig|sS (stick S)|tN (ref only: GTA's task speed N), MODE ref|host|old|rM (host with `stairs_raise` M metres))
ref = control=off (GTA's own Trevor), host = control=fists, old = host with `stairs_phase 0` (the run clip's slope variable left to the mover). The stick is constant (ly), the camera is put behind him first.
Per case: <name>.csv family (the plugin's `log NAME`), <name>_stairs.csv (host only); one video for the whole session."""
import csv
import math
import os
import signal
import subprocess
import sys
import time
from pathlib import Path

import gtactl as g

HARNESS = Path(__file__).resolve().parent
ROOT = HARNESS.parents[1]
OUT = Path(os.environ["TS_SESSION_DIR"])

# axis +y is "up" at heading 0; x fixed, y0 the start, y1 the line past which the run ends (up: y > y1; down: y < y1), z the ground at the start
STAIRS = {
    "legion": dict(x=194.0, up=(-949.0, -940.0, 29.1), down=(-939.0, -949.0, 29.7)),
    "s285": dict(x=285.3, up=(-304.0, -291.0, 48.9), down=(-292.8, -304.0, 54.0)),
    "long": dict(x=312.5, up=(-623.0, -607.0, 34.45), down=(-608.0, -623.0, 38.45)),
    "flat": dict(x=194.0, up=(-942.0, -926.0, 29.7), down=(-926.0, -942.0, 29.7)),
}
DEFAULT_RAISE = 0.28  # StairSmoother::kClimbRaise: the build's default, set back after an rM run
LEVEL = {"walk": 14000 / 32767, "jog": 20000 / 32767, "run": 1.0}


def cam_rz() -> float:
    g.send("log _cam")
    time.sleep(0.35)
    g.send("log off")
    return float(list(csv.DictReader(open(g.CTL / "_cam.csv")))[-1]["cam_rz"])


def host_idle() -> None:
    for _ in range(60):
        if " state=idle " in g.send("swing") + " ":
            return
        time.sleep(0.5)
    raise RuntimeError("host did not take Trevor back")


def place(stair: str, d: str, mode: str) -> None:
    s = STAIRS[stair]
    y0, y1, z = s[d]
    heading = 0.0 if d == "up" else 180.0
    g.send(f"tp {s['x']} {y0} {z + 1.0:.2f} {heading}", 60)
    g.send("native SET_GAMEPLAY_CAM_RELATIVE_HEADING v f:0")
    if mode != "ref":
        host_idle()
        h = heading
        for _ in range(4):
            time.sleep(1.2)
            rz = cam_rz()
            err = (heading - rz + 540) % 360 - 180
            print(f"  cam yaw {rz:.1f} wanted {heading} err {err:.1f}")
            if abs(err) < 1.5:
                break
            h += err
            g.send(f"tp {s['x']} {y0} {z + 1.0:.2f} {h % 360:.1f}", 60)
            g.send("native SET_GAMEPLAY_CAM_RELATIVE_HEADING v f:0")
            host_idle()
        time.sleep(0.8)
    else:
        time.sleep(1.5)


def run_case(case: str) -> None:
    stair, d, level, mode = case.split(":")
    name = f"{stair}_{d}_{level}_{mode}"
    g.send("settings control=" + ("off" if mode == "ref" else "fists"))
    g.send(f"stairs_phase {0 if mode == 'old' else 1}")
    g.send(f"stairs_raise {mode[1:] if mode.startswith('r') and mode != 'ref' else DEFAULT_RAISE}")
    g.send("maxwanted 0")
    place(stair, d, mode)
    y0, y1, _ = STAIRS[stair][d]
    g.send(f"log {name}")
    if mode != "ref":
        g.send(f"stairs_trace 3000 {name}")
    t0 = time.time()
    time.sleep(0.5)
    if level.startswith("t"):  # GTA's own task: TASK_GO_STRAIGHT_TO_COORD at speed 1 walk, 2 run, 3 sprint (ref only)
        ped = g.send("native PLAYER_PED_ID i").strip()
        s = STAIRS[stair]
        g.send(f"native TASK_GO_STRAIGHT_TO_COORD v i:{ped} f:{s['x']} f:{y1 + (6 if d == 'up' else -6)} f:{STAIRS[stair][d][2] + 1.0 + (3.0 if stair != 'flat' else 0)} f:{level[1:]} i:-1 f:{0.0 if d == 'up' else 180.0} f:0")
    elif level == "sprint":  # the hosted sprint: RT held with the stick (ref uses t3.0)
        g.send("pad ly=1.0 rt=1.0")
    elif level == "zig":  # a steady walk with the stick swung left and right, 4 s a cycle
        g.send("pad ly=0.8")
    else:
        g.send(f"pad ly={LEVEL[level] if level in LEVEL else float(level[1:]):.4f}")
    run_start = time.time()
    while time.time() - run_start < 40:
        pos = g.vec(g.parse(g.send("state"))["pos"])
        if (d == "up" and pos[1] > y1) or (d == "down" and pos[1] < y1):
            break
        if level == "zig":
            g.send(f"pad ly=0.8 lx={0.6 * math.sin(2 * math.pi * (time.time() - run_start) / 4.0):.3f}")
        time.sleep(0.03)
    g.send("pad off")
    if level.startswith("t"):
        g.send(f"native CLEAR_PED_TASKS v i:{g.send('native PLAYER_PED_ID i').strip()}")
    time.sleep(1.0)
    g.send("log off")
    print(f"{name}: {time.time() - run_start:.1f} s run, end {pos}")
    g.send("settings control=fists")
    g.send("stairs_phase 1")
    g.send(f"stairs_raise {DEFAULT_RAISE}")


def main() -> None:
    g.send("play 0")  # play mode saves the ini on every settings change
    g.send("god 1")
    g.send("hud 0")
    gs = subprocess.run([str(HARNESS / "gta.sh"), "pid"], check=True, capture_output=True, text=True).stdout.strip()
    cap = subprocess.Popen([sys.executable, str(ROOT / "harness/capture.py"), gs, str(OUT / "stairs.mkv"), str(OUT / "stairs_frames.csv")],
                           stdout=subprocess.PIPE, text=True)
    if cap.stdout.readline().strip() != "capturing":
        raise RuntimeError("capture did not start")
    try:
        for case in sys.argv[1:]:
            run_case(case)
    finally:
        g.send("pad off")
        g.send("settings control=fists")
        cap.send_signal(signal.SIGINT)
        cap.wait(timeout=30)


if __name__ == "__main__":
    main()
