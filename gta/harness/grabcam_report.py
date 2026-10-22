#!/usr/bin/env python3
"""Is Trevor and the thing he pulls in the picture? A session's camera against the world csv, per frame.

  grabcam_report.py <session dir> [--csv trial_01] [--target <entity id>] [--margin 0.04] [--table]

For the rows of the web throw (host state web_whip) of a trial: Trevor's pelvis and head, and the thing's centre (the vehicle
the harness spawned: --target, else the vehicle of the world csv that comes closest to him), projected into the shown camera
(cam_* of the csv, lens cam_fov = the vertical FOV, 16:9), and the camera's step per frame (position m, view direction deg).
Prints: both-on-screen fraction from the state's start to the release and over the whole state, the longest run of frames
without the thing, the camera's distance to Trevor, the largest steps, and with --table one line per 6 frames.
The release is the first frame after the pull at which the thing is farther from Trevor than 1.15 times the circle (its least
distance in the state).
"""
import argparse
import csv
import math
from pathlib import Path

ASPECT = 16 / 9
PELVIS, HEAD = 0.0, 0.8  # the csv's z is the ped's origin (the pelvis); the head is about 0.8 m above it


def rows_of(path: Path) -> list[dict]:
    with open(path) as f:
        return list(csv.DictReader(f))


def basis(rx: float, rz: float):
    rx, rz = math.radians(rx), math.radians(rz)
    f = (-math.sin(rz) * math.cos(rx), math.cos(rz) * math.cos(rx), math.sin(rx))
    r = (math.cos(rz), math.sin(rz), 0.0)
    u = (r[1] * f[2] - r[2] * f[1], r[2] * f[0] - r[0] * f[2], r[0] * f[1] - r[1] * f[0])
    return f, r, u


def project(cam, rx, rz, fov_v, p):
    """(x, y) in the picture, -1 .. 1 at the edges, and the depth; depth <= 0: behind the camera."""
    f, r, u = basis(rx, rz)
    d = [p[i] - cam[i] for i in range(3)]
    zc = sum(d[i] * f[i] for i in range(3))
    if zc <= 0.05:
        return None, None, zc
    tv = math.tan(math.radians(fov_v) / 2)
    return (sum(d[i] * r[i] for i in range(3)) / zc / (tv * ASPECT), sum(d[i] * u[i] for i in range(3)) / zc / tv, zc)


def angle(a, b):
    dot = sum(x * y for x, y in zip(a, b))
    cross = (a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0])
    return math.degrees(math.atan2(math.sqrt(sum(c * c for c in cross)), dot))


def inside(x, y, margin):
    return x is not None and abs(x) <= 1 - margin and abs(y) <= 1 - margin


def report(sdir: Path, csv_name: str, target: int | None, margin: float, table: bool) -> dict:
    rows = rows_of(sdir / f"{csv_name}.csv")
    world = rows_of(sdir / f"{csv_name}_world.csv")
    veh: dict[int, dict[int, tuple]] = {}
    for w in world:
        if w["kind"] == "v":
            veh.setdefault(int(w["id"]), {})[int(w["frame"])] = (float(w["x"]), float(w["y"]), float(w["z"]))
    whip = [i for i, r in enumerate(rows) if r["host"] == "web_whip"]
    if not whip:
        raise SystemExit("no web_whip rows")
    a, b = whip[0], whip[-1]
    if target is None:
        best = None
        for vid, track in veh.items():
            d = min((math.dist(track[int(rows[i]["frame"])], (float(rows[i]["x"]), float(rows[i]["y"]), float(rows[i]["z"])))
                     for i in range(a, b + 1) if int(rows[i]["frame"]) in track), default=1e9)
            if best is None or d < best[0]:
                best = (d, vid)
        target = best[1]
    track = veh[target]
    n = b - a + 1
    pos = lambda i: (float(rows[i]["x"]), float(rows[i]["y"]), float(rows[i]["z"]))  # noqa: E731
    thing = lambda i: track.get(int(rows[i]["frame"]))  # noqa: E731
    dist = [math.dist(thing(i), pos(i)) if thing(i) else None for i in range(a, b + 1)]
    known = [d for d in dist if d is not None]
    circle = min(known) if known else 0.0
    release = b
    first = next((k for k, d in enumerate(dist) if d is not None and d <= circle * 1.02), None)
    if first is not None:
        release = next((a + k for k in range(first, n) if dist[k] is not None and dist[k] > circle * 1.15), b)
    out = {"target": target, "state_rows": n, "circle_m": round(circle, 1), "release_row": release - a}
    both = tv = th = 0
    longest = run = 0
    steps_p, steps_a, cam_dist = [], [], []
    if table:
        print("row  frame  cam->Trevor  Trevor(x,y)   thing(x,y,depth)   both")
    for i in range(a, b + 1):
        r = rows[i]
        cam = (float(r["cam_x"]), float(r["cam_y"]), float(r["cam_z"]))
        rx, rz, fv = float(r["cam_rx"]), float(r["cam_rz"]), float(r["cam_fov"])
        p = pos(i)
        px, py, _ = project(cam, rx, rz, fv, (p[0], p[1], p[2] + PELVIS))
        hx, hy, _ = project(cam, rx, rz, fv, (p[0], p[1], p[2] + HEAD))
        t = thing(i)
        tx = ty = td = None
        if t:
            tx, ty, td = project(cam, rx, rz, fv, t)
        trev = inside(px, py, margin) or inside(hx, hy, margin)
        thg = inside(tx, ty, margin)
        if i <= release:
            n_rel = release - a + 1
            tv += trev
            th += thg
            both += trev and thg
            run = 0 if thg else run + 1
            longest = max(longest, run)
        cam_dist.append(math.dist(cam, p))
        if i > a:
            q = rows[i - 1]
            cp = (float(q["cam_x"]), float(q["cam_y"]), float(q["cam_z"]))
            steps_p.append(math.dist(cam, cp))
            steps_a.append(angle(basis(rx, rz)[0], basis(float(q["cam_rx"]), float(q["cam_rz"]))[0]))
        if table and (i - a) % 6 == 0:
            fmt = lambda v: "  --  " if v is None else f"{v:6.2f}"  # noqa: E731
            print(f"{i - a:4d} {r['frame']} {cam_dist[-1]:8.2f} m   {fmt(px)} {fmt(py)}    {fmt(tx)} {fmt(ty)} {fmt(td)}   {int(trev and thg)}")
    m = release - a + 1
    out.update(frames_to_release=m, both_to_release=round(both / m, 3), trevor_to_release=round(tv / m, 3), thing_to_release=round(th / m, 3),
               longest_no_thing=longest, cam_to_trevor_min=round(min(cam_dist), 2), cam_to_trevor_max=round(max(cam_dist), 2),
               max_step_m=round(max(steps_p, default=0), 3), max_step_deg=round(max(steps_a, default=0), 3))
    # the state's whole length
    whole = sum(1 for i in range(a, b + 1) if thing(i) and inside(*project((float(rows[i]["cam_x"]), float(rows[i]["cam_y"]), float(rows[i]["cam_z"])), float(rows[i]["cam_rx"]), float(rows[i]["cam_rz"]), float(rows[i]["cam_fov"]), thing(i))[:2], margin))
    out["thing_whole_state"] = round(whole / n, 3)
    return out


def main() -> None:
    ap = argparse.ArgumentParser()
    ap.add_argument("session")
    ap.add_argument("--csv", default="trial_01")
    ap.add_argument("--target", type=int)
    ap.add_argument("--margin", type=float, default=0.04)
    ap.add_argument("--table", action="store_true")
    a = ap.parse_args()
    for k, v in report(Path(a.session), a.csv, a.target, a.margin, a.table).items():
        print(f"{k:20s} {v}")


if __name__ == "__main__":
    main()
