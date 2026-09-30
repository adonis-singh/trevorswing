#!/usr/bin/env python3
"""How often GTA halves an APPLY_FORCE_TO_ENTITY impulse, with the time-warp flag on and off. A Mule spawned 40 m up
(free fall, no ground contact) gets a mass-relative impulse of 5 m/s along x; dv is read one frame later. Run
through session.py; writes $TS_SESSION_DIR/impulse_halving.json.

usage: impulse_halving.py [--trials N]
"""
import argparse
import json
import os
import time
from pathlib import Path

import gtactl as g

SPOT = (195.0, -933.0, 30.7, 150.0)


def main() -> None:
    ap = argparse.ArgumentParser()
    ap.add_argument("--trials", type=int, default=20)
    args = ap.parse_args()
    g.send(f"tp {SPOT[0]} {SPOT[1]} {SPOT[2]} {SPOT[3]}", 60)
    out = {}
    for warp in (1, 0, 1, 0):
        dvs = out.setdefault(f"time_warp_{warp}", [])
        for _ in range(args.trials // 2):
            veh = int(g.parse(g.send(f"spawn_vehicle mule {SPOT[0]} {SPOT[1] + 16} {SPOT[2] + 40} 90"))["vehicle"])
            time.sleep(0.6)
            r = g.parse(g.send(f"force {veh} 5 0 0 1 1 {warp}"))
            dvs.append(round(g.vec(r["after"])[0] - g.vec(r["before"])[0], 3))
            g.send(f"delete {veh}")
    for k, dvs in out.items():
        half = sum(1 for d in dvs if abs(d - 2.5) < 0.2)
        full = sum(1 for d in dvs if abs(d - 5.0) < 0.2)
        print(f"{k}: full {full} half {half} other {len(dvs) - half - full} dv {dvs}")
    Path(os.environ["TS_SESSION_DIR"], "impulse_halving.json").write_text(json.dumps(out, indent=1))


if __name__ == "__main__":
    main()
