"""First-pass attach-candidate features from the extracted collision (format-neutral).

Outputs in data/gta/features/:
  edges.npz    horizontal ledge / roof edges (convex, with a drop of >= MIN_DROP beyond them)
  corners.npz  convex vertical building corners
  poles.json   tops of tall thin props (street lights, traffic signals, sign posts, masts)
  boxes.json   oriented building-tier boxes from the 1 m heightmap (stand-in for MSM2-style box volumes)
  summary.json counts and parameters
"""
import json
from pathlib import Path

import numpy as np
import open3d as o3d
from scipy import ndimage
from shapely.geometry import MultiPoint

import gta_collision as gc

OUT = gc.REPO / "data" / "gta" / "features"
WELD = 0.02          # m, vertex weld grid
UP_NZ = 0.85         # face normal z for walkable tops
WALL_NZ = 0.3        # |normal z| below this = wall
MIN_DROP = 2.0       # m, drop beyond an edge for it to count as a ledge
MIN_EDGE_LEN = 1.0   # m, after merging
MIN_CORNER_SPAN = 3.0
MIN_POLE_HEIGHT = 4.0
POLE_MAX_WIDTH = 1.5  # m, xy extent of the lower 60% of the prop
BUILDING_MIN_H = 6.0  # m above local ground for heightmap building cells


def weld(V):
    q = np.round(V / WELD).astype(np.int64) + (1 << 20)
    key = (q[:, 0] << 42) | (q[:, 1] << 21) | q[:, 2]
    uk, inv = np.unique(key, return_inverse=True)
    Vw = np.zeros((len(uk), 3), np.float64)
    Vw[inv] = V
    return Vw, inv


def cast(scene, origins, dirs):
    r = np.concatenate([origins, dirs], 1).astype(np.float32)
    return scene.cast_rays(o3d.core.Tensor(r))["t_hit"].numpy()


def edge_groups(Tw, nw):
    e = np.concatenate([Tw[:, [0, 1]], Tw[:, [1, 2]], Tw[:, [2, 0]]])
    f = np.tile(np.arange(len(Tw)), 3)
    a = e.min(1); b = e.max(1)
    key = a.astype(np.int64) * nw + b
    order = np.argsort(key, kind="stable")
    ks = key[order]
    starts = np.r_[0, np.nonzero(np.diff(ks))[0] + 1]
    counts = np.diff(np.r_[starts, len(ks)])
    return a[order], b[order], f[order], starts, counts


class UnionFind:
    def __init__(self, n):
        self.p = np.arange(n)

    def find(self, x):
        p = self.p
        r = x
        while p[r] != r:
            r = p[r]
        while p[x] != r:
            p[x], x = r, p[x]
        return r

    def union(self, a, b):
        ra, rb = self.find(a), self.find(b)
        if ra != rb:
            self.p[max(ra, rb)] = min(ra, rb)

    def groups(self):
        roots = np.array([self.find(i) for i in range(len(self.p))])
        order = np.argsort(roots, kind="stable")
        cuts = np.nonzero(np.diff(roots[order]))[0] + 1
        return np.split(order, cuts)


def ledge_edges(scene, Vw, Tw, n, cen, rec_of_face, hm):
    a, b, f, starts, counts = edge_groups(Tw, len(Vw))
    up = n[:, 2] > UP_NZ
    cand_u, cand_a, cand_b = [], [], []
    # manifold edges: up face next to a non-up face, convex
    s2 = starts[counts == 2]
    f0, f1 = f[s2], f[s2 + 1]
    for fu, fg in ((f0, f1), (f1, f0)):
        m = up[fu] & (n[fg, 2] < 0.5)
        mid = 0.5 * (Vw[a[s2[m]]] + Vw[b[s2[m]]])
        convex = np.einsum("ij,ij->i", cen[fu[m]] - mid, n[fg[m]]) < 0
        idx = s2[m][convex]
        cand_u.append(fu[m][convex]); cand_a.append(a[idx]); cand_b.append(b[idx])
    # open / non-manifold edges of up faces: decided by ray tests only
    so = np.nonzero(np.repeat(counts, counts) != 2)[0]
    so = so[up[f[so]]]
    cand_u.append(f[so]); cand_a.append(a[so]); cand_b.append(b[so])
    fu = np.concatenate(cand_u); ea = np.concatenate(cand_a); eb = np.concatenate(cand_b)
    p0, p1 = Vw[ea], Vw[eb]
    d = p1 - p0
    L = np.linalg.norm(d, axis=1)
    keep = L > 0.05
    fu, ea, eb, p0, p1, d, L = fu[keep], ea[keep], eb[keep], p0[keep], p1[keep], d[keep], L[keep]
    d /= L[:, None]
    o = np.cross(d, [0, 0, 1.0])
    on = np.linalg.norm(o, axis=1)
    keep = on > 0.5  # edge roughly horizontal
    fu, ea, eb, p0, p1, d, L, o = fu[keep], ea[keep], eb[keep], p0[keep], p1[keep], d[keep], L[keep], o[keep] / on[keep, None]
    mid = 0.5 * (p0 + p1)
    flip = np.einsum("ij,ij->i", cen[fu] - mid, o) > 0
    o[flip] *= -1
    print(f"  ledge candidates: {len(fu)}")
    # ray tests at 3 points along the edge: drop below the outward side, and no wall right next to it
    drops = np.full(len(fu), np.inf); blocked = np.zeros(len(fu), bool)
    down = np.tile([0, 0, -1.0], (len(fu), 1))
    for t in (0.2, 0.5, 0.8):
        p = p0 + (p1 - p0) * t
        tb = cast(scene, p + [0, 0, 0.25], o)
        blocked |= tb < 0.4
        td = cast(scene, p + o * 0.3 - [0, 0, 0.05], down)
        drops = np.minimum(drops, td + 0.05)
    # no surface below at all = edge of geometry buried under the terrain sheet
    ok = np.isfinite(drops) & (drops >= MIN_DROP) & ~blocked
    fu, ea, eb, p0, p1, d, o, drops = fu[ok], ea[ok], eb[ok], p0[ok], p1[ok], d[ok], o[ok], drops[ok]
    print(f"  ledge segments after ray tests: {len(fu)}")
    # merge collinear chains sharing welded vertices
    uf = UnionFind(len(fu))
    inc = {}
    for i, (va, vb) in enumerate(zip(ea, eb)):
        inc.setdefault(va, []).append(i); inc.setdefault(vb, []).append(i)
    for segs in inc.values():
        if len(segs) == 2:
            i, j = segs
            if abs(np.dot(d[i], d[j])) > np.cos(np.radians(8)) and np.dot(o[i], o[j]) > 0.95:
                uf.union(i, j)
    edges = []
    xs, ys = hm["x"], hm["y"]
    for idx in uf.groups():
        dd = d[idx[0]]
        pts = np.concatenate([p0[idx], p1[idx]])
        s = pts @ dd
        q0, q1 = pts[np.argmin(s)], pts[np.argmax(s)]
        length = float(np.linalg.norm(q1 - q0))
        if length < MIN_EDGE_LEN:
            continue
        m = 0.5 * (q0 + q1)
        oo = o[idx].mean(0); oo /= np.linalg.norm(oo)
        inner = m - oo * 0.5
        ix = np.clip(np.searchsorted(xs, inner[0]), 0, len(xs) - 1); iy = np.clip(np.searchsorted(ys, inner[1]), 0, len(ys) - 1)
        top_z = hm["z"][iy, ix]
        edges.append((q0, q1, oo, float(drops[idx].min()), bool(np.isfinite(top_z) and top_z < m[2] + 0.5),
                      int(rec_of_face[fu[idx[0]]]), length))
    return edges


def vertical_corners(scene, Vw, Tw, n, cen, rec_of_face):
    a, b, f, starts, counts = edge_groups(Tw, len(Vw))
    s2 = starts[counts == 2]
    f0, f1 = f[s2], f[s2 + 1]
    ea, eb = a[s2], b[s2]
    walls = (np.abs(n[f0, 2]) < WALL_NZ) & (np.abs(n[f1, 2]) < WALL_NZ)
    d = Vw[eb] - Vw[ea]
    L = np.linalg.norm(d, axis=1)
    vert = np.abs(d[:, 2]) > 0.9 * np.maximum(L, 1e-9)
    mid = 0.5 * (Vw[ea] + Vw[eb])
    convex = (np.einsum("ij,ij->i", cen[f0] - mid, n[f1]) < 0) & (np.einsum("ij,ij->i", cen[f1] - mid, n[f0]) < 0)
    sharp = np.einsum("ij,ij->i", n[f0], n[f1]) < np.cos(np.radians(25))
    m = walls & vert & convex & sharp & (L > 0.05)
    ea, eb, f0, f1 = ea[m], eb[m], f0[m], f1[m]
    print(f"  vertical corner edge candidates: {len(ea)}")
    uf = UnionFind(len(ea))
    inc = {}
    for i, (va, vb) in enumerate(zip(ea, eb)):
        inc.setdefault(va, []).append(i); inc.setdefault(vb, []).append(i)
    for segs in inc.values():
        for j in segs[1:]:
            uf.union(segs[0], j)
    out = []
    for idx in uf.groups():
        pts = np.concatenate([Vw[ea[idx]], Vw[eb[idx]]])
        z0, z1 = pts[:, 2].min(), pts[:, 2].max()
        if z1 - z0 < MIN_CORNER_SPAN:
            continue
        xy = pts[:, :2].mean(0)
        n0 = n[f0[idx[0]]]; n1 = n[f1[idx[0]]]
        bis = n0 + n1; bis[2] = 0; bis /= max(np.linalg.norm(bis), 1e-9)
        out.append((xy, float(z0), float(z1), n0, n1, bis, int(rec_of_face[f0[idx[0]]])))
    # clip the bottom to the surface just outside the corner; nothing below = buried under the terrain sheet
    if out:
        org = np.array([[c[0][0], c[0][1], c[2] - 0.05] for c in out]) + np.array([c[5] for c in out]) * 0.3
        tg = cast(scene, org, np.tile([0, 0, -1.0], (len(out), 1)))
        clipped = []
        for c, t in zip(out, tg):
            if not np.isfinite(t):
                continue
            z0 = max(c[1], c[2] - 0.05 - float(t))
            if c[2] - z0 >= MIN_CORNER_SPAN:
                clipped.append((c[0], z0) + c[2:])
        out = clipped
    # exposure: a horizontal ray outward along the bisector at mid height must not hit within 0.5 m
    if out:
        org = np.array([[c[0][0], c[0][1], 0.5 * (c[1] + c[2])] for c in out]) + np.array([c[5] for c in out]) * 0.05
        th = cast(scene, org, np.array([c[5] for c in out]))
        out = [c for c, t in zip(out, th) if not (t < 0.5)]
    return out


def primitive_poles(col):
    """Vertical capsules/cylinders baked into static .ybn collision, stacked pieces merged per record and xy."""
    recs = col.records
    kind = np.array([r["kind"] for r in recs])
    ok_rec = col.record_mask() & (kind == "ybn")
    a, b, r = col.prim_a.astype(np.float64), col.prim_b.astype(np.float64), col.prim_radius
    d = b - a
    L = np.linalg.norm(d, axis=1)
    vert = (np.abs(d[:, 2]) > 0.95 * np.maximum(L, 1e-9)) & (L > 0.5)
    sel = np.nonzero(ok_rec[col.prim_record] & vert & (col.prim_kind >= 3) & (col.prim_kind <= 4) & (r < 0.6))[0]
    groups = {}
    for i in sel:
        xy = 0.5 * (a[i, :2] + b[i, :2])
        key = (int(col.prim_record[i]), int(round(xy[0] / 0.3)), int(round(xy[1] / 0.3)))
        groups.setdefault(key, []).append(i)
    mats = col.index["materials"]
    res = []
    for (rec, _, _), idx in groups.items():
        idx = np.array(idx)
        z0 = float(min(a[idx, 2].min(), b[idx, 2].min()) - r[idx].max())
        z1 = float(max(a[idx, 2].max(), b[idx, 2].max()) + r[idx].max())
        if z1 - z0 < MIN_POLE_HEIGHT:
            continue
        xy = 0.5 * (a[idx, :2] + b[idx, :2]).mean(0)
        m = mats[int(np.bincount(col.prim_material[idx]).argmax())]
        res.append({"source": "ybn_primitive", "record": rec, "name": recs[rec]["name"], "material": m,
                    "tree_trunk": m == "TREE_BARK", "radius": float(r[idx].max()),
                    "base": [float(xy[0]), float(xy[1]), z0], "top": [float(xy[0]), float(xy[1]), z1], "height": z1 - z0})
    return res


def poles(col):
    res = []
    recs = col.records
    for r in recs:
        if r["kind"] != "entity" or r.get("scripted") or r.get("map_group"):
            continue
        v = col.vertices[r["vert_start"]:r["vert_start"] + r["vert_count"]]
        z0, z1 = v[:, 2].min(), v[:, 2].max()
        h = z1 - z0
        if h < MIN_POLE_HEIGHT:
            continue
        low = v[v[:, 2] < z0 + 0.6 * h]
        ext = low[:, :2].max(0) - low[:, :2].min(0)
        if ext.max() > POLE_MAX_WIDTH:
            continue
        axis = 0.5 * (low[:, :2].max(0) + low[:, :2].min(0))
        top = v[v[:, 2] > z1 - 0.75]
        far = top[np.argmax(np.linalg.norm(top[:, :2] - axis, axis=1))]
        res.append({
            "source": "entity", "record": r["id"], "name": r["name"],
            "base": [float(axis[0]), float(axis[1]), float(z0)],
            "top": [float(axis[0]), float(axis[1]), float(z1)],
            "height": float(h),
            "arm_tip": [float(x) for x in far],
            "arm_reach": float(np.linalg.norm(far[:2] - axis)),
        })
    return res


def ground_estimate(z):
    """Street-level surface: min over 5 m cells, 125 m grey opening, upsampled and smoothed."""
    zf = np.nan_to_num(z, nan=np.nanmin(z)).astype(np.float64)
    H, W = zf.shape
    k = 5
    pad = np.pad(zf, ((0, (-H) % k), (0, (-W) % k)), mode="edge")
    coarse = pad.reshape(pad.shape[0] // k, k, pad.shape[1] // k, k).min(axis=(1, 3))
    coarse = ndimage.grey_opening(coarse, size=(25, 25))
    g = np.repeat(np.repeat(coarse, k, 0), k, 1)[:H, :W]
    return ndimage.uniform_filter(g, 31), zf


def building_boxes(hm):
    xs, ys = hm["x"], hm["y"]
    ground, zf = ground_estimate(hm["z"])
    lab, _ = ndimage.label(zf - ground > BUILDING_MIN_H)
    boxes, rejected = [], 0
    for li, sl in enumerate(ndimage.find_objects(lab), start=1):
        m = lab[sl] == li
        if m.sum() < 60:
            continue
        zz = np.where(m, zf[sl], -np.inf)
        bins = np.floor(zf[sl][m] / 3.0)
        levels = sorted(float(np.median(zf[sl][m][bins == v])) for v, c in zip(*np.unique(bins, return_counts=True)) if c >= 40)
        base = float(np.median(ground[sl][m]))
        prev = {}
        for L in levels:
            pieces, npieces = ndimage.label(zz >= L - 1.0)
            cur = {}
            for pi in range(1, npieces + 1):
                yy, xx = np.nonzero(pieces == pi)
                if len(yy) < 40:
                    continue
                gx = xs[sl[1]][xx]; gy = ys[sl[0]][yy]
                pts = np.stack([gx, gy], 1)
                corners = np.concatenate([pts + [dx, dy] for dx in (-0.5, 0.5) for dy in (-0.5, 0.5)])
                c = np.array(MultiPoint(corners).minimum_rotated_rectangle.exterior.coords)[:4]
                e1 = c[1] - c[0]; e2 = c[2] - c[1]
                area = float(np.linalg.norm(e1) * np.linalg.norm(e2))
                fill = len(yy) / area
                if fill < 0.5:
                    rejected += 1
                    continue
                key = (int(round(area / 10)), int(round(c[:, 0].mean())), int(round(c[:, 1].mean())))
                if key in prev:
                    prev[key]["z_top"] = L
                    cur[key] = prev[key]
                    continue
                box = {
                    "building": li, "z_bottom": base, "z_top": L,
                    "center_xy": [float(c[:, 0].mean()), float(c[:, 1].mean())],
                    "axis_u": (e1 / np.linalg.norm(e1)).tolist(), "half_u": float(np.linalg.norm(e1) / 2),
                    "axis_v": (e2 / np.linalg.norm(e2)).tolist(), "half_v": float(np.linalg.norm(e2) / 2),
                    "footprint_fill": float(fill),
                }
                boxes.append(box)
                cur[key] = box
            prev = cur
    return boxes, rejected


def main():
    OUT.mkdir(parents=True, exist_ok=True)
    col = gc.load()
    hm = dict(np.load(gc.COLLISION_DIR / "heightmap_1m.npz"))
    mask = col.default_mask()
    V, T, tri_ids = col.subset(mask)
    scene = o3d.t.geometry.RaycastingScene()
    scene.add_triangles(o3d.core.Tensor(V.astype(np.float32)), o3d.core.Tensor(T.astype(np.uint32)))
    Vw, inv = weld(V.astype(np.float64))
    Tw = inv[T]
    nondeg = (Tw[:, 0] != Tw[:, 1]) & (Tw[:, 1] != Tw[:, 2]) & (Tw[:, 2] != Tw[:, 0])
    Tw = Tw[nondeg]; face_tri = tri_ids[nondeg]
    p = Vw[Tw]
    n = np.cross(p[:, 1] - p[:, 0], p[:, 2] - p[:, 0])
    area2 = np.linalg.norm(n, axis=1)
    ok = area2 > 1e-6
    Tw, face_tri, p, n, area2 = Tw[ok], face_tri[ok], p[ok], n[ok], area2[ok]
    n /= area2[:, None]
    cen = p.mean(1)
    # round primitives (sphere/capsule/cylinder/disc) are tessellated by cwextract; their facets are not real edges
    real = col.tri_prim[face_tri] <= 1
    Tw, face_tri, n, cen = Tw[real], face_tri[real], n[real], cen[real]
    rec_of_face = col.tri_record[face_tri]
    print(f"faces {len(Tw)}, welded verts {len(Vw)}")

    x0, x1, y0, y1 = col.index["region_xy"]
    inside = lambda p: x0 <= p[0] <= x1 and y0 <= p[1] <= y1
    edges = [e for e in ledge_edges(scene, Vw, Tw, n, cen, rec_of_face, hm) if inside(0.5 * (e[0] + e[1]))]
    np.savez_compressed(OUT / "edges.npz",
                        p0=np.array([e[0] for e in edges], np.float32), p1=np.array([e[1] for e in edges], np.float32),
                        outward=np.array([e[2] for e in edges], np.float32), drop=np.array([e[3] for e in edges], np.float32),
                        top_exposed=np.array([e[4] for e in edges]), record=np.array([e[5] for e in edges], np.int32),
                        length=np.array([e[6] for e in edges], np.float32))
    print(f"edges: {len(edges)}")

    corners = [c for c in vertical_corners(scene, Vw, Tw, n, cen, rec_of_face) if inside(c[0])]
    np.savez_compressed(OUT / "corners.npz",
                        xy=np.array([c[0] for c in corners], np.float32), z0=np.array([c[1] for c in corners], np.float32),
                        z1=np.array([c[2] for c in corners], np.float32), n0=np.array([c[3] for c in corners], np.float32),
                        n1=np.array([c[4] for c in corners], np.float32), outward=np.array([c[5] for c in corners], np.float32),
                        record=np.array([c[6] for c in corners], np.int32))
    print(f"corners: {len(corners)}")

    pl = [p for p in poles(col) if inside(p["top"])]
    pp = [p for p in primitive_poles(col) if inside(p["top"])]
    (OUT / "poles.json").write_text(json.dumps(pl + pp))
    print(f"poles: {len(pl)} props, {len(pp)} from ybn primitives ({sum(p['tree_trunk'] for p in pp)} tree trunks)")

    bx, rejected = building_boxes(hm)
    bx = [b for b in bx if inside(b["center_xy"])]
    (OUT / "boxes.json").write_text(json.dumps(bx))
    print(f"boxes: {len(bx)} in {len(set(b['building'] for b in bx))} buildings, {rejected} non-box-like footprints skipped")

    E = np.load(OUT / "edges.npz")
    summary = {
        "params": {k: globals()[k] for k in ("WELD", "UP_NZ", "WALL_NZ", "MIN_DROP", "MIN_EDGE_LEN", "MIN_CORNER_SPAN",
                                              "MIN_POLE_HEIGHT", "POLE_MAX_WIDTH", "BUILDING_MIN_H")},
        "faces": int(len(Tw)),
        "edges": len(edges), "edges_top_exposed": int(E["top_exposed"].sum()),
        "edge_length_total_m": float(E["length"].sum()),
        "corners": len(corners), "poles_props": len(pl), "poles_ybn_primitives": len(pp),
        "poles_ybn_tree_trunks": sum(p["tree_trunk"] for p in pp), "boxes": len(bx),
        "buildings_with_boxes": len(set(b["building"] for b in bx)), "box_footprints_rejected_fill_lt_0.5": rejected,

    }
    (OUT / "summary.json").write_text(json.dumps(summary, indent=1))
    print(json.dumps(summary, indent=1))


if __name__ == "__main__":
    main()
