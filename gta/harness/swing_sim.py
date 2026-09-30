#!/usr/bin/env python3
"""Offline search for a launch + rope swing that clears the recorded height map (data/gta/heights_legion.json).

Integrator matches the plugin's rope/free modes: gravity, outward radial velocity removed when taut, Baumgarte
term over 5 frames, 60 Hz. Phases: launch from the ground, rope attached at the apex to a point on the tower's
east face, release at a given frame after attaching, free flight to the ground. A trajectory is rejected when
the body (origin -1 m .. +0.8 m) comes within CLEAR metres of the map before landing.
"""
import itertools
import json
import math
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
M = json.loads((ROOT / "data/gta/heights_legion.json").read_text())
X0, Y0, STEP = M["xs"][0], M["ys"][0], 2.5
NX, NY = len(M["xs"]), len(M["ys"])
H = M["h"]
DT, G = 1 / 60, 9.81
CLEAR = 2.0
GROUND = 32.0


def height(x, y):
    i, j = round((x - X0) / STEP), round((y - Y0) / STEP)
    if not (0 <= i < NX and 0 <= j < NY):
        return 1e9
    return H[f"{X0 + STEP * i},{Y0 + STEP * j}"]


def max_height_near(x, y, r):
    n = math.ceil(r / STEP)
    return max(height(x + STEP * i, y + STEP * j) for i in range(-n, n + 1) for j in range(-n, n + 1))


def face_point(py, pz):
    """Tower east face from two raycast hits: passes (129.8, -873.6), normal (0.94, -0.34, 0)."""
    return (129.8 + 0.362 * (py + 873.6), py, pz)


def simulate(start, launch, pivot_yz, release):
    p, v = list(start), list(launch)
    phase, rope, pivot, t_rope = "launch", 0.0, None, 0
    path = []
    for f in range(900):
        v[2] -= G * DT
        if phase == "launch" and v[2] <= 0:
            phase, pivot, t_rope = "rope", face_point(*pivot_yz), f
            rope = math.dist(p, pivot)
        if phase == "rope" and f - t_rope >= release:
            phase = "free"
        if phase == "rope":
            r = [p[i] - pivot[i] for i in range(3)]
            l = math.hypot(*r)
            n = [c / l for c in r]
            if l >= rope:
                radial = sum(v[i] * n[i] for i in range(3))
                if radial > 0:
                    v = [v[i] - n[i] * radial for i in range(3)]
                v = [v[i] - n[i] * (l - rope) / (5 * DT) for i in range(3)]
        p = [p[i] + v[i] * DT for i in range(3)]
        path.append((phase, tuple(p)))
        if phase == "free" and p[2] - 1.0 < height(p[0], p[1]) + 0.05:
            return height(p[0], p[1]) < GROUND, p, pivot, rope, path
        if f > 10 and p[2] - 1.0 - CLEAR < max_height_near(p[0], p[1], CLEAR) and not (phase == "free" and p[2] < GROUND + 3):
            return False, p, pivot, rope, path
    return False, p, pivot, rope, path


def search():
    results = []
    for sx, sy, lvx, lvy, lvz, py, pz, rel in itertools.product(
        (150, 160, 170), (-835, -845), (0, 4), (-8, -12), (18, 24), (-885, -875, -865), (110, 125), range(30, 240, 10)
    ):
        start = (sx, sy, 30.5)
        ok, p, pivot, rope, path = simulate(start, (lvx, lvy, lvz), (py, pz), rel)
        if ok:
            travel = math.dist(start[:2], p[:2])
            results.append((travel, start, (lvx, lvy, lvz), pivot, rel, [round(c, 1) for c in p]))
    results.sort(key=lambda r: -r[0])
    return results


if __name__ == "__main__":
    res = search()
    for r in res[:15]:
        print(r)
    print(len(res), "clear trajectories")
