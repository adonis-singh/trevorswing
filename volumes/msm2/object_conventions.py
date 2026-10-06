"""What MSM2's swing volumes sit on in a set of tiles: buildings by height, and object classes (trees, street lights,
utility poles, billboards, water towers, signs) with the share of each that is marked and how.

For every tile: decode the ground-zone geometry of the tile and its 8 neighbours (measure_conventions.build_scene,
keeping the instance of every triangle), a 1 m top-down heightmap of the tile with the instance under each cell, and
the volumes of the 3 x 3 tiles.
  - Volume kinds: panel (flags bit1), slab (flags 1), point (largest full extent <= 2.5 m), box (the rest; flags 0, 16
    or 17).
  - What a volume sits on: the class of the instance whose world AABB overlaps the volume's AABB most (points: the
    smallest instance AABB containing the centre, 0.5 m pad).
  - Buildings: heightmap cells more than 3 m above the tile street whose top instance is not vegetation or a pole
    object, 4-connected where neighbouring heights differ by < 1 m (tiers.py's rule), >= 8 cells. Height = p90 of
    the cells minus the street. A building is wrapped when at least half of its boundary cells, sampled at mid height
    0.3 m outside the wall, lie within 1.5 m of a volume.
  - Objects: instances of the centre tile by family class. Marked = a volume whose centre lies in the instance AABB
    (0.5 m pad) or whose OBB contains the instance AABB centre.

Output data/gta/msm2_conventions/<label>_objects.json.
Usage: cd volumes/msm2 && ../.venv/bin/python object_conventions.py <label> tile ...
       ../.venv/bin/python object_conventions.py subset <label> <new label> tile ...   (summary of some of the tiles)
       ../.venv/bin/python object_conventions.py objects <label> <i>of<n> district ...  (objects only, model AABBs)
       ../.venv/bin/python object_conventions.py merge_objects <label> <n>
"""
import collections
import json
import re
import sys

import numpy as np
import open3d as o3d
from scipy import ndimage
from scipy.sparse import coo_matrix
from scipy.sparse.csgraph import connected_components

from analyze_conventions import frac, q
from measure_conventions import ATTACH, MARGIN, OUT, TILE, Geo, tile_cr, tile_name, tile_origin
from point_volumes import boxes, family

POINT_MAX = 2.5
CLASSES = (  # first match wins; the families each class collects are listed in the output
    ("tree", re.compile(r"^cg_tree|^cg_bush_tree|(^|_)tree(?!_grate)(s|_|$)")),
    ("vegetation", re.compile(r"bush|hedge|shrub|ivy|plant|vine|grass|flower")),
    ("water_tower", re.compile(r"water_?tower|water_?tank")),
    ("billboard", re.compile(r"billboard")),
    ("utility_pole", re.compile(r"wire_pole|utility_pole|power_pole|telephone_pole|telegraph|powerline")),
    ("street_light", re.compile(r"street_?light|streetlamp|lamp_?post|parking_lot_light|plaza_light|park_light|lamppost")),
    ("traffic_signal", re.compile(r"traffic_?light|signal")),
    ("sign", re.compile(r"sign")),
    ("antenna", re.compile(r"antenna|cell_tower|radio_?mast")),
    ("hvac", re.compile(r"hvac|chimney|vent|ac_unit|fan|cooling|chiller|skylight|roof_?access|rooftop_access|bulkhead")),
)
NOT_BUILDING = {"tree", "vegetation", "billboard", "utility_pole", "street_light", "traffic_signal", "sign", "antenna"}


def cls(fam):
    for name, rx in CLASSES:
        if rx.search(fam):
            return name
    return "building_or_other"


def scene(geo_tiles, tile):
    """Ray scene of the 3 x 3 tiles clipped to the tile + MARGIN, with per-triangle instance names."""
    c, r = tile_cr(tile)
    x0, z0 = tile_origin(tile)
    lo, hi = np.array([x0 - MARGIN, z0 - MARGIN]), np.array([x0 + TILE + MARGIN, z0 + TILE + MARGIN])
    Vs, Ts, fams, n = [], [], [], 0
    for dc in (-1, 0, 1):
        for dr in (-1, 0, 1):
            V, T, I, nm, _ = geo_tiles.get(tile_name(c + dc, r + dr))
            if not len(T):
                continue
            cen = V[T].mean(1)[:, [0, 2]]
            keep = np.all((cen >= lo) & (cen <= hi), axis=1)
            Vs.append(V)
            Ts.append(T[keep] + n)
            fams.append(np.array([family(x) for x in nm], dtype=object)[I[keep]] if len(nm) else np.zeros(0, object))
            n += len(V)
    sc = o3d.t.geometry.RaycastingScene()
    sc.add_triangles(o3d.core.Tensor(np.concatenate(Vs).astype(np.float32)), o3d.core.Tensor(np.concatenate(Ts).astype(np.uint32)))
    return sc, np.concatenate(fams)


def heightmap(sc, tri_fam, origin):
    x0, z0 = origin
    xs, zs = np.arange(x0 + 0.5, x0 + TILE, 1.0), np.arange(z0 + 0.5, z0 + TILE, 1.0)
    X, Z = np.meshgrid(xs, zs)
    P = np.stack([X.ravel(), np.full(X.size, 1000.0), Z.ravel()], 1).astype(np.float32)
    ans = sc.cast_rays(o3d.core.Tensor(np.concatenate([P, np.tile([0, -1, 0], (len(P), 1)).astype(np.float32)], 1)))
    t = ans["t_hit"].numpy()
    pid = ans["primitive_ids"].numpy()
    hit = np.isfinite(t)
    H = np.where(hit, 1000 - t, np.nan).reshape(X.shape)
    fam = np.full(X.size, "", object)
    fam[hit] = tri_fam[pid[hit]]
    return xs, zs, H, fam.reshape(X.shape)


def obb_contains(M, h, p, pad):
    loc = (p - M[3, :3]) @ M[:3, :3].T
    return np.all(np.abs(loc) <= h + pad, axis=-1)


def vol_aabb(M, h):
    c = np.array([[sx, sy, sz] for sx in (-1, 1) for sy in (-1, 1) for sz in (-1, 1)], np.float64) * h
    w = c @ M[:3, :3] + M[3, :3]
    return np.r_[w.min(0), w.max(0)]


def kind_of(flags, half):
    if flags & 2:
        return "panel"
    if flags == 1:
        return "slab"
    if 2 * half.max() <= POINT_MAX:
        return "point"
    return "box"


def buildings(xs, zs, H, fam, street, vols):
    """Per building (heightmap tier): height above street, footprint, wrapped share of its boundary."""
    rel = H - street
    bad = np.vectorize(lambda f: cls(f) in NOT_BUILDING)(fam)
    ok = np.isfinite(H) & (rel > 3.0) & ~bad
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
        hz = H[sl][m]
        top = float(np.percentile(hz, 90))
        edge = m & ~ndimage.binary_erosion(m, border_value=0)
        iy, ix = np.nonzero(edge)
        iy, ix = iy + sl[0].start, ix + sl[1].start
        # sample just outside each boundary cell toward its lowest 4-neighbour, at mid height
        pts = []
        for y, x in zip(iy, ix):
            best = None
            for dy, dx in ((0, 1), (0, -1), (1, 0), (-1, 0)):
                yy, xx = y + dy, x + dx
                if 0 <= yy < H.shape[0] and 0 <= xx < H.shape[1] and lab[yy, xx] != li:
                    hn = H[yy, xx] if np.isfinite(H[yy, xx]) else street
                    if best is None or hn < best[0]:
                        best = (hn, dy, dx)
            if best is None:
                continue
            lo = max(best[0], street)
            if H[y, x] - lo < 3.0:
                continue
            pts.append([xs[x] + 0.8 * best[2], 0.5 * (H[y, x] + lo), zs[y] + 0.8 * best[1]])
        if not pts:
            continue
        pts = np.array(pts)
        cov = np.zeros(len(pts), bool)
        for M, h, _, _ in vols:
            cov |= obb_contains(M, h, pts, 1.5)
        fams = collections.Counter(fam[sl][m])
        out.append({"height": round(top - street, 2), "cells": int(m.sum()), "wall_samples": len(pts),
                    "cover": round(float(cov.mean()), 3), "family": fams.most_common(1)[0][0]})
    return out


def mark_objects(tile, names, B, sel, vols, street):
    """Object rows for the instances `sel` (families `names`, world AABBs `B`): class, size and the volumes marking
    each (centre in the AABB with 0.5 m pad, or the volume contains the AABB centre)."""
    VM = np.array([v[0] for v in vols]).reshape(-1, 4, 4)
    VH = np.array([v[1] for v in vols]).reshape(-1, 3)
    VF, VI, VC = np.array([v[2] for v in vols]), np.array([v[3] for v in vols]), VM[:, 3, :3]
    bc = (B[:, :3] + B[:, 3:]) / 2
    rows = []
    for j in np.nonzero(sel)[0]:
        k = cls(names[j])
        if k in ("building_or_other", "vegetation", "hvac"):
            continue
        loc = np.einsum("nij,nj->ni", VM[:, :3, :3], bc[j] - VM[:, 3, :3])
        m = np.all((VC >= B[j, :3] - 0.5) & (VC <= B[j, 3:] + 0.5), 1) | np.all(np.abs(loc) <= VH + 0.5, 1)
        hit = [(int(VI[a]), int(VF[a]), kind_of(int(VF[a]), VH[a]), float(2 * VH[a].max()), float(VC[a, 1] - B[j, 4]))
               for a in np.nonzero(m)[0]]
        rows.append({"tile": tile, "family": names[j], "cls": k, "height": round(float(B[j, 4] - B[j, 1]), 2),
                     "base": round(float(B[j, 1] - street), 2), "width": round(float(max(B[j, 3] - B[j, 0], B[j, 5] - B[j, 2])), 2),
                     "xz": [round(float(bc[j, 0]), 2), round(float(bc[j, 2]), 2)], "marks": hit})
    return rows


def objects_only(label, part, districts):
    """Object rows only, from the built model AABBs (no mesh decode), for every tile of the districts; part = (i, n)
    takes every n-th tile from i. Writes <label>_part<i>_objects.json."""
    sv = np.load(ATTACH / "swing_volumes.npz")
    tnames = list(sv["tile_names"])
    tiles = json.loads((ATTACH / "tiles.json").read_text())
    sel = sorted(k for k, v in tiles.items() if v["district"] in districts and v["count"])[part[0]::part[1]]
    rows = []
    for ti, tile in enumerate(sel):
        c, r = tile_cr(tile)
        nb = [tile_name(c + dc, r + dr) for dc in (-1, 0, 1) for dr in (-1, 0, 1)]
        vidx = np.nonzero(np.isin(sv["tile_index"], [tnames.index(t) for t in nb if t in tnames]))[0]
        vols = [(sv["transform"][i].astype(np.float64), sv["half_extents"][i].astype(np.float64), int(sv["kind"][i]), int(i)) for i in vidx]
        nm, bx = boxes(tile)
        if not len(nm):
            continue
        rows += mark_objects(tile, [family(x) for x in nm], bx, np.ones(len(nm), bool), vols, float(np.percentile(bx[:, 1], 10)))
        print(f"{ti + 1}/{len(sel)} {tile}", flush=True)
    (OUT / f"{label}_part{part[0]}_objects.json").write_text(json.dumps({"objects": rows}))


def merge_objects(label, n):
    rows = sum((json.loads((OUT / f"{label}_part{i}_objects.json").read_text())["objects"] for i in range(n)), [])
    res = summarize_objects(rows)
    (OUT / f"{label}_objects.json").write_text(json.dumps({"summary": {"objects": res}, "objects": rows}))
    print(json.dumps(res, indent=1))


def wq(a, w, p):
    """Weighted quantile (cell-weighted building height)."""
    if not len(a):
        return 0.0
    o = np.argsort(a)
    c = np.cumsum(np.asarray(w, np.float64)[o])
    return round(float(np.asarray(a)[o][np.searchsorted(c, p * c[-1])]), 2)


def subset(src, dst, sel):
    """Summary of a subset of the tiles of an earlier run: <dst>_objects.json."""
    d = json.loads((OUT / f"{src}_objects.json").read_text())
    keep = lambda rows: [r for r in rows if r["tile"] in sel]
    pt = {t: v for t, v in d["tiles"].items() if t in sel}
    res = summarize(pt, keep(d["volumes"]), keep(d["objects"]), keep(d["buildings"]))
    (OUT / f"{dst}_objects.json").write_text(json.dumps({"summary": res, "tiles": pt, "volumes": keep(d["volumes"]),
                                                         "objects": keep(d["objects"]), "buildings": keep(d["buildings"])}))
    print(json.dumps(res, indent=1))


def main():
    """argv: <label> tile ... | subset <src label> <dst label> tile ... | objects <label> <i>of<n> district ...
    | merge_objects <label> <n>"""
    if sys.argv[1] == "subset":
        return subset(sys.argv[2], sys.argv[3], set(sys.argv[4:]))
    if sys.argv[1] == "objects":
        return objects_only(sys.argv[2], tuple(int(x) for x in sys.argv[3].split("of")), set(sys.argv[4:]))
    if sys.argv[1] == "merge_objects":
        return merge_objects(sys.argv[2], int(sys.argv[3]))
    label, sel = sys.argv[1], sys.argv[2:]
    sv = np.load(ATTACH / "swing_volumes.npz")
    tnames = list(sv["tile_names"])
    geo = Geo(keep=24)
    per_tile, vol_rows, obj_rows, bld_rows = {}, [], [], []
    for ti, tile in enumerate(sel):
        c, r = tile_cr(tile)
        x0, z0 = tile_origin(tile)
        nb = [tile_name(c + dc, r + dr) for dc in (-1, 0, 1) for dr in (-1, 0, 1)]
        vidx = np.nonzero(np.isin(sv["tile_index"], [tnames.index(t) for t in nb if t in tnames]))[0]
        vols = [(sv["transform"][i].astype(np.float64), sv["half_extents"][i].astype(np.float64), int(sv["kind"][i]), int(i)) for i in vidx]
        own = set(np.nonzero(sv["tile_index"] == tnames.index(tile))[0].tolist())
        sc, tri_fam = scene(geo, tile)
        xs, zs, H, fam = heightmap(sc, tri_fam, (x0, z0))
        street = float(np.nanpercentile(H, 10))
        # instances of the 3 x 3 tiles (built AABBs), the centre tile's flagged
        names, boxes, centre = [], [], []
        for t in nb:
            _, _, _, nm, bx = geo.get(t)
            names += [family(x) for x in nm]
            boxes.append(bx.reshape(-1, 6))
            centre += [t == tile] * len(nm)
        B = np.concatenate(boxes)
        centre = np.array(centre)
        okb = np.all(np.isfinite(B), 1)
        bvol = np.prod(B[:, 3:] - B[:, :3], 1)
        bc = (B[:, :3] + B[:, 3:]) / 2
        # what each of the tile's own volumes sits on
        kinds = collections.Counter()
        for M, h, f, i in vols:
            if i not in own:
                continue
            k = kind_of(f, h)
            kinds[k] += 1
            C = M[3, :3]
            if k == "point":
                inside = okb & np.all((C >= B[:, :3] - 0.5) & (C <= B[:, 3:] + 0.5), 1)
                j = int(np.argmin(np.where(inside, bvol, np.inf))) if inside.any() else -1
            else:
                a = vol_aabb(M, h)
                ov = np.prod(np.clip(np.minimum(a[3:], B[:, 3:]) - np.maximum(a[:3], B[:, :3]), 0, None), 1)
                ov[~okb] = 0
                j = int(np.argmax(ov)) if ov.max() > 0 else -1
            row = {"tile": tile, "index": i, "flags": f, "kind": k, "size": [round(float(x), 2) for x in 2 * h],
                   "bottom": round(float(C[1] - h[1] - street), 2), "top": round(float(C[1] + h[1] - street), 2)}
            if j >= 0:
                row.update(family=names[j], cls=cls(names[j]), inst_h=round(float(B[j, 4] - B[j, 1]), 2),
                           inst_top=round(float(B[j, 4] - street), 2), top_gap=round(float(C[1] - B[j, 4]), 2),
                           h_off=round(float(np.hypot(C[0] - bc[j, 0], C[2] - bc[j, 2])), 2))
            vol_rows.append(row)
        obj_rows += mark_objects(tile, names, B, centre & okb, vols, street)
        bl = buildings(xs, zs, H, fam, street, [v for v in vols])
        for b in bl:
            b["tile"] = tile
        bld_rows += bl
        rel = H - street
        per_tile[tile] = {"street": street, "volumes": len(own), "kinds": dict(kinds),
                          "built_frac(>3m)": round(float(np.mean(np.nan_to_num(rel) > 3)), 3),
                          "height_p90_built": round(float(np.nanpercentile(rel[rel > 3], 90)), 2) if (rel > 3).any() else 0.0,
                          "buildings": len(bl), "building_cells_frac": round(sum(b["cells"] for b in bl) / TILE ** 2, 3),
                          "building_height_p90": wq([b["height"] for b in bl], [b["cells"] for b in bl], 0.9)}
        print(f"{ti + 1}/{len(sel)} {tile} {per_tile[tile]}", flush=True)
    res = summarize(per_tile, vol_rows, obj_rows, bld_rows)
    (OUT / f"{label}_objects.json").write_text(json.dumps({"summary": res, "tiles": per_tile, "volumes": vol_rows,
                                                           "objects": obj_rows, "buildings": bld_rows}))
    print(json.dumps(res, indent=1))


def summarize(per_tile, vol_rows, obj_rows, bld_rows):
    n = len(per_tile)
    km2 = n * (TILE / 1000) ** 2
    res = {"tiles": n, "volumes": len(vol_rows), "volumes_per_km2": round(len(vol_rows) / km2, 1),
           "volumes_per_tile": q([t["volumes"] for t in per_tile.values()], (10, 25, 50, 75, 90)),
           "kinds": dict(collections.Counter(r["kind"] for r in vol_rows)),
           "kinds_per_km2": {k: round(v / km2, 1) for k, v in collections.Counter(r["kind"] for r in vol_rows).items()},
           "flags": dict(collections.Counter(str(r["flags"]) for r in vol_rows))}
    sits = collections.defaultdict(collections.Counter)
    for r in vol_rows:
        sits[r["kind"]][r.get("cls", "(nothing)")] += 1
    res["sits_on"] = {k: dict(v.most_common()) for k, v in sits.items()}
    res["sits_on_families"] = {k: collections.Counter(r.get("family") for r in vol_rows if r["kind"] == k).most_common(15)
                               for k in sits}
    for k in ("panel", "box", "point", "slab"):
        rs = [r for r in vol_rows if r["kind"] == k]
        if rs:
            res[f"{k}_geometry"] = {"top_above_street_m": q([r["top"] for r in rs], (1, 5, 10, 25, 50, 75, 95)),
                                    "bottom_above_street_m": q([r["bottom"] for r in rs], (5, 25, 50, 75, 95)),
                                    "size_x_m": q([r["size"][0] for r in rs]), "size_y_m": q([r["size"][1] for r in rs]),
                                    "size_z_m": q([r["size"][2] for r in rs])}
    # buildings by height band
    bands = {}
    for lo, hi in ((3, 6), (6, 9), (9, 12), (12, 20), (20, 40), (40, 1000)):
        bs = [b for b in bld_rows if lo <= b["height"] < hi]
        if bs:
            bands[f"{lo}-{hi}"] = {"buildings": len(bs), "wrapped_frac(cover>=0.5)": frac([b["cover"] >= 0.5 for b in bs]),
                                   "cover": q([b["cover"] for b in bs], (25, 50, 75)),
                                   "cells": q([b["cells"] for b in bs], (50,))["p50"]}
    res["buildings_by_height"] = bands
    res["objects"] = summarize_objects(obj_rows)
    return res


def summarize_objects(obj_rows):
    objs = {}
    for k in sorted({o["cls"] for o in obj_rows}):
        os_ = [o for o in obj_rows if o["cls"] == k]
        mk = [o for o in os_ if o["marks"]]
        e = {"instances": len(os_), "marked": len(mk), "marked_frac": frac([bool(o["marks"]) for o in os_]),
             "height_m": q([o["height"] for o in os_], (10, 50, 90)),
             "families": collections.Counter(o["family"] for o in os_).most_common(8),
             "marked_families": collections.Counter(o["family"] for o in mk).most_common(8)}
        hb = {}
        for lo, hi in ((0, 4), (4, 8), (8, 12), (12, 16), (16, 20), (20, 100)):
            s = [bool(o["marks"]) for o in os_ if lo <= o["height"] < hi]
            if s:
                hb[f"{lo}-{hi}"] = [len(s), frac(s)]
        e["marked_frac_by_height"] = hb
        if mk:
            marks = [m for o in mk for m in o["marks"]]
            e["volumes_per_marked"] = dict(collections.Counter(len(o["marks"]) for o in mk))
            e["mark_kinds"] = dict(collections.Counter(m[2] for m in marks))
            e["mark_flags"] = dict(collections.Counter(str(m[1]) for m in marks))
            e["mark_size_m"] = q([m[3] for m in marks], (10, 50, 90))
            e["mark_top_gap_m"] = q([m[4] for m in marks], (10, 50, 90))
            pos = np.array([o["xz"] for o in mk])
            if len(pos) > 1:
                d = np.linalg.norm(pos[:, None] - pos[None], axis=2)
                np.fill_diagonal(d, np.inf)
                e["nn_marked_to_marked_m"] = q(d.min(1), (10, 50, 90))
        objs[k] = e
    return objs


if __name__ == "__main__":
    main()
