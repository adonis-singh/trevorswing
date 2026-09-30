#!/usr/bin/env python3
"""Los Santos start spots that match an MSM2 test set session's opening (side-by-side videos, sbs_host.py).

  sbs_spot.py [--dist 26.5] [--rise 30] [--drop 60] [--top 20]

MSM2's Peter sessions (save peter_tower) start standing on a flat roof; the first swing attaches to a taller
tower whose facade is ~26.5 m ahead (attach 22.5 m above the roof, wall crest ~30 m above it) across open air.
This searches GTA's 1 m collision heightmap (data/gta/collision/heightmap_1m.npz, volumes/) for flat roof cells at
least --drop m above the lowest ground within 60 m, and for each of 32 headings the first cell more than --rise m
above the roof: kept when it lies 20-35 m away, every cell before it past the roof's own edge is at least 15 m
below the roof, the roof extends at least 5 m in that heading and at least 10 m of open air separate its edge from
the facade. Prints the best --top spots as JSON lines
(GTA x, y, roof z, GTA heading in degrees, facade distance, facade rise, drop to the ground).
"""
import argparse
import json
import math
from pathlib import Path

import numpy as np

ROOT = Path(__file__).resolve().parents[2]


def main() -> None:
    ap = argparse.ArgumentParser()
    ap.add_argument("--dist", type=float, default=26.5)
    ap.add_argument("--rise", type=float, default=30.0)
    ap.add_argument("--drop", type=float, default=60.0)
    ap.add_argument("--top", type=int, default=20)
    a = ap.parse_args()
    hm = np.load(ROOT / "data/gta/collision/heightmap_1m.npz")
    xs, ys, z = hm["x"], hm["y"], hm["z"].astype(np.float64)
    z = np.where(np.isfinite(z), z, -1e9)
    H, W = z.shape
    step = 2
    # flat: max-min over a 5x5 block below 0.3 m
    from numpy.lib.stride_tricks import sliding_window_view
    win = sliding_window_view(np.pad(z, 2, mode="edge"), (5, 5))
    flat = (win.max(axis=(2, 3)) - win.min(axis=(2, 3))) < 0.3
    zg = np.where(z > -1e8, z, 1e9)
    ground = sliding_window_view(np.pad(zg, ((0, 0), (60, 60)), mode="edge"), 121, axis=1).min(axis=-1)
    ground = sliding_window_view(np.pad(ground, ((60, 60), (0, 0)), mode="edge"), 121, axis=0).min(axis=-1)
    out = []
    dirs = [(math.cos(2 * math.pi * k / 32), math.sin(2 * math.pi * k / 32)) for k in range(32)]
    for iy in range(60, H - 60, step):
        for ix in range(60, W - 60, step):
            z0 = z[iy, ix]
            if not flat[iy, ix]:
                continue
            g = ground[iy, ix]
            if z0 - g < a.drop:
                continue
            for dx, dy in dirs:
                edge = None
                hit = None
                ok = True
                for r in range(1, 40):
                    jx, jy = int(round(ix + dx * r)), int(round(iy + dy * r))
                    h = z[jy, jx]
                    if edge is None:
                        if abs(h - z0) < 0.5:
                            continue
                        edge = r
                        if edge < 5:
                            ok = False
                            break
                    if h > z0 + a.rise:
                        hit = r
                        break
                    if h > z0 - 15:
                        ok = False
                        break
                if not ok or hit is None or not 20 <= hit <= 35 or hit - edge < 10:
                    continue
                jx, jy = int(round(ix + dx * hit)), int(round(iy + dy * hit))
                rise = float(z[jy - 2:jy + 3, jx - 2:jx + 3].max() - z0)
                heading = (math.degrees(math.atan2(-dx, dy)) + 360) % 360
                score = abs(hit - a.dist) + abs(rise - a.rise) / 3
                out.append({"x": float(xs[ix]), "y": float(ys[iy]), "z": float(z0), "heading": round(heading, 1),
                            "facade_m": hit, "rise_m": round(rise, 1), "drop_m": round(float(z0 - g), 1),
                            "roof_run_m": edge, "score": round(score, 2)})
    out.sort(key=lambda s: s["score"])
    seen = []
    for s in out:
        if any(math.hypot(s["x"] - t["x"], s["y"] - t["y"]) < 40 for t in seen):
            continue
        seen.append(s)
        print(json.dumps(s))
        if len(seen) >= a.top:
            break


if __name__ == "__main__":
    main()
