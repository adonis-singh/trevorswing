#!/usr/bin/env python3
"""Raycast demo: GTA shape-test LOS probes from Trevor hitting buildings, a spawned car and live traffic.

Requires the game in free roam (boot.py). Writes data/gta/raycast_demo.log and screenshots in
data/screenshots/gta/.
"""
import math
import subprocess
import time
from pathlib import Path

import gtactl as g

ROOT = Path(__file__).resolve().parents[2]
SHOTS = ROOT / "data" / "screenshots" / "gta"
LOG = ROOT / "data" / "gta" / "raycast_demo.log"


def shot(name: str) -> None:
    subprocess.run([str(ROOT / "gta/harness/gta.sh"), "shot", str(SHOTS / name)], check=True)


def main() -> None:
    SHOTS.mkdir(parents=True, exist_ok=True)
    out = []

    def log(line: str) -> None:
        print(line, flush=True)
        out.append(line)

    g.send("tp 195.0 -933.0 30.7 0", 60)
    g.send("clear_lines")
    x, y, z = g.vec(g.parse(g.send("state"))["pos"])
    chest = (x, y, z + 0.5)
    log(f"trevor at {x:.3f},{y:.3f},{z:.3f}")

    # Buildings: horizontal fan plus a probe down onto a rooftop.
    for deg in range(0, 360, 45):
        a = math.radians(deg)
        end = (x - math.sin(a) * 150, y + math.cos(a) * 150, chest[2])
        log(f"building_fan heading={deg} " + g.send("ray {} {} {} {} {} {}".format(*chest, *end)))
    log("roof_down " + g.send(f"ray 195 -890 200 195 -890 0"))

    # Spawned car 10 m in front of Trevor, probed from his chest.
    fx, fy, fz = g.vec(g.send("native GET_OFFSET_FROM_ENTITY_IN_WORLD_COORDS v3 i:{} f:0 f:10 f:0".format(
        g.send("native PLAYER_PED_ID i"))))
    veh = g.parse(g.send(f"spawn_vehicle sultan {fx} {fy} {fz} 90", 30))["vehicle"]
    time.sleep(1.0)
    vx, vy, vz = g.vec(g.parse(g.send(f"entity {veh}"))["pos"])
    r = g.send(f"ray {chest[0]} {chest[1]} {chest[2]} {vx} {vy} {vz + 0.3}")
    log(f"spawned_car vehicle={veh} " + r)
    assert g.parse(r)["entity"] == veh, "probe did not hit the spawned car"

    # Overview screenshots with the drawn rays (red = to hit, blue = hit normal, green = no hit).
    g.send(f"cam {x - 6} {y - 12} {z + 7} {fx} {fy} {fz} 60")
    time.sleep(1.5)
    shot("raycast_car.png")
    g.send(f"cam {x} {y - 30} {z + 25} {x} {y} {z} 70")
    time.sleep(1.5)
    shot("raycast_overview.png")
    g.send("cam off")
    g.send(f"delete {veh}")

    # Live AI traffic from a kerb on Vespucci Blvd west of Legion Square: probe every car within 40 m from 12 m
    # above its current position (a web shot from a swinging Trevor) until three distinct cars were hit. Cars that
    # GTA currently simulates as "dummy" vehicles have no collision and are passed through (logged as miss).
    g.send("clear_lines")
    g.send("tp 128 -930 29.5 0", 60)
    x, y, z = g.vec(g.parse(g.send("state"))["pos"])
    hit_cars: dict[str, str] = {}
    deadline = time.time() + 60
    while len(hit_cars) < 3 and time.time() < deadline:
        for item in g.send("vehicles 40").split(";"):
            if not item:
                continue
            h, name, pos = item.split(":")
            if name == "SULTAN" or h in hit_cars:
                continue
            r = g.send(f"ray_to_entity {h} 0 0 12")
            hit_self = g.parse(r).get("entity") == h
            log(f"traffic_probe target={h}:{name} dist_to_trevor={math.dist(g.vec(pos), (x, y, z)):.1f} "
                f"{'HIT' if hit_self else 'miss'} " + r)
            if hit_self:
                hit_cars[h] = name
        time.sleep(0.5)
    assert len(hit_cars) == 3, f"only {len(hit_cars)} traffic cars hit"
    g.send(f"cam {x + 10} {y - 14} {z + 14} {x} {y + 4} {z} 70")
    time.sleep(1.0)
    shot("raycast_traffic.png")
    g.send("cam off")
    LOG.write_text("\n".join(out) + "\n")
    print(f"log: {LOG}")


if __name__ == "__main__":
    main()
