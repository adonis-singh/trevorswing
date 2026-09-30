#!/usr/bin/env python3
"""Native ped reactions on spawned pedestrians: hands up, cower, flee, react-and-flee, scripted anim, ragdoll and an
impulse on the ragdoll (web yank). Task state is read with GET_SCRIPT_TASK_STATUS(ped, joaat("SCRIPT_TASK_...")):
0 waiting to start, 1 performing, 7 no such task. Log data/gta/peds_demo.log, screenshots data/screenshots/gta/peds_*.png.
"""
import math
import subprocess
import time
from pathlib import Path

import gtactl as g

ROOT = Path(__file__).resolve().parents[2]
LOG = ROOT / "data/gta/peds_demo.log"
SPOT = (138.8, -921.4, 30.4, 0.0)
MODEL = "a_m_y_business_01"


def joaat(s):
    h = 0
    for c in s.lower().encode():
        h = (h + c) & 0xFFFFFFFF
        h = (h + (h << 10)) & 0xFFFFFFFF
        h ^= h >> 6
    h = (h + (h << 3)) & 0xFFFFFFFF
    h ^= h >> 11
    return (h + (h << 15)) & 0xFFFFFFFF


def shot(name):
    subprocess.run([str(ROOT / "gta/harness/gta.sh"), "shot", str(ROOT / f"data/screenshots/gta/peds_{name}.png")], check=True)


def task_status(ped, task):
    return int(g.send(f"native GET_SCRIPT_TASK_STATUS i i:{ped} u:{joaat('SCRIPT_TASK_' + task)}"))


def main():
    assert joaat("player_two") == 0x9B810FA2
    lines = []

    def log(s):
        print(s)
        lines.append(s)

    g.send("cam off")
    g.send(f"tp {SPOT[0]} {SPOT[1]} {SPOT[2]} {SPOT[3]}", 60)
    g.send("hud 0")
    time.sleep(1)
    me = int(g.send("native PLAYER_PED_ID i"))
    pos = g.vec(g.parse(g.send("state"))["pos"])
    peds = []

    def spawn(dx, dy):
        ped = int(g.parse(g.send(f"spawn_ped {MODEL} {pos[0] + dx} {pos[1] + dy} {pos[2]} 180"))["ped"])
        g.send(f"native SET_BLOCKING_OF_NON_TEMPORARY_EVENTS v i:{ped} b:1")
        peds.append(ped)
        return ped

    a, b, c, d = spawn(-2, 4), spawn(0, 4), spawn(2, 4), spawn(4, 4)
    time.sleep(1)
    g.send(f"cam {pos[0] + 1} {pos[1] - 3} {pos[2] + 1.2} {pos[0] + 1} {pos[1] + 4} {pos[2]} 60")

    g.send(f"native TASK_HANDS_UP v i:{a} i:10000 i:{me} i:-1 i:0")
    g.send(f"native TASK_COWER v i:{b} i:10000")
    g.send(f"anim mp_arresting idle 49 {c}")
    g.send(f"anim skydive@base free_idle 1 {d}")
    time.sleep(1.5)
    log(f"hands_up ped={a} status={task_status(a, 'HANDS_UP')}")
    log(f"cower ped={b} status={task_status(b, 'COWER')}")
    log(f"mp_arresting/idle (upper body, flags 49) ped={c} {g.send(f'anim_playing mp_arresting idle {c}')}")
    log(f"skydive@base/free_idle ped={d} {g.send(f'anim_playing skydive@base free_idle {d}')}")
    shot("tasks")

    ok = g.send(f"native SET_PED_TO_RAGDOLL b i:{b} i:4000 i:4000 i:0 b:0 b:0 b:0")
    time.sleep(0.3)
    log(f"ragdoll ped={b} set={ok} IS_PED_RAGDOLL={g.send(f'native IS_PED_RAGDOLL b i:{b}')}")
    bp = g.vec(g.parse(g.send(f"entity {b}"))["pos"])
    dx, dy = pos[0] - bp[0], pos[1] - bp[1]
    n = math.hypot(dx, dy)
    yank = g.send(f"force {b} {8 * dx / n} {8 * dy / n} 4 1 1")
    log(f"yank impulse (mass-relative, 8 m/s toward Trevor + 4 up) on ragdoll ped={b}: {yank}")
    time.sleep(0.4)
    shot("yank")
    time.sleep(1.5)
    log(f"after yank ped={b} {g.send(f'entity {b}')}")

    g.send(f"native TASK_SMART_FLEE_PED v i:{a} i:{me} f:100 i:-1 b:0 b:0")
    g.send(f"native TASK_REACT_AND_FLEE_PED v i:{c} i:{me}")
    time.sleep(2.5)
    for ped, task in ((a, "SMART_FLEE_PED"), (c, "REACT_AND_FLEE_PED")):
        p = g.vec(g.parse(g.send(f"entity {ped}"))["pos"])
        log(f"{task} ped={ped} status={task_status(ped, task)} IS_PED_FLEEING={g.send(f'native IS_PED_FLEEING b i:{ped}')} "
            f"dist_to_trevor={math.dist(p, pos):.1f}")
    shot("flee")

    for ped in peds:
        g.send(f"delete {ped}")
    g.send("cam off")
    g.send("hud 1")
    LOG.write_text("\n".join(lines) + "\n")


if __name__ == "__main__":
    main()
