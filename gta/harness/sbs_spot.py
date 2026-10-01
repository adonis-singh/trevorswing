#!/usr/bin/env python3
"""GTA start spots for a side-by-side config (sbs_host.py, GOAL.md "Feel"): places the MSM2 hero path of the
config's recording on GTA's 1 m collision heightmap (data/gta/collision/heightmap_1m.npz, volumes/).

  sbs_spot.py sbs/<cfg>.json [--top 10]

The path (sidebyside.py export: feet position, state, swing attach point) over the config's window is taken relative
to the hero's position at script frame 0, mapped to GTA axes (msm2host/coords.h toGta) and turned so that its first
2 m of horizontal travel point along the GTA heading (sbs_host.py run aims the first stick row there). It is tried
on every flat roof cell (5x5 within 0.3 m, every 2 m) with 64 headings. Every 3rd frame is a check against the
heightmap around the hero's cell:
  ground states   one of the 3x3 cells within 1 m of the feet
  air states      the hero's cell at most 1 m above the feet (he is not inside a building) and in the heightmap
  wall states     one of the 3x3 cells at least 1 m above the feet
  attach points   a cell within 3 m (7x7) reaching the attach height less 2 m (first frame of each swing)
Spots rank by the script frame of their 3rd failed check (later is better), then by fewer failed checks, then by
more checks passed with tight tolerances (the hero's own cell: ground within 0.5 m, air at or below the feet; walls
at least 3 m above the feet; attach height less 1 m within 1.5 m). Prints JSON lines: "spot" for the config (x, y, roof z, heading, edge_back = heightmap distance to the first drop of more than
5 m along the heading, which sbs_host.py run's ray probe measures within 25 m), matched_to, misses, checks.
"""
import argparse
import csv
import json
import math
from pathlib import Path

import numpy as np
from numpy.lib.stride_tricks import sliding_window_view

import sbs_host

ROOT = sbs_host.ROOT
GROUND = {"", "Idle", "Run", "SprintMount", "JumpLand", "JumpLandIdle", "BeamEnter", "BeamMove", "BeamIdleChargeJump"}
WALL = {"WallCrawlIdle", "WallCrawlMove", "WallCrawlToWallRun", "WallGrasp", "WallRunAnimToWallRun", "WallRunCornerHook",
        "WallRunMove", "WallRunToWallCrawl", "WallRunTopCrest", "ScaledAnimToLedge"}
AIR = {"Jump", "Fall", "AirDive", "JumpDismount", "JumpOverLedge", "ParkourPivotToDismountJump", "Swing", "SwingJump",
       "WallRunJump", "WallRunLeap", "WebZip", "ZipToPointLaunch", "ScaledAnimToLedgeJump"}
KINDS = ("ground", "air", "wall", "attach")
NO_DATA = -1e9
PROBE_M = 25.0


def to_gta(m: np.ndarray) -> np.ndarray:
    return np.array([m[0], -m[2], m[1]])


def path_checks(cfg: dict) -> list[tuple[int, str, np.ndarray]]:
    """(script frame, kind, GTA offset from the frame 0 feet) for every check of the config's window."""
    export, s0 = sbs_host.msm2_export(ROOT / cfg["msm2"])
    rows = {int(r["frame"]) - s0: r for r in csv.DictReader(open(export))}
    vec = lambda r, ks: np.array([float(r[k]) for k in ks])
    p0 = vec(rows[0], ("px", "py", "pz"))
    out, attach = [], set()
    for s in range(cfg["window"][0], cfg["window"][1], 3):
        r = rows[s]
        st = r["state"].removeprefix("HeroState")
        kind = "ground" if st in GROUND else "wall" if st in WALL else "air" if st in AIR else None
        if kind is None:
            raise KeyError(f"script frame {s}: state {r['state']} has no check kind")
        out.append((s, kind, to_gta(vec(r, ("px", "py", "pz")) - p0)))
        if st == "Swing":
            a = vec(r, ("ax", "ay", "az"))
            if tuple(np.round(a, 1)) not in attach:
                attach.add(tuple(np.round(a, 1)))
                out.append((s, "attach", to_gta(a - p0)))
    return out


def turned(checks: list, heading_deg: float) -> np.ndarray:
    """(n, 3) cell offsets (dx, dy) and height offsets of the checks with the path's start direction on the heading."""
    g = np.array([c[2] for c in checks])
    u = next(v[:2] / np.linalg.norm(v[:2]) for v in g if np.linalg.norm(v[:2]) > 2)
    along, side = g[:, :2] @ u, g[:, :2] @ np.array([u[1], -u[0]])
    h = math.radians(heading_deg)
    f, r = np.array([-math.sin(h), math.cos(h)]), np.array([math.cos(h), math.sin(h)])
    xy = np.outer(along, f) + np.outer(side, r)
    return np.column_stack([np.round(xy).astype(int), g[:, 2]])


def main() -> None:
    ap = argparse.ArgumentParser()
    ap.add_argument("config")
    ap.add_argument("--top", type=int, default=10)
    a = ap.parse_args()
    cfg = json.loads(Path(a.config).read_text())
    checks = path_checks(cfg)
    kind = np.array([KINDS.index(c[1]) for c in checks])
    frame = np.array([c[0] for c in checks])
    hm = np.load(ROOT / "data/gta/collision/heightmap_1m.npz")
    x0, y0 = float(hm["x"][0]), float(hm["y"][0])
    z = hm["z"].astype(np.float64)
    z = np.where(np.isfinite(z), z, NO_DATA)
    reach = int(max(np.linalg.norm(c[2][:2]) for c in checks)) + 5
    zp = np.pad(z, reach, constant_values=NO_DATA)
    win = lambda n: sliding_window_view(np.pad(zp, n // 2, mode="edge"), (n, n))
    zmax3, zmax7 = win(3).max(axis=(2, 3)), win(7).max(axis=(2, 3))
    near = [(i, j) for i in (-1, 0, 1) for j in (-1, 0, 1)]
    w5 = win(5)
    flat = (w5.max(axis=(2, 3)) - w5.min(axis=(2, 3)) < 0.3) & (zp > NO_DATA / 2)
    cy, cx = np.nonzero(flat[reach:-reach:2, reach:-reach:2])
    cy, cx = cy * 2 + reach, cx * 2 + reach
    zc = zp[cy, cx]
    print(f"{len(checks)} checks over script frames {cfg['window']}, {len(cy)} roof cells x 64 headings", flush=True)
    best = []
    for k in range(64):
        heading = k * 360 / 64
        off = turned(checks, heading)
        alive = np.arange(len(cy))
        misses = np.zeros(len(cy), int)
        tight = np.zeros(len(cy), int)
        fail3 = np.full(len(cy), cfg["window"][1])
        for (dx, dy, dz), kd, fr in zip(off, kind, frame):
            iy, ix, feet = cy[alive] + int(dy), cx[alive] + int(dx), zc[alive] + dz
            if kd == 0:
                ok = np.any([np.abs(zp[iy + i, ix + j] - feet) <= 1 for i, j in near], axis=0)
                tok = np.abs(zp[iy, ix] - feet) <= 0.5
            elif kd == 1:
                cell = zp[iy, ix]
                ok, tok = (cell > NO_DATA) & (cell <= feet + 1), (cell > NO_DATA) & (cell <= feet)
            elif kd == 2:
                ok, tok = zmax3[iy, ix] >= feet + 1, zmax3[iy, ix] >= feet + 3
            else:
                ok, tok = zmax7[iy, ix] >= feet - 2, zmax3[iy, ix] >= feet - 1
            misses[alive[~ok]] += 1
            tight[alive[tok]] += 1
            out = alive[misses[alive] >= 3]
            fail3[out] = fr
            alive = alive[misses[alive] < 3]
        order = np.lexsort((-tight, misses, -fail3))[:200]
        best += [(int(fail3[i]), int(misses[i]), int(tight[i]), int(cy[i]), int(cx[i]), heading) for i in order]
    best.sort(key=lambda b: (-b[0], b[1], -b[2]))
    seen = []
    for f3, m, t, iy, ix, heading in best:
        x, y = x0 + ix - reach, y0 + iy - reach
        if any(math.hypot(x - t[0], y - t[1]) < 40 for t in seen):
            continue
        h = math.radians(heading)
        roof = zp[iy, ix]
        drop = next((d / 2 for d in range(1, int(PROBE_M * 2))
                     if zp[iy + round(math.cos(h) * d / 2), ix - round(math.sin(h) * d / 2)] < roof - 5), None)
        if drop is None:
            continue
        seen.append((x, y))
        spot = {"x": x, "y": y, "z": round(float(roof), 2), "heading": round(heading, 1), "edge_back": drop}
        print(json.dumps({"spot": spot, "matched_to": f3, "misses": m, "tight": t,
                          "checks": len(checks)}), flush=True)
        if len(seen) >= a.top:
            break


if __name__ == "__main__":
    main()
