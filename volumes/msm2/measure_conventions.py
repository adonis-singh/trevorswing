"""Measure how MSM2's baked SwingVolumes relate to the Manhattan geometry they were built from.

For every Midtown tile: decode the tile's ground-zone geometry plus its 8 neighbours (clipped to the tile
+ 50 m), ray-cast it with Open3D, and measure each volume against the geometry. MSM2 space: Y up, metres.
Flag semantics are the ones read from the attach query (docs/re/attach-points.md section 4.1):
bit0 bottom face, bit1 +Z face only, bit3 anchor mode, bit4 two-sided sides + top face; 0 = 4 side faces.

Outputs (data/gta/msm2_conventions/<district>_*): panel.npz, box.npz, cube.npz, slab.npz (per-volume
measurements), tiles.json (per-tile density and building metrics), coverage.json.
Usage: python volumes/msm2/measure_conventions.py [district [tile ...]]
"""
import collections
import json
import re
import sys
import time
from pathlib import Path

import numpy as np
import open3d as o3d

import msm2geo as g

REPO = Path(__file__).resolve().parents[2]
ATTACH = REPO / "data" / "msm2" / "attach"
OUT = REPO / "data" / "gta" / "msm2_conventions"
TILE = 128.0
MARGIN = 50.0
UP = np.array([0.0, 1.0, 0.0])


def tile_cr(name):
    m = re.match(r"tile_([a-z]+)(\d+)$", name)
    ci = 0
    for ch in m.group(1):
        ci = ci * 26 + (ord(ch) - 96)
    return ci - 1, int(m.group(2))


def tile_name(c, r):
    s, c = "", c + 1
    while c:
        c, k = divmod(c - 1, 26)
        s = chr(97 + k) + s
    return f"tile_{s}{r:02d}"  # rows are written with two digits (tile_aa04)


def tile_origin(name):
    c, r = tile_cr(name)
    return -384.0 + (c - 8) * TILE, -384.0 + (r - 22) * TILE


class Geo:
    """Decoded tiles (float32), kept for reuse by neighbouring tiles."""

    def __init__(self, keep=16):
        self.cache = collections.OrderedDict()
        self.keep = keep

    def get(self, tile):
        if tile in self.cache:
            self.cache.move_to_end(tile)
            return self.cache[tile]
        z = g.tile_zone(tile)
        mids, inst = g.zone_instances(z) if z is not None else (None, [])
        if not inst:
            V, T, I, info = np.zeros((0, 3), np.float32), np.zeros((0, 3), np.int32), np.zeros(0, np.int32), []
        else:
            V, T, I, info = g.tile_geometry(tile)
        names = [n.split("\\")[-1] for n, _ in info]
        # instance world AABBs
        boxes = np.zeros((len(info), 6), np.float32)
        if len(T):
            tv = V[T.reshape(-1)].reshape(-1, 3, 3)
            lo, hi = tv.min(1), tv.max(1)
            order = np.argsort(I, kind="stable")
            Is = I[order]
            starts = np.r_[0, np.nonzero(np.diff(Is))[0] + 1]
            ids = Is[starts]
            boxes[:] = np.nan
            boxes[ids, :3] = np.minimum.reduceat(lo[order], starts)
            boxes[ids, 3:] = np.maximum.reduceat(hi[order], starts)
        entry = (V.astype(np.float32), T.astype(np.int32), I, names, boxes)
        self.cache[tile] = entry
        while len(self.cache) > self.keep:
            self.cache.popitem(last=False)
        return entry


def build_scene(geo, tile):
    c, r = tile_cr(tile)
    x0, z0 = tile_origin(tile)
    lo = np.array([x0 - MARGIN, z0 - MARGIN])
    hi = np.array([x0 + TILE + MARGIN, z0 + TILE + MARGIN])
    Vs, Ts, names, boxes, n = [], [], [], [], 0
    for dc in (-1, 0, 1):
        for dr in (-1, 0, 1):
            V, T, I, nm, bx = geo.get(tile_name(c + dc, r + dr))
            if not len(T):
                continue
            cen = V[T].mean(1)[:, [0, 2]]
            keep = np.all((cen >= lo) & (cen <= hi), axis=1)
            Vs.append(V)
            Ts.append(T[keep] + n)
            n += len(V)
            if dc == 0 and dr == 0:
                names, boxes = nm, bx
    if not Vs:
        return None
    V = np.concatenate(Vs)
    T = np.concatenate(Ts)
    sc = o3d.t.geometry.RaycastingScene()
    sc.add_triangles(o3d.core.Tensor(V), o3d.core.Tensor(T.astype(np.uint32)))
    return sc, len(T), names, boxes


def cast(sc, org, d, tmax=1e4):
    org = np.asarray(org, np.float32).reshape(-1, 3)
    d = np.broadcast_to(np.asarray(d, np.float32), org.shape)
    r = np.concatenate([org, d], 1).astype(np.float32)
    ans = sc.cast_rays(o3d.core.Tensor(r))
    t = ans["t_hit"].numpy()
    nrm = ans["primitive_normals"].numpy()
    t[t > tmax] = np.inf
    return t, nrm


def runs(mask, start):
    """Contiguous run of True in a 1-D mask containing index start (allows 1-sample gaps); (lo, hi) or None."""
    if not mask[start]:
        return None
    lo = start
    while lo - 1 >= 0 and (mask[lo - 1] or (lo - 2 >= 0 and mask[lo - 2])):
        lo -= 1
    hi = start
    while hi + 1 < len(mask) and (mask[hi + 1] or (hi + 2 < len(mask) and mask[hi + 2])):
        hi += 1
    return lo, hi


def measure_panels(sc, vols, street):
    """Facade panels: wall offset, vertical span vs facade, horizontal extent vs facade."""
    out = collections.defaultdict(list)
    for v in vols:
        M, h = v["transform"], v["half_extents"]
        X, Y, Z, C = M[0, :3], M[1, :3], M[2, :3], M[3, :3]
        hx, hy, hz = h
        us = np.array([-0.75, -0.35, 0, 0.35, 0.75]) * hx
        vs = np.array([-0.6, 0.0, 0.6]) * hy
        P = np.array([C + u * X + w * Y + 6 * Z for u in us for w in vs])
        t, n = cast(sc, P, -Z, 12)
        s = 6 - t
        hit = np.isfinite(t)
        facing = (n @ Z) > 0.3
        wall = np.median(s[hit]) if hit.sum() >= 5 else np.nan
        out["wall_hit_frac"].append(hit.mean())
        out["wall_s"].append(wall)                      # wall surface position along local Z (panel center = 0)
        out["wall_s_spread"].append(np.subtract(*np.percentile(s[hit], [90, 10])) if hit.sum() >= 5 else np.nan)
        out["wall_facing_frac"].append(facing[hit].mean() if hit.any() else np.nan)
        if not np.isfinite(wall):
            for k in ("facade_top", "facade_bottom", "roof_y", "street_y", "facade_u_lo", "facade_u_hi"):
                out[k].append(np.nan)
            continue
        base = C + (wall + 3.0) * Z
        # vertical profile at u = 0
        ys = np.arange(C[1] - hy - 6, C[1] + hy + 40, 0.5)
        P = np.array([base + (y - C[1]) * Y for y in ys])
        t, _ = cast(sc, P, -Z, 3.6)
        present = np.isfinite(t)
        k0 = int(np.argmin(np.abs(ys - C[1])))
        rr = runs(present, k0)
        out["facade_top"].append(ys[rr[1]] if rr else np.nan)
        out["facade_bottom"].append(ys[rr[0]] if rr else np.nan)
        # roof just inside the wall, street just outside
        t, _ = cast(sc, [C + (wall - 1.0) * Z + (hy + 80) * Y], -Y)
        out["roof_y"].append(C[1] + hy + 80 - t[0])
        t, _ = cast(sc, [C + (wall + 4.0) * Z + (-hy + 3) * Y], -Y, 60)
        out["street_y"].append(C[1] - hy + 3 - t[0])
        # horizontal profile at mid height
        uu = np.arange(-hx - 30, hx + 30.01, 0.5)
        P = np.array([base + u * X for u in uu])
        t, _ = cast(sc, P, -Z, 3.6)
        present = np.isfinite(t)
        rr = runs(present, int(np.argmin(np.abs(uu))))
        out["facade_u_lo"].append(uu[rr[0]] if rr else np.nan)
        out["facade_u_hi"].append(uu[rr[1]] if rr else np.nan)
    return {k: np.array(v, np.float32) for k, v in out.items()}


def measure_boxes(sc, vols, names, inst_boxes):
    out = collections.defaultdict(list)
    contents = []
    cen = (inst_boxes[:, :3] + inst_boxes[:, 3:]) / 2
    for v in vols:
        M, h = v["transform"], v["half_extents"]
        X, Y, Z, C = M[0, :3], M[1, :3], M[2, :3], M[3, :3]
        hx, hy, hz = h
        # geometry top inside the footprint
        P = np.array([C + a * hx * X + b * hz * Z + (hy + 200) * Y for a in (-0.6, 0, 0.6) for b in (-0.6, 0, 0.6)])
        t, _ = cast(sc, P, -Y)
        top = C[1] + hy + 200 - t
        out["geom_top"].append(np.nanmedian(np.where(np.isfinite(top), top, np.nan)))
        # surface just outside the base (support), 4 sides
        P = np.array([C + sgn * (e + 1.0) * A + (-hy + 0.5) * Y for A, e in ((X, hx), (Z, hz)) for sgn in (-1, 1)])
        t, _ = cast(sc, P, -Y, 300)
        sup = C[1] - hy + 0.5 - t
        out["outside_base_y"].append(np.nanmedian(np.where(np.isfinite(sup), sup, np.nan)))
        # side offsets: wall position relative to each side face, at mid height
        offs = []
        for A, e in ((X, hx), (Z, hz)):
            for sgn in (-1, 1):
                P = np.array([C + sgn * (e + 6) * A + w * hy * Y + q * B for w in (-0.5, 0, 0.5)
                              for B, f in ((Z, hz) if A is X else (X, hx),) for q in (-0.5 * f, 0, 0.5 * f)])
                t, _ = cast(sc, P, -sgn * A, 12)
                s = (e + 6) - t
                offs.append(np.nanmedian(np.where(np.isfinite(s), s, np.nan)) - e if np.isfinite(s).sum() >= 3 else np.nan)
        out["side_offset"].append(offs)
        # instances whose AABB centre lies inside the box (0.5 m slack)
        loc = (cen - C) @ np.stack([X, Y, Z], 1)
        inside = np.all(np.abs(loc) <= h + 0.5, axis=1)
        contents.append([names[i] for i in np.nonzero(inside)[0]])
    res = {k: np.array(v, np.float32) for k, v in out.items()}
    return res, contents


def measure_cubes(sc, vols, names, inst_boxes):
    """Nearest instance under each cube; offset of the cube centre from the instance AABB top."""
    out = collections.defaultdict(list)
    who = []
    ok = np.all(np.isfinite(inst_boxes), axis=1)
    for v in vols:
        C = v["transform"][3, :3]
        b = inst_boxes
        dx = np.maximum(np.maximum(b[:, 0] - C[0], C[0] - b[:, 3]), 0)
        dz = np.maximum(np.maximum(b[:, 2] - C[2], C[2] - b[:, 5]), 0)
        dh = np.hypot(dx, dz)
        top_gap = C[1] - b[:, 4]
        score = np.where(ok & (dh < 1.5) & (b[:, 4] - b[:, 1] > 2) & (top_gap > -6) & (top_gap < 6), np.abs(top_gap) + dh, np.inf)
        i = int(np.argmin(score))
        if np.isfinite(score[i]):
            who.append(names[i])
            out["top_gap"].append(top_gap[i])
            out["h_dist"].append(float(np.hypot(C[0] - (b[i, 0] + b[i, 3]) / 2, C[2] - (b[i, 2] + b[i, 5]) / 2)))
            out["inst_height"].append(b[i, 4] - b[i, 1])
            out["inst_width"].append(max(b[i, 3] - b[i, 0], b[i, 5] - b[i, 2]))
        else:
            who.append(None)
            for k in ("top_gap", "h_dist", "inst_height", "inst_width"):
                out[k].append(np.nan)
        t, _ = cast(sc, [C + 0.6 * UP], -UP, 400)
        out["ground_below"].append(C[1] + 0.6 - t[0])
    return {k: np.array(v, np.float32) for k, v in out.items()}, who


def measure_slabs(sc, vols):
    """Bottom-face volumes (bridges): geometry underside and deck top relative to the box."""
    out = collections.defaultdict(list)
    for v in vols:
        M, h = v["transform"], v["half_extents"]
        X, Y, Z, C = M[0, :3], M[1, :3], M[2, :3], M[3, :3]
        P = np.array([C + a * h[0] * X + b * h[2] * Z for a in (-0.5, 0, 0.5) for b in (-0.5, 0, 0.5)])
        t, _ = cast(sc, P - (h[1] + 40) * Y, Y, 200)
        under = C[1] - h[1] - 40 + t
        t, _ = cast(sc, P + (h[1] + 40) * Y, -Y, 200)
        top = C[1] + h[1] + 40 - t
        t, _ = cast(sc, P - (h[1] + 0.05) * Y, -Y, 400)
        ground = C[1] - h[1] - 0.05 - t
        out["underside_y"].append(np.nanmedian(np.where(np.isfinite(under), under, np.nan)))
        out["deck_top_y"].append(np.nanmedian(np.where(np.isfinite(top), top, np.nan)))
        out["ground_y"].append(np.nanmedian(np.where(np.isfinite(ground), ground, np.nan)))
    return {k: np.array(v, np.float32) for k, v in out.items()}


def in_any(points, vols, pad):
    """Mask of points within `pad` of any oriented box."""
    hit = np.zeros(len(points), bool)
    for v in vols:
        M, h = v["transform"], v["half_extents"]
        R = M[:3, :3]
        loc = (points - M[3, :3]) @ R.T / np.maximum(np.linalg.norm(R, axis=1), 1e-9) ** 2
        hit |= np.all(np.abs(loc) <= h + pad, axis=1)
    return hit


def tile_metrics(sc, origin, vols, street):
    """Heightmap-based building metrics, facade coverage (ground-level vs setback faces), overhang coverage, for the
    128 m tile whose low (x, z) corner is `origin` (Y-up scene)."""
    x0, z0 = origin
    xs = np.arange(x0 + 0.5, x0 + TILE, 1.0)
    zs = np.arange(z0 + 0.5, z0 + TILE, 1.0)
    X, Zg = np.meshgrid(xs, zs)
    P = np.stack([X.ravel(), np.full(X.size, 1000.0), Zg.ravel()], 1)
    t, _ = cast(sc, P, -UP)
    H = (1000 - t).reshape(X.shape)
    H[~np.isfinite(H)] = street
    rel = H - street
    footprint = rel > 6
    res = {"footprint_m2": float(footprint.sum()), "mean_height": float(rel[footprint].mean()) if footprint.any() else 0.0,
           "max_height": float(rel.max())}
    # facade faces: height drops > 3 m between adjacent cells
    pts, kinds, area = [], [], 0.0
    for axis in (0, 1):
        a = H
        b = np.roll(H, -1, axis=axis)
        valid = np.ones_like(H, bool)
        if axis == 0:
            valid[-1, :] = False
        else:
            valid[:, -1] = False
        for hi_, lo_, sgn in ((a, b, 1), (b, a, -1)):
            m = valid & (hi_ - lo_ > 3)
            iy, ix = np.nonzero(m)
            area += float((hi_ - lo_)[m].sum())
            for fy in (0.25, 0.5, 0.75):
                y = lo_[m] + fy * (hi_[m] - lo_[m])
                px = xs[ix] + (0.5 if axis == 1 else 0) + (0.3 * sgn if axis == 1 else 0)
                pz = zs[iy] + (0.5 if axis == 0 else 0) + (0.3 * sgn if axis == 0 else 0)
                pts.append(np.stack([px, y, pz], 1))
                kinds.append(np.stack([lo_[m] - street > 6, np.full(m.sum(), fy)], 1))
    res["facade_area_m2"] = area
    if pts:
        pts = np.concatenate(pts)
        kinds = np.concatenate(kinds)
        cov = in_any(pts, vols, 1.5)
        setback = kinds[:, 0] > 0
        res["facade_samples"] = int(len(pts))
        res["facade_cov_ground_level"] = float(cov[~setback].mean()) if (~setback).any() else None
        res["facade_cov_setback"] = float(cov[setback].mean()) if setback.any() else None
        res["facade_samples_setback"] = int(setback.sum())
        bands = {}
        for lo, hi in ((0, 10), (10, 30), (30, 60), (60, 120), (120, 500)):
            m = (pts[:, 1] - street >= lo) & (pts[:, 1] - street < hi)
            bands[f"{lo}-{hi}"] = [int(m.sum()), float(cov[m].mean()) if m.any() else None]
        res["facade_cov_by_height"] = bands
    # overhangs: open space below a structure, seen by rays going up from street + 2 m
    P = np.stack([X.ravel(), np.full(X.size, street + 2.0), Zg.ravel()], 1)
    t, _ = cast(sc, P, UP, 400)
    under = street + 2 + t.reshape(X.shape)
    over = np.isfinite(under) & (under - street > 5) & (H - under > 0.2)
    res["overhang_m2"] = float(over.sum())
    if over.any():
        iy, ix = np.nonzero(over)
        pts = np.stack([xs[ix], under[over] - 0.5, zs[iy]], 1)
        res["overhang_cov_any"] = float(in_any(pts, vols, 1.0).mean())
        bottoms = [v for v in vols if v["flags"] & 1]
        res["overhang_cov_bottom_face"] = float(in_any(pts, bottoms, 1.0).mean()) if bottoms else 0.0
    return res


def merge(district, nparts):
    """Concatenate the outputs of `<district>/<i>of<n>` runs into the district's files."""
    parts = [f"{district}_part{i}" for i in range(nparts)]
    for k in ("panel", "box", "cube", "slab"):
        fs = [OUT / f"{p}_{k}.npz" for p in parts if (OUT / f"{p}_{k}.npz").exists()]
        if fs:
            ds = [dict(np.load(f)) for f in fs]
            np.savez(OUT / f"{district}_{k}.npz", **{kk: np.concatenate([d[kk] for d in ds]) for kk in ds[0]})
    for k in ("box_contents", "cube_instances"):
        (OUT / f"{district}_{k}.json").write_text(json.dumps(sum((json.loads((OUT / f"{p}_{k}.json").read_text()) for p in parts), [])))
    tiles = {}
    for p in parts:
        tiles.update(json.loads((OUT / f"{p}_tiles.json").read_text()))
    (OUT / f"{district}_tiles.json").write_text(json.dumps(tiles, indent=1))


def main():
    """argv: <district> [tile ...] | <district>/<i>of<n> (every n-th district tile from i, output <district>_part<i>)
    | merge <district> <n>."""
    if sys.argv[1] == "merge":
        return merge(sys.argv[2], int(sys.argv[3]))
    district = sys.argv[1]
    OUT.mkdir(parents=True, exist_ok=True)
    tiles = json.loads((ATTACH / "tiles.json").read_text())
    sv = np.load(ATTACH / "swing_volumes.npz")
    tnames = list(sv["tile_names"])
    part = None
    if "/" in district:
        district, spec = district.split("/")
        part = tuple(int(x) for x in spec.split("of"))
    sel_tiles = sys.argv[2:] or sorted(k for k, v in tiles.items() if v["district"] == district and v["count"])
    if part:
        sel_tiles = sel_tiles[part[0]::part[1]]
        district = f"{district}_part{part[0]}"
    geo = Geo()
    acc = {"panel": collections.defaultdict(list), "box": collections.defaultdict(list),
           "cube": collections.defaultdict(list), "slab": collections.defaultdict(list)}
    box_contents, cube_who, per_tile = [], [], {}
    t0 = time.time()
    for ti, tile in enumerate(sel_tiles):
        idx = np.nonzero(sv["tile_index"] == tnames.index(tile))[0]
        vols = [{"transform": sv["transform"][i].astype(np.float64), "half_extents": sv["half_extents"][i].astype(np.float64),
                 "flags": int(sv["kind"][i]), "index": int(i)} for i in idx]
        built = build_scene(geo, tile)
        if built is None:
            print(f"{ti + 1}/{len(sel_tiles)} {tile} no ground-zone geometry in the 3x3 neighbourhood, skipped", flush=True)
            continue
        sc, ntri, names, inst_boxes = built
        x0, z0 = tile_origin(tile)
        # street level: low percentile of a coarse heightmap
        gx = np.linspace(x0 + 4, x0 + TILE - 4, 24)
        GX, GZ = np.meshgrid(gx, np.linspace(z0 + 4, z0 + TILE - 4, 24))
        tt, _ = cast(sc, np.stack([GX.ravel(), np.full(GX.size, 1000.0), GZ.ravel()], 1), -UP)
        if not np.isfinite(tt).any():
            print(f"{ti + 1}/{len(sel_tiles)} {tile} no geometry inside the tile, skipped", flush=True)
            continue
        street = float(np.percentile(1000 - tt[np.isfinite(tt)], 10))
        groups = {"panel": [v for v in vols if v["flags"] & 2], "box": [v for v in vols if v["flags"] == 0],
                  "cube": [v for v in vols if v["flags"] & 16], "slab": [v for v in vols if v["flags"] == 1]}
        for k, vs in groups.items():
            if not vs:
                continue
            if k == "panel":
                m = measure_panels(sc, vs, street)
            elif k == "box":
                m, cont = measure_boxes(sc, vs, names, inst_boxes)
                box_contents += cont
            elif k == "cube":
                m, who = measure_cubes(sc, vs, names, inst_boxes)
                cube_who += who
            else:
                m = measure_slabs(sc, vs)
            for kk, arr in m.items():
                acc[k][kk].append(arr)
            acc[k]["index"].append(np.array([v["index"] for v in vs]))
            acc[k]["street"].append(np.full(len(vs), street, np.float32))
        met = tile_metrics(sc, tile_origin(tile), vols, street)
        met.update({"street_y": street, "triangles": ntri, "volumes": len(vols),
                    **{f"n_{k}": len(vs) for k, vs in groups.items()},
                    "n_instances": len(names), "n_kit_instances": sum(1 for n in names if "_mts_" in n or "building" in n)})
        per_tile[tile] = met
        print(f"{ti + 1}/{len(sel_tiles)} {tile} tris {ntri} vols {len(vols)} street {street:.1f} ({time.time() - t0:.0f}s)", flush=True)
    for k, d in acc.items():
        if d:
            np.savez(OUT / f"{district}_{k}.npz", **{kk: np.concatenate(v) for kk, v in d.items()})
    (OUT / f"{district}_box_contents.json").write_text(json.dumps(box_contents))
    (OUT / f"{district}_cube_instances.json").write_text(json.dumps(cube_who))
    (OUT / f"{district}_tiles.json").write_text(json.dumps(per_tile, indent=1))


if __name__ == "__main__":
    main()
