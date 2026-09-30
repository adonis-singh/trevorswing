#!/usr/bin/env python3
"""Control demo: physical launch, rope swing on a raycast attach point, release, kinematic arc onto a roof.

Sequence (Legion Square, along the east face of the 133 m tower, then onto the 86 m brick block):
  1. launch from the street north-east of the tower; the plugin integrates gravity and sets the velocity each
     frame, GTA resolves collisions (ragdoll off).
  2. at the apex a ray from Trevor to the tower face gives the attach point; `rope` constrains him to it.
  3. `release` at the simulated release point; ballistic flight into the square until he lands (ragdoll on).
  4. `arc`: scripted kinematic parabola onto the brick roof, with the smallest apex whose path raycasts clear.
Writes data/gta/ctl/swing_demo.csv (per-frame log) and data/gta/<prefix>_demo.log; screenshots in
data/screenshots/gta/swing_*.png taken in a background thread while the game runs at reduced time scale.
"""
import argparse
import csv
import itertools
import math
import subprocess
import threading
import time
from pathlib import Path

import gtactl as g

ROOT = Path(__file__).resolve().parents[2]
SHOTS = ROOT / "data/screenshots/gta"

# Parameters chosen with swing_sim.py against the recorded height map (clear for release +-20 frames).
START = (170.0, -835.0, 30.5, 180.0)
LAUNCH = (4.0, -12.0, 24.0)
ATTACH_AIM = (122.7, -885.0, 125.0)  # 3 m behind the tower's east face, so the ray ends on the face
RELEASE_Y = -903.7  # simulated position 180 frames after attaching
ROOF = (100.0, -928.0)
ARC_SECONDS = 3.0
CAM = (220.0, -880.0, 75.0, 30.0)  # line of sight to launch, swing, landing and attach point checked by raycast


def arc_point(a, b, apex, s):
    return tuple(a[i] + (b[i] - a[i]) * s + (4 * apex * s * (1 - s) if i == 2 else 0) for i in range(3))


def arc_hits(a, b, apex, segments=24):
    """Raycasts the kinematic arc in segments; returns the hits (SET_ENTITY_COORDS ignores collision)."""
    hits = []
    for k in range(segments):
        p = arc_point(a, b, apex, k / segments)
        q = arc_point(a, b, apex, (k + 1) / segments)
        r = g.parse(g.send("ray {} {} {} {} {} {}".format(*p, *q)))
        if r["hit"] == "1" and k < segments - 1:
            hits.append(r["pos"])
    return hits


def log(lines, s):
    print(s)
    lines.append(s)


class Shooter(threading.Thread):
    def __init__(self, prefix):
        super().__init__(daemon=True)
        self.prefix, self.stop, self.n = prefix, threading.Event(), 0

    def run(self):
        while not self.stop.is_set():
            path = SHOTS / f"{self.prefix}_{self.n:02d}.png"
            subprocess.run([str(ROOT / "gta/harness/gta.sh"), "shot", str(path)], check=True, capture_output=True)
            self.n += 1


def replay_rope(rows, pivot, rope_len):
    """Re-integrates the rope phase from its first logged frame with the logged frame times (same update as the
    plugin) and returns the largest position error against the logged game positions."""
    p = [float(rows[0][k]) for k in ("x", "y", "z")]
    v = [float(rows[0][k]) for k in ("vx", "vy", "vz")]
    worst = 0.0
    for r in rows[1:]:
        dt = float(r["dt"])
        p = [p[i] + v[i] * dt for i in range(3)]
        game = [float(r[k]) for k in ("x", "y", "z")]
        worst = max(worst, math.dist(p, game))
        v[2] -= 9.81 * dt
        rel = [p[i] - pivot[i] for i in range(3)]
        l = math.hypot(*rel)
        n = [c / l for c in rel]
        if l >= rope_len:
            radial = sum(v[i] * n[i] for i in range(3))
            if radial > 0:
                v = [v[i] - n[i] * radial for i in range(3)]
            v = [v[i] - n[i] * (l - rope_len) / (5 * dt) for i in range(3)]
    return worst


def check_log(lines, pivot, rope_len):
    rows = list(csv.DictReader(open(ROOT / "data/gta/ctl/swing_demo.csv")))
    modes = [k for k, _ in itertools.groupby(r["mode"] for r in rows)]
    log(lines, f"csv frames={len(rows)} mode sequence={' '.join(modes)}")
    assert modes == ["none", "free", "rope", "free", "none", "arc", "free", "none"], modes
    driven = [r for r in rows if r["mode"] != "none"]
    assert all(r["can_ragdoll"] == "0" and r["ragdoll"] == "0" for r in driven)
    assert rows[-1]["can_ragdoll"] == "1" and rows[-1]["ragdoll"] == "0"
    log(lines, f"driven frames={len(driven)} all can_ragdoll=0 ragdoll=0; after landing can_ragdoll=1")
    rope = [r for r in rows if r["mode"] == "rope"]
    log(lines, f"rope frames={len(rope)} replay max position error={replay_rope(rope, pivot, rope_len):.4f} m")


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--shots", action="store_true")
    ap.add_argument("--timescale", type=float, default=1.0)
    ap.add_argument("--ik", action="store_true", help="right-arm IK (SET_IK_TARGET part 4) to the pivot while on the rope")
    ap.add_argument("--prefix", default="swing")
    args = ap.parse_args()

    lines = []
    g.send("cam off")
    g.send("clear_lines")
    g.send(f"tp {START[0]} {START[1]} {START[2]} {START[3]}", 60)
    g.send("god 1")
    time.sleep(1.5)
    roof = g.vec(g.parse(g.send(f"ray {ROOF[0]} {ROOF[1]} 300 {ROOF[0]} {ROOF[1]} 0"))["pos"])
    log(lines, f"roof target {roof}")
    g.send(f"cam {CAM[0]} {CAM[1]} {CAM[2]} player {CAM[3]}")
    g.send("hud 0")
    g.send(f"native SET_TIME_SCALE v f:{args.timescale}")
    g.send("log swing_demo")
    shooter = Shooter(args.prefix)
    if args.shots:
        for p in SHOTS.glob(f"{args.prefix}_*.png"):
            p.unlink()
        shooter.start()
    time.sleep(0.5)

    log(lines, "launch " + g.send(f"launch {LAUNCH[0]} {LAUNCH[1]} {LAUNCH[2]}"))
    apex = g.parse(g.send("wait_apex", 20))
    pos = g.vec(apex["pos"])
    log(lines, f"apex pos={apex['pos']} vel={apex['vel']}")

    hit = g.parse(g.send(f"ray {pos[0]} {pos[1]} {pos[2]} {ATTACH_AIM[0]} {ATTACH_AIM[1]} {ATTACH_AIM[2]}"))
    assert hit["hit"] == "1" and hit["kind"] == "building", hit
    pivot = g.vec(hit["pos"])
    log(lines, f"attach pos={hit['pos']} normal={hit['normal']} dist={hit['dist']} {hit['kind']}")
    if args.ik:
        g.send(f"ik 4 {pivot[0]} {pivot[1]} {pivot[2]}")
    rope = g.send(f"rope {pivot[0]} {pivot[1]} {pivot[2]}")
    rope_len = float(g.parse(rope)["len"])
    log(lines, "rope " + rope)

    deadline = time.time() + 30
    while True:
        s = g.parse(g.send("state"))
        p = g.vec(s["pos"])
        if p[1] < RELEASE_Y:
            break
        assert time.time() < deadline, "swing did not reach the release point"
    rel = g.parse(g.send("release"))
    if args.ik:
        g.send("ik 0")
    log(lines, f"release pos={rel['pos']} vel={rel['vel']}")
    landed = g.parse(g.send("wait_landed", 60))
    log(lines, f"landed pos={landed['pos']} ragdoll_enabled_again mode={landed['mode']}")

    time.sleep(1.0)
    a = g.vec(g.parse(g.send("state"))["pos"])
    b = (roof[0], roof[1], roof[2] + 1.0)
    g.send("clear_lines")
    for apex in range(5, 60, 5):
        hits = arc_hits(a, b, apex)
        log(lines, f"arc check apex={apex} hits={len(hits)} {hits[:2]}")
        if not hits:
            break
    assert not hits, "no clear arc to the roof"
    t0 = time.time()
    done = g.send(f"arc {b[0]} {b[1]} {b[2]} {apex} {ARC_SECONDS}", 60)
    log(lines, f"{done} wall={time.time() - t0:.2f}s")
    landed = g.parse(g.send("wait_landed", 60))
    log(lines, f"roof landed pos={landed['pos']}")
    time.sleep(1.0)

    if args.shots:
        shooter.stop.set()
        shooter.join()
        g.send(f"cam {roof[0] + 16} {roof[1] - 14} {roof[2] + 7} player 50")
        time.sleep(1.5)
        subprocess.run([str(ROOT / "gta/harness/gta.sh"), "shot", str(SHOTS / f"{args.prefix}_roof.png")], check=True)
    g.send("log off")
    g.send("native SET_TIME_SCALE v f:1")
    g.send("hud 1")
    g.send("cam off")
    if args.shots:
        log(lines, f"screenshots: {shooter.n} x {SHOTS}/{args.prefix}_NN.png + {args.prefix}_roof.png")
    check_log(lines, pivot, rope_len)
    (ROOT / f"data/gta/{args.prefix}_demo.log").write_text("\n".join(lines) + "\n")


if __name__ == "__main__":
    main()
