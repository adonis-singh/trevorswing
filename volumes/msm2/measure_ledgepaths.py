"""Measure MSM2's baked LedgePaths against the Midtown geometry they sit on.

Per Midtown tile (ground zone + 8 neighbours ray-cast with Open3D, as in measure_conventions.py), for every
path decoded by ledgepaths.py, at the arc midpoint with its horizontal normal (perpendicular to the tangent;
for looping paths pointing away from the loop centroid):
  support   first surface below p + 0.3 up (0 = the path lies on a surface)
  drop_a/b  first surface below p + 0.3 up at p +/- 1 m along the normal (a = larger drop)
  sky       free distance straight up from p + 0.2
  y_street  height above the tile street level (10th percentile of a 3 m heightmap)
  model     name of the smallest centre-tile model instance whose AABB (+0.3 m) contains p
Per tile: a 1 m heightmap, its roof-edge cells (a 4-neighbour at least 6 m lower, cell at least 6 m above the
street), and the share of those cells within 1.5 m (XZ) and 2 m (Y) of each path category.

Output data/gta/msm2_conventions/<district>_ledgepaths{.npz,_tiles.json}.
Usage: cd volumes/msm2 && ../.venv/bin/python measure_ledgepaths.py midtown[/<i>of<n>] | merge midtown <n>
"""
import collections
import json
import sys
import time

import numpy as np

from measure_conventions import ATTACH, OUT, REPO, TILE, UP, Geo, build_scene, cast, tile_origin

LP = REPO / "data" / "msm2" / "ledgepaths" / "ledgepaths.npz"
EDGE_DROP = 6.0
CATS = ("ledge", "ledge_noparkour", "line4", "beam3", "beam2", "perch4", "launch", "perch1", "other")


def category(perch, interact, custom):
    if custom:
        return "launch"
    return {(0, 2): "ledge", (0, 3): "ledge_noparkour", (0, 4): "line4", (3, 1): "beam3", (2, 1): "beam2",
            (4, 0): "perch4", (4, 2): "perch4", (1, 0): "perch1"}.get((perch, interact), "other")


def mid_frame(p, looping):
    """Arc midpoint, unit tangent and horizontal normal of a polyline."""
    q = np.vstack([p, p[:1]]) if looping and len(p) > 2 else p
    seg = np.linalg.norm(np.diff(q, axis=0), axis=1)
    if len(q) < 2 or seg.sum() < 1e-4:
        return p.mean(0), np.array([1.0, 0, 0]), np.array([0, 0, 1.0])
    s = np.r_[0, np.cumsum(seg)]
    h = s[-1] / 2
    i = min(np.searchsorted(s, h, side="right") - 1, len(seg) - 1)
    t = (h - s[i]) / max(seg[i], 1e-6)
    m = q[i] + t * (q[i + 1] - q[i])
    tan = (q[i + 1] - q[i]) / max(seg[i], 1e-6)
    n = np.array([-tan[2], 0, tan[0]])
    n = n / max(np.linalg.norm(n), 1e-6)
    if looping and len(p) > 2:
        c = p.mean(0)
        if np.dot(m - c, n) < 0:
            n = -n
    return m, tan, n


def heightmap(sc, x0, z0, step):
    g = np.arange(step / 2, TILE, step)
    X, Z = np.meshgrid(x0 + g, z0 + g)
    t, _ = cast(sc, np.stack([X.ravel(), np.full(X.size, 1000.0), Z.ravel()], 1), -UP)
    return X, Z, (1000 - t).reshape(X.shape)


def main():
    if sys.argv[1] == "merge":
        district, n = sys.argv[2], int(sys.argv[3])
        parts = [np.load(OUT / f"{district}_part{i}_ledgepaths.npz") for i in range(n)]
        np.savez(OUT / f"{district}_ledgepaths.npz", **{k: np.concatenate([p[k] for p in parts]) for k in parts[0].files})
        tiles = {}
        for i in range(n):
            tiles.update(json.loads((OUT / f"{district}_part{i}_ledgepaths_tiles.json").read_text()))
        (OUT / f"{district}_ledgepaths_tiles.json").write_text(json.dumps(tiles, indent=1))
        return
    district, part = sys.argv[1], None
    if "/" in district:
        district, spec = district.split("/")
        part = tuple(int(x) for x in spec.split("of"))
    tiles = json.loads((ATTACH / "tiles.json").read_text())
    sel = sys.argv[2:] or sorted(k for k, v in tiles.items() if v["district"] == district and v["count"])
    if part:
        sel = sel[part[0]::part[1]]
        district = f"{district}_part{part[0]}"
    z = dict(np.load(LP))
    tnames = list(z["tile_names"])
    P, st, npts = z["points"].astype(np.float64), z["start"], z["npts"]
    cat_all = np.array([category(a, b, c) for a, b, c in zip(z["perch"], z["interact"], z["has_custom"])])
    geo = Geo()
    acc, per_tile, t0 = collections.defaultdict(list), {}, time.time()
    for ti, tile in enumerate(sel):
        built = build_scene(geo, tile)
        if built is None:
            continue
        sc, ntri, names, boxes = built
        x0, z0 = tile_origin(tile)
        _, _, H3 = heightmap(sc, x0, z0, 3.0)
        if not np.isfinite(H3).any():
            continue
        street = float(np.percentile(H3[np.isfinite(H3)], 10))
        idx = np.nonzero((z["tile"] == tnames.index(tile)) & (npts > 0))[0]
        M, N = [], []
        for i in idx:
            m, _, n = mid_frame(P[st[i]:st[i] + npts[i]], z["looping"][i])
            M.append(m)
            N.append(n)
        M, N = np.array(M).reshape(-1, 3), np.array(N).reshape(-1, 3)
        up3 = np.array([0, 0.3, 0])
        sup, _ = cast(sc, M + up3, -UP)
        da, _ = cast(sc, M + N + up3, -UP)
        db, _ = cast(sc, M - N + up3, -UP)
        sky, _ = cast(sc, M + np.array([0, 0.2, 0]), UP)
        swap = db > da
        da, db = np.where(swap, db, da) - 0.3, np.where(swap, da, db) - 0.3
        model = []
        for m in M:
            inside = np.all((boxes[:, :3] - 0.3 <= m) & (m <= boxes[:, 3:] + 0.3), axis=1)
            k = np.nonzero(inside)[0]
            if len(k):
                vol = np.prod(boxes[k, 3:] - boxes[k, :3], axis=1)
                model.append(names[k[np.argmin(vol)]])
            else:
                model.append("")
        acc["index"].append(idx)
        acc["mid"].append(M.astype(np.float32))
        acc["normal"].append(N.astype(np.float32))
        acc["support"].append((sup - 0.3).astype(np.float32))
        acc["drop_a"].append(da.astype(np.float32))
        acc["drop_b"].append(db.astype(np.float32))
        acc["sky"].append(sky.astype(np.float32))
        acc["y_street"].append((M[:, 1] - street).astype(np.float32))
        acc["model"].append(np.array(model, dtype="U96"))
        # roof-edge coverage on a 1 m heightmap
        X, Zg, H = heightmap(sc, x0, z0, 1.0)
        Hf = np.where(np.isfinite(H), H, street)
        low = np.full(H.shape, np.inf)
        for sh in ((1, 0), (-1, 0), (0, 1), (0, -1)):
            r = np.roll(Hf, sh, axis=(0, 1))
            low = np.minimum(low, r)
        edge = (Hf - low >= EDGE_DROP) & (Hf - street >= EDGE_DROP)
        edge[0, :] = edge[-1, :] = edge[:, 0] = edge[:, -1] = False
        E = np.stack([X[edge], Hf[edge], Zg[edge]], 1)
        cov = {}
        near = np.zeros(len(E), bool)
        tile_idx = np.nonzero(z["tile"] == tnames.index(tile))[0]
        for c in CATS:
            sel_c = tile_idx[cat_all[tile_idx] == c]
            if not len(sel_c) or not len(E):
                cov[c] = 0.0
                continue
            pts = np.concatenate([_densify(P[st[i]:st[i] + npts[i]], z["looping"][i]) for i in sel_c if npts[i]])
            hit = _near(E, pts)
            near |= hit
            cov[c] = float(hit.mean())
        per_tile[tile] = {"street_y": street, "triangles": ntri, "instances": len(names), "edge_cells": int(edge.sum()),
                          "edge_cover": cov, "edge_cover_any": float(near.mean()) if len(E) else 0.0,
                          "paths": {c: int((cat_all[tile_idx] == c).sum()) for c in CATS},
                          "length": {c: float(z["length"][tile_idx][cat_all[tile_idx] == c].sum()) for c in CATS},
                          "roof_area_6m": int((Hf - street >= EDGE_DROP).sum())}
        print(f"{ti + 1}/{len(sel)} {tile} paths {len(idx)} edge cells {int(edge.sum())} "
              f"cover {per_tile[tile]['edge_cover_any']:.2f} ({time.time() - t0:.0f}s)", flush=True)
    np.savez(OUT / f"{district}_ledgepaths.npz", **{k: np.concatenate(v) for k, v in acc.items()})
    (OUT / f"{district}_ledgepaths_tiles.json").write_text(json.dumps(per_tile, indent=1))


def _densify(p, looping, step=0.5):
    q = np.vstack([p, p[:1]]) if looping and len(p) > 2 else p
    out = [q[:1]]
    for a, b in zip(q[:-1], q[1:]):
        k = max(1, int(np.ceil(np.linalg.norm(b - a) / step)))
        out.append(a + (b - a) * (np.arange(1, k + 1)[:, None] / k))
    return np.concatenate(out)


def _near(E, pts, rxz=1.5, ry=2.0):
    from scipy.spatial import cKDTree
    tr = cKDTree(pts[:, [0, 2]])
    hit = np.zeros(len(E), bool)
    for j, nb in enumerate(tr.query_ball_point(E[:, [0, 2]], rxz)):
        if nb:
            hit[j] = np.any(np.abs(pts[nb, 1] - E[j, 1]) <= ry)
    return hit


if __name__ == "__main__":
    main()
