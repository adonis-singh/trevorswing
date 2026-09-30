#!/usr/bin/env python3
"""Vehicle interactions: APPLY_FORCE_TO_ENTITY impulses, rope to a moving helicopter (plugin rope_entity, physical),
rigid ATTACH_ENTITY_TO_ENTITY under the helicopter then DETACH, rope to an AI-driven car.
Log data/gta/vehicles_demo.log, per-frame CSVs data/gta/ctl/heli_rope.csv and car_rope.csv, screenshots
data/screenshots/gta/veh_*.png.
"""
import csv
import math
import subprocess
import time
from pathlib import Path

import gtactl as g

ROOT = Path(__file__).resolve().parents[2]
LOG = ROOT / "data/gta/vehicles_demo.log"
SPOT = (138.8, -921.4, 30.4, 90.0)
HOVER = (150.0, -900.0, 75.0)
lines = []


def log(s):
    print(s)
    lines.append(s)


def shot(name):
    subprocess.run([str(ROOT / "gta/harness/gta.sh"), "shot", str(ROOT / f"data/screenshots/gta/veh_{name}.png")], check=True)


def pos_of(e):
    return g.vec(g.parse(g.send(f"entity {e}"))["pos"])


def player_pos():
    return g.vec(g.parse(g.send("state"))["pos"])


def heli_goto(pilot, heli, x, y, z, speed):
    g.send(f"native TASK_HELI_MISSION v i:{pilot} i:{heli} i:0 i:0 f:{x} f:{y} f:{z} i:4 f:{speed} f:5 f:-1 i:{int(z) + 10} i:{int(z) - 10} f:-1 i:0")


def rope_rows(name):
    rows = list(csv.DictReader(open(ROOT / f"data/gta/ctl/{name}.csv")))
    return [r for r in rows if r["mode"] == "rope"]


def impulses():
    g.send(f"tp {SPOT[0]} {SPOT[1]} {SPOT[2]} {SPOT[3]}", 60)
    # Applied in free fall (spawned 40 m up) so no ground or suspension contact acts in the same step;
    # dv excludes gravity over the frame.
    for model in ("sultan", "mule"):
        for fx, rel in ((5, 1), (5, 1), (5, 1), (10000, 0), (10000, 0), (10000, 0)):
            veh = int(g.parse(g.send(f"spawn_vehicle {model} {SPOT[0]} {SPOT[1] + 16} {SPOT[2] + 40} 90"))["vehicle"])
            time.sleep(0.6)
            r = g.parse(g.send(f"force {veh} {fx} 0 0 1 {rel}"))
            before, after = g.vec(r["before"]), g.vec(r["after"])
            dvx = after[0] - before[0]
            dvz = after[2] - before[2] + 9.81 * float(r["dt"])
            extra = f" effective_mass={fx / dvx:.0f}kg" if not rel else ""
            log(f"impulse {model} fx={fx} mass_relative={rel} dvx={dvx:.3f} dvz(gravity removed)={dvz:.3f}{extra} "
                f"frame_dt={r['dt']}")
            g.send(f"delete {veh}")


def helicopter():
    heli = int(g.parse(g.send(f"spawn_vehicle maverick {HOVER[0]} {HOVER[1]} {HOVER[2]} 0"))["vehicle"])
    pilot = int(g.parse(g.send(f"spawn_ped_in_vehicle s_m_y_pilot_01 {heli} -1"))["ped"])
    g.send(f"native SET_VEHICLE_ENGINE_ON v i:{heli} b:1 b:1 b:0")
    g.send(f"native SET_HELI_BLADES_FULL_SPEED v i:{heli}")
    g.send(f"native SET_PED_KEEP_TASK v i:{pilot} b:1")
    heli_goto(pilot, heli, *HOVER, 5)
    time.sleep(4)
    hp = pos_of(heli)
    log(f"heli={heli} pilot={pilot} hovering at {hp}")

    g.send(f"tp {hp[0]} {hp[1]} {hp[2] - 26} 0", 60)
    g.send("log heli_rope")
    log("rope_entity " + g.send(f"rope_entity {heli} 0 0 -1 25"))
    g.send("cam rel 12 -14 -4 55")
    time.sleep(3)
    shot("heli_rope_hang")
    heli_goto(pilot, heli, 175, -965, 85, 10)
    time.sleep(5)
    shot("heli_rope_moving")
    rows = rope_rows("heli_rope")
    g.send("log off")
    hp, pp = pos_of(heli), player_pos()
    log(f"heli rope: {len(rows)} rope frames, heli={hp} trevor={pp} dist={math.dist(hp, pp):.2f} (rope 25 m from 1 m below origin)")
    log(f"heli rope: can_ragdoll in all rope frames = {sorted({r['can_ragdoll'] for r in rows})}")

    me = int(g.send("native PLAYER_PED_ID i"))
    g.send("drive_off")
    g.send(f"native ATTACH_ENTITY_TO_ENTITY v i:{me} i:{heli} i:0 f:0.8 f:0 f:-2.2 f:0 f:0 f:0 b:0 b:0 b:0 b:1 i:2 b:1 i:0")
    log(f"attach IS_ENTITY_ATTACHED_TO_ENTITY={g.send(f'native IS_ENTITY_ATTACHED_TO_ENTITY b i:{me} i:{heli}')}")
    g.send("anim skydive@base free_idle 1")
    heli_goto(pilot, heli, 150, -900, 90, 10)
    g.send("cam rel 6 -9 2 55")
    ds = []
    for _ in range(5):
        time.sleep(0.8)
        ds.append(math.dist(pos_of(heli), player_pos()))
    shot("heli_attached")
    log(f"attached: heli-trevor distance over 4 s = {min(ds):.3f}..{max(ds):.3f} (offset 0.8,0,-2.2 -> 2.341)")
    g.send(f"native DETACH_ENTITY v i:{me} b:1 b:1")
    log(f"detach IS_ENTITY_ATTACHED_TO_ENTITY={g.send(f'native IS_ENTITY_ATTACHED_TO_ENTITY b i:{me} i:{heli}')}")
    ped_vel = g.parse(g.send("state"))["vel"]
    g.send(f"launch {ped_vel.replace(',', ' ')}")
    g.send("wait_landed", 60)
    log(f"dropped from the helicopter, landed at {player_pos()}")
    g.send(f"delete {pilot}")
    g.send(f"delete {heli}")


def car():
    g.send("cam off")
    g.send(f"tp {SPOT[0]} {SPOT[1]} {SPOT[2]} {SPOT[3]}", 60)
    veh = int(g.parse(g.send(f"spawn_vehicle sultan {SPOT[0] - 4} {SPOT[1] + 3} {SPOT[2]} 180"))["vehicle"])
    driver = int(g.parse(g.send(f"spawn_ped_in_vehicle a_m_y_business_01 {veh} -1"))["ped"])
    g.send(f"native SET_PED_KEEP_TASK v i:{driver} b:1")
    g.send(f"native SET_BLOCKING_OF_NON_TEMPORARY_EVENTS v i:{driver} b:1")
    g.send(f"native TASK_VEHICLE_DRIVE_WANDER v i:{driver} i:{veh} f:12 i:786603")
    time.sleep(0.5)
    g.send("log car_rope")
    log("car rope_entity " + g.send(f"rope_entity {veh} 0 -2.2 0.5 6"))
    g.send("cam rel 5 -8 2.5 60")
    time.sleep(3)
    shot("car_rope")
    time.sleep(3)
    rows = rope_rows("car_rope")
    g.send("log off")
    vp, pp = pos_of(veh), player_pos()
    speeds = [math.hypot(float(r["vx"]), float(r["vy"])) for r in rows[-60:]]
    log(f"car rope: {len(rows)} rope frames, car={vp} trevor={pp} dist={math.dist(vp, pp):.2f}, "
        f"trevor speed last second {min(speeds):.1f}..{max(speeds):.1f} m/s")
    g.send("drive_off")
    g.send(f"delete {driver}")
    g.send(f"delete {veh}")


def main():
    g.send("god 1")
    g.send("hud 0")
    g.send("cam off")
    impulses()
    helicopter()
    car()
    g.send("cam off")
    g.send("hud 1")
    LOG.write_text("\n".join(lines) + "\n")


if __name__ == "__main__":
    main()
