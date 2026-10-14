#!/usr/bin/env python3
"""Triangle (Y) at a person, many cases in one session: for each case a ped is spawned, Y is tapped or held, the hero's states are polled for a while, the ped is deleted and
Trevor is put back (session.py [--attach] --owner X yank_check.py CASE...). Prints one row per case: the hero's state sequence (frames are not counted: polls of ~50 ms).

CASE is DIST[/ANGLE][:tap|:hold[SECONDS]][:armed][:jump[SECONDS]] with DIST metres from Trevor, ANGLE degrees to the right of the camera's line (the camera sits behind him), a tap
(0.08 s, default) or a hold (0.4 s default), a pistol in the ped's hand, or a jump (A, then Y that many seconds later, 0.35 s default).
  yank_check.py 6:hold 6:hold0.32 6:hold0.32:jump 6:hold:armed 14 18 26/30:hold
Exit 0.
"""
import math
import sys
import time

import gtactl as g

SPOT = "195.0 -933.0 30.7 150.0"
WATCH = 3.2  # seconds of states after the press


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
    hold = 0.08
    armed = False
    jump = None
    for opt in parts[1:]:
        if opt.startswith("hold"):
            hold = float(opt[4:] or 0.4)
        elif opt == "tap":
            hold = 0.08
        elif opt == "armed":
            armed = True
        elif opt.startswith("jump"):
            jump = float(opt[4:] or 0.35)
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
    if armed:
        g.send(f"native GIVE_WEAPON_TO_PED v i:{ped} i:453432689 i:100 b:0 b:1")
        g.send(f"native SET_CURRENT_PED_WEAPON v i:{ped} i:453432689 b:1")
    time.sleep(0.6)
    seq: list[str] = []
    t0 = time.time()
    if jump is not None:
        g.send("pad buttons=A")
        time.sleep(0.12)
        g.send("pad off")
        time.sleep(jump)
    g.send("pad buttons=Y")
    pressed = time.time()
    released = False
    while time.time() - pressed < WATCH:
        if not released and time.time() - pressed >= hold:
            g.send("pad off")
            released = True
        s = states_now()
        if not seq or seq[-1] != s:
            seq.append(s)
        time.sleep(0.04)
    if not released:
        g.send("pad off")
    dead = g.send(f"native IS_PED_DEAD_OR_DYING b i:{ped} b:1") == "1"
    pos = g.vec(g.parse(g.send(f"entity {ped}"))["pos"])
    print(f"{spec:28s} states: {' > '.join(seq)} | ped dead {int(dead)} moved {math.dist((px, py, z), pos):.1f} m", flush=True)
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
