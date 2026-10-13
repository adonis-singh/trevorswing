#!/usr/bin/env python3
"""The web throw of a vehicle (the hero's HeroStateWebYankAndThrow on it, msm2host::HostWebWhip; the vehicle's side is
ours) as a session script: spawns a vehicle in front of Trevor, holds Y toward it as the player does and reports how far
it was thrown (session.py [--attach] --owner X spin_check.py [--vehicle MODEL] [--dist M] [--hold S]).

Writes to $TS_SESSION_DIR: spin_sheet.jpg (a frame every 0.3 s) and prints the vehicle's distance from Trevor every
0.3 s, the throw's distance and the plugin's throw count. Exit 1 when the vehicle was not thrown.
"""
import argparse
import math
import os
import subprocess
import time
from pathlib import Path

import gtactl as g

HARNESS = Path(__file__).resolve().parent


def main() -> None:
    ap = argparse.ArgumentParser()
    ap.add_argument("--vehicle", default="blista")
    ap.add_argument("--dist", type=float, default=6.0, help="metres from Trevor to the vehicle")
    ap.add_argument("--seconds", type=float, default=9.0)
    ap.add_argument("--hold", type=float, default=2.2,
                    help="seconds Y is held: the state needs it for 1 s (the prepare clip); held on, the spin goes on to 3 loops")
    a = ap.parse_args()
    out = Path(os.environ["TS_SESSION_DIR"])
    g.send("play 1")
    g.send("god 1")
    st = g.parse(g.send("state"))
    x, y, z = map(float, st["pos"].split(","))
    h = math.radians(float(st["heading"]))
    fx, fy = -math.sin(h), math.cos(h)
    veh = g.parse(g.send(f"spawn_vehicle {a.vehicle} {x + fx * a.dist:.2f} {y + fy * a.dist:.2f} {z:.2f} "
                         f"{(float(st['heading']) + 90) % 360:.1f}", 60))["vehicle"]
    time.sleep(1.5)
    before = int(g.parse(g.send("web_spin"))["throws"])
    g.send("swing_own")  # MSM2 mode back on after the placement's hold
    time.sleep(1.0)
    g.send("pad buttons=Y")
    shots, dists = [], []
    t0 = time.time()
    held = True
    while time.time() - t0 < a.seconds:
        if held and time.time() - t0 >= a.hold:
            g.send("pad off")
            held = False
        v = g.vec(g.parse(g.send(f"entity {veh}"))["pos"])
        dists.append(math.dist(v, (x, y, z)))
        f = out / f"spin_{len(shots):03d}.png"
        subprocess.run([str(HARNESS / "gta.sh"), "shot", str(f)], check=False, capture_output=True)
        shots.append(f)
        time.sleep(max(0.0, 0.3 * len(shots) - (time.time() - t0)))
    spins = int(g.parse(g.send("web_spin"))["throws"]) - before
    print("distance from Trevor every 0.3 s:", " ".join(f"{d:.1f}" for d in dists))
    print(f"vehicle {a.vehicle}: thrown {spins}, ends {dists[-1]:.1f} m away, engine health",
          g.send(f"native GET_VEHICLE_ENGINE_HEALTH f i:{veh}"))
    subprocess.run(["magick", "montage", *map(str, shots[:24]), "-resize", "480x", "-tile", "6x", "-geometry", "+2+2",
                    str(out / "spin_sheet.jpg")], check=True)
    for f in shots:
        f.unlink()
    print("sheet:", out / "spin_sheet.jpg")
    g.send(f"delete {veh}")  # a kept game's next session starts without the wreck
    raise SystemExit(0 if spins == 1 and dists[-1] > 20 else 1)


if __name__ == "__main__":
    main()
