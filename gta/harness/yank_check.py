#!/usr/bin/env python3
"""Triangle (Y) at a person, many cases in one session: for each case a ped is spawned, Y is pressed for an exact number of game frames (a pad script, the harness's `padscript`),
the hero's states are read from the plugin's per-frame log, the ped is deleted and Trevor is put back (session.py [--attach] --owner X yank_check.py CASE...). Prints one row per
case: the hero's state sequence with the frames in each.

CASE is DIST[/ANGLE][:tap|:holdFRAMES][:armed][:jump[FRAMES]][:fallMETRES[/FRAMES]] with DIST metres from Trevor, ANGLE degrees to the right of the camera's line (the camera sits behind him), a tap (5 frames,
default) or a hold of FRAMES frames (24 default), a pistol in the ped's hand, or a jump (A for 4 frames, or jhFRAMES, then Y FRAMES later, 20 default), or Trevor put METRES above his spot (the ped stays on the ground) and Y pressed FRAMES later (default 10).
  yank_check.py 6:hold 6:hold18 6:hold19:jump 6:hold24:armed 14 18 26/30:hold
Exit 0.
"""
import csv
import math
import os
import sys
import time
from pathlib import Path

import gtactl as g

SPOT = "195.0 -933.0 30.7 150.0"


def states_now() -> str:
    for w in g.send("swing").split():
        if w.startswith("state="):
            return w[6:]
    return "?"


def host_idle() -> None:
    for _ in range(60):
        if states_now() == "idle":
            return
        time.sleep(0.25)
    raise RuntimeError("yank_check: the host did not settle to idle")


def run_case(spec: str) -> None:
    parts = spec.split(":")
    dist_angle = parts[0].split("/")
    dist = float(dist_angle[0])
    angle = float(dist_angle[1]) if len(dist_angle) > 1 else 0.0
    hold = 5
    armed = False
    jump = None
    jumpHold = 4
    fall = None
    for opt in parts[1:]:
        if opt.startswith("hold"):
            hold = int(opt[4:] or 24)
        elif opt == "tap":
            hold = 5
        elif opt == "armed":
            armed = True
        elif opt.startswith("jump"):
            jump = int(opt[4:] or 20)
        elif opt.startswith("jh"):
            jumpHold = int(opt[2:])
        elif opt.startswith("fall"):
            m, _, fr = opt[4:].partition("/")
            fall = (float(m), int(fr or 10))
    g.send("tp " + SPOT, 60)
    g.send("native SET_GAMEPLAY_CAM_RELATIVE_HEADING v f:0")
    time.sleep(0.8)
    host_idle()
    time.sleep(1.0)
    st = g.parse(g.send("state"))
    x, y, z = map(float, st["pos"].split(","))
    h = math.radians(float(st["heading"]) - angle)  # to the right = clockwise = a smaller GTA heading
    px, py = x - math.sin(h) * dist, y + math.cos(h) * dist
    ped = g.parse(g.send(f"spawn_ped a_m_y_skater_01 {px:.2f} {py:.2f} {z:.2f} {(float(st['heading']) + 180) % 360:.1f}", 60))["ped"]
    g.send(f"native TASK_STAND_STILL v i:{ped} i:30000")
    placed = g.vec(g.parse(g.send(f"entity {ped}"))["pos"])
    away = math.dist((x, y, z), placed)
    if armed:
        g.send(f"native GIVE_WEAPON_TO_PED v i:{ped} i:453432689 i:100 b:0 b:1")
        g.send(f"native SET_CURRENT_PED_WEAPON v i:{ped} i:453432689 b:1")
    time.sleep(0.6)
    rows = ["30 - 0 0 0 0 0 0"]
    if fall is not None:
        g.send(f"tp {x:.2f} {y:.2f} {z + fall[0]:.2f} {st['heading']}", 60)
        rows = [f"{fall[1]} - 0 0 0 0 0 0"]
    if jump is not None:
        rows += [f"{jumpHold} A 0 0 0 0 0 0", f"{jump} - 0 0 0 0 0 0"]
    rows += [f"{hold} Y 0 0 0 0 0 0", "200 - 0 0 0 0 0 0"]
    pad = Path(os.environ["TS_SESSION_DIR"]) / "yank_case.pad"
    pad.write_text("\n".join(rows) + "\n")
    g.send("log combat")
    g.send(f"padscript {pad}", 60)
    g.send("log off")
    seq: list[list] = []
    rows_in = list(csv.DictReader(open(g.CTL / "combat.csv")))
    listed = sorted({r["wam_peds"] for r in rows_in[:25]})
    for r in rows_in:
        if not seq or seq[-1][0] != r["host"]:
            seq.append([r["host"], 0])
        seq[-1][1] += 1
    seq = [e for e in seq if not (e[0] == "idle" and e[1] < 3)]
    text = " > ".join(f"{n}:{c}" for n, c in seq)
    dead = g.send(f"native IS_PED_DEAD_OR_DYING b i:{ped} b:1") == "1"
    pos = g.vec(g.parse(g.send(f"entity {ped}"))["pos"])
    print(f"{spec:28s} ped {away:.1f} m away (wam_peds {"/".join(listed)}); states: {text} | ped dead {int(dead)} moved {math.dist((px, py, z), pos):.1f} m", flush=True)
    g.send(f"delete {ped}")
    time.sleep(0.5)


def main() -> None:
    g.send("play 1")
    g.send("god 1")
    g.send("one_hit 1")
    g.send("maxwanted 0")
    for row in g.send("peds 60").split(";"):
        if row.split(":")[0].isdigit():
            g.send(f"delete {row.split(':')[0]}")
    for spec in sys.argv[1:]:
        run_case(spec)


if __name__ == "__main__":
    main()
