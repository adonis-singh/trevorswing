"""GTA low towns against MSM2's low-rise tiles: the measurements of msm2/object_conventions.py (volume kinds and density,
what the volumes sit on, buildings wrapped by height band, objects marked by class) on GTA areas, for a volumes npz.

Reads one whole-map tile's inputs (TS_GTA_DATA: collision/, collision/heightmap_1m.npz, collision/entities.json) and a
volumes npz in gen_volumes_v1.py's layout (a tile's own, or merge_world.py's). Definitions as object_conventions.py, in
GTA axes (z up): kinds panel / slab / point / box; buildings = heightmap cells > 3 m above the ground estimate
(features.ground_estimate) whose top is not a tree or pole object, tiers.py's 4-connected |dh| < 1 m rule, >= 8 cells,
wrapped when half of the boundary samples (mid height, 0.8 m outside) lie within 1.5 m of a volume; gather = volumes
whose bounding sphere meets a 65 m sphere at the area street (p10) + 30 m, on a 16 m grid (analyze_conventions.py); objects =
default-state entities (HD placements, entities.json) by class, marked when a volume centre lies in the entity's world
AABB (0.5 m pad) or the volume contains the AABB centre.

Usage: TS_GTA_DATA=<tile dir> python volumes/compare_lowrise.py <volumes.npz> <out.json> name:cx:cy:half ...
"""
import collections
import json
import re
import sys

import numpy as np
from scipy import ndimage
from scipy.sparse import coo_matrix
from scipy.sparse.csgraph import connected_components

import features
import gta_collision as gc
from gen_volumes_v1 import MAST_RX, TREE_RX, quat_rotate

POINT_MAX = 2.5
GATHER_R = 65.0   # docs/re/attach-points.md: radius cfg+0x08 + 3, BroadSearchRadius 62
CLASSES = (  # GTA archetype names; first match wins
    ("tree", TREE_RX),
    ("water_tower", re.compile(r"water_?tower|water_?tank|watertank", re.I)),
    ("billboard", re.compile(r"billboard|billbd", re.I)),
    ("utility_pole", re.compile(r"telegraph|elec_?pole|power_?pole|pylon|wire_?pole", re.I)),
    ("street_light", re.compile(r"streetlight|street_light|lamppost|oldlight", re.I)),
    ("traffic_signal", re.compile(r"traffic", re.I)),
    ("sign", re.compile(r"sign", re.I)),
    ("antenna", MAST_RX),
)
NOT_BUILDING = {"tree", "billboard", "utility_pole", "street_light", "traffic_signal", "sign", "antenna"}


def cls(name):
    for k, rx in CLASSES:
        if rx.search(name):
            return k
    return "other"


def kind_of(flags, half):
    if flags & 2:
        return "panel"
    if flags == 1:
        return "slab"
    if 2 * half.max() <= POINT_MAX:
        return "point"
    return "box"


def q(a, ps=(10, 50, 90)):
    a = np.asarray(a, np.float64)
    a = a[np.isfinite(a)]
    return {"n": int(len(a)), **{f"p{p}": round(float(np.percentile(a, p)), 2) for p in ps}} if len(a) else {"n": 0}


def frac(m):
    return round(float(np.mean(m)), 3) if len(m) else None


def entity_box(e):
    lo, hi = np.array(e["bb_min"]), np.array(e["bb_max"])
    sxy, sz = e["scale_xy_z"]
    c = np.array([[x, y, z] for x in (lo[0], hi[0]) for y in (lo[1], hi[1]) for z in (lo[2], hi[2])]) * [sxy, sxy, sz]
    w = np.array([quat_rotate(e["rotation_xyzw"], p) for p in c]) + e["position"]
    return np.r_[w.min(0), w.max(0)]


def contains(VM, VH, p, pad):
    loc = np.einsum("nij,nj->ni", VM[:, :3, :3], p - VM[:, 3, :3])
    return np.all(np.abs(loc) <= VH + pad, 1)


def buildings(hm, rec_cls, VM, VH, area):
    xs, ys, H = hm["x"], hm["y"], hm["z"].astype(np.float64)
    ground, _ = features.ground_estimate(H)
    top_cls = np.where(hm["tri"] >= 0, rec_cls[np.maximum(hm["tri"], 0)], "")
    ok = np.isfinite(H) & (H - ground > 3.0) & ~np.isin(top_cls, list(NOT_BUILDING))
    x0, x1, y0, y1 = area
    ok &= ((xs >= x0) & (xs <= x1))[None, :] & ((ys >= y0) & (ys <= y1))[:, None]
    idx = np.arange(H.size).reshape(H.shape)
    Hf = np.nan_to_num(H).ravel()
    rows, cols = [], []
    for a, b in ((idx[:, :-1], idx[:, 1:]), (idx[:-1, :], idx[1:, :])):
        a, b = a.ravel(), b.ravel()
        m = ok.ravel()[a] & ok.ravel()[b] & (np.abs(Hf[a] - Hf[b]) < 1.0)
        rows.append(a[m])
        cols.append(b[m])
    r, c = np.concatenate(rows), np.concatenate(cols)
    _, lab = connected_components(coo_matrix((np.ones(len(r), np.int8), (r, c)), shape=(H.size, H.size)), directed=False)
    lab = lab.reshape(H.shape) + 1
    lab[~ok] = 0
    out = []
    for li, sl in enumerate(ndimage.find_objects(lab), start=1):
        if sl is None:
            continue
        m = lab[sl] == li
        if m.sum() < 8:
            continue
        iy, ix = np.nonzero(m)
        g = float(np.median(ground[iy + sl[0].start, ix + sl[1].start]))
        top = float(np.percentile(H[sl][m], 90))
        edge = m & ~ndimage.binary_erosion(m, border_value=0)
        pts = []
        for y, x in zip(*np.nonzero(edge)):
            y, x = y + sl[0].start, x + sl[1].start
            best = None
            for dy, dx in ((0, 1), (0, -1), (1, 0), (-1, 0)):
                yy, xx = y + dy, x + dx
                if 0 <= yy < H.shape[0] and 0 <= xx < H.shape[1] and lab[yy, xx] != li:
                    hn = H[yy, xx] if np.isfinite(H[yy, xx]) else g
                    if best is None or hn < best[0]:
                        best = (hn, dy, dx)
            if best is None:
                continue
            lo = max(best[0], g)
            if H[y, x] - lo < 3.0:
                continue
            pts.append([xs[x] + 0.8 * best[2], ys[y] + 0.8 * best[1], 0.5 * (H[y, x] + lo)])
        if not pts:
            continue
        pts = np.array(pts)
        near = np.nonzero(np.hypot(*(VM[:, 3, :2] - pts.mean(0)[:2]).T) < 150)[0]
        cov = np.zeros(len(pts), bool)
        for i in near:
            cov |= np.all(np.abs((pts - VM[i, 3, :3]) @ VM[i, :3, :3].T) <= VH[i] + 1.5, 1)
        out.append({"height": round(top - g, 2), "cells": int(m.sum()), "cover": round(float(cov.mean()), 3),
                    "xy": [round(float(xs[ix.mean().astype(int) + sl[1].start]), 1), round(float(ys[iy.mean().astype(int) + sl[0].start]), 1)]})
    return out


def area_report(name, cx, cy, half, v, ents, boxes, hm, rec_cls):
    area = (cx - half, cx + half, cy - half, cy + half)
    VM, VH = v["transform"].astype(np.float64), v["half_extents"].astype(np.float64)
    VF, labels = v["flags"].astype(int), [str(x) for x in v["label_names"]]
    C = VM[:, 3, :3]
    inside = (np.abs(C[:, 0] - cx) <= half) & (np.abs(C[:, 1] - cy) <= half)
    km2 = (2 * half / 1000) ** 2
    kinds = collections.Counter(kind_of(VF[i], VH[i]) for i in np.nonzero(inside)[0])
    res = {"square_m": 2 * half, "volumes": int(inside.sum()), "volumes_per_km2": round(inside.sum() / km2, 1),
           "kinds": dict(kinds), "kinds_per_km2": {k: round(n / km2, 1) for k, n in kinds.items()},
           "labels": dict(collections.Counter(labels[i] for i in v["label"][inside]))}
    # hunter gather (analyze_conventions.py): volumes whose bounding sphere meets a 65 m sphere at street + 30 m, 16 m grid
    xs, ys = hm["x"], hm["y"]
    street = float(np.nanpercentile(hm["z"][np.ix_((ys >= cy - half) & (ys <= cy + half), (xs >= cx - half) & (xs <= cx + half))], 10))
    R = np.linalg.norm(VH, axis=1)
    g = [int((np.linalg.norm(C - [x, y, street + 30.0], axis=1) < GATHER_R + R).sum())
         for x in np.arange(cx - half, cx + half, 16.0) for y in np.arange(cy - half, cy + half, 16.0)]
    res["gather_65m_at_street+30"] = q(g, (5, 50, 95))
    near = (np.abs(C[:, 0] - cx) <= half + 60) & (np.abs(C[:, 1] - cy) <= half + 60)
    bl = buildings(hm, rec_cls, VM[near], VH[near], area)
    bands = {}
    for lo, hi in ((3, 6), (6, 9), (9, 12), (12, 20), (20, 40), (40, 1000)):
        bs = [b for b in bl if lo <= b["height"] < hi]
        if bs:
            bands[f"{lo}-{hi}"] = {"buildings": len(bs), "wrapped_frac(cover>=0.5)": frac([b["cover"] >= 0.5 for b in bs]),
                                   "cells_p50": float(np.median([b["cells"] for b in bs]))}
    res["buildings_by_height"] = bands
    objs = collections.defaultdict(list)
    for e, b in zip(ents, boxes):
        c = (b[:3] + b[3:]) / 2
        if not (area[0] <= c[0] <= area[1] and area[2] <= c[1] <= area[3]):
            continue
        k = cls(e["name"])
        h = float(b[5] - b[2])
        if k == "other":
            if h >= 4.0:
                objs["other_tall(>=4m)"].append((e["name"], h, False))
            continue
        mk = np.all((C >= b[:3] - 0.5) & (C <= b[3:] + 0.5), 1) | contains(VM, VH, c, 0.5)
        objs[k].append((e["name"], h, bool(mk.any())))
    res["objects"] = {}
    for k, rows in sorted(objs.items()):
        fam = collections.Counter(re.sub(r"(_\d+[a-z]?)+$", "", n) for n, _, _ in rows)
        e = {"instances": len(rows), "marked_frac": frac([m for _, _, m in rows]), "height_m": q([h for _, h, _ in rows]),
             "families": fam.most_common(10)}
        hb = {}
        for lo, hi in ((0, 4), (4, 8), (8, 12), (12, 16), (16, 20), (20, 100)):
            s = [m for _, h, m in rows if lo <= h < hi]
            if s:
                hb[f"{lo}-{hi}"] = [len(s), frac(s)]
        e["marked_frac_by_height"] = hb
        res["objects"][k] = e
    return res


def main():
    v = np.load(sys.argv[1])
    col = gc.load()
    hm = dict(np.load(gc.COLLISION_DIR / "heightmap_1m.npz"))
    rec_cls = np.array([cls(r["name"]) if r["kind"] == "entity" else "" for r in col.records], object)[col.tri_record]
    ents = [e for e in json.loads((gc.COLLISION_DIR / "entities.json").read_text()) if not e["scripted"] and not e["map_group"]]
    boxes = [entity_box(e) for e in ents]
    out = {}
    for a in sys.argv[3:]:
        name, cx, cy, half = a.split(":")
        out[name] = area_report(name, float(cx), float(cy), float(half), v, ents, boxes, hm, rec_cls)
        print(name, json.dumps(out[name]), flush=True)
    with open(sys.argv[2], "w") as f:
        json.dump(out, f, indent=1)


if __name__ == "__main__":
    main()
