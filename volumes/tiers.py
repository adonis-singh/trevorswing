"""Building tiers of downtown Los Santos from the default-state 1 m heightmap, for the v1 volumes (gen_volumes_v1.py)
and the corner / ledge candidates (candidates.py).

1. Slabs: heightmap cells whose top is a thin slab (<= SLAB_MAX_THICK) with >= SLAB_MIN_GAP of open space below and
   open to the sides. A connected slab is a deck when >= DECK_ROAD_FRAC of its top is road surface, else a canopy
   when it is within CANOPY_MAX_GAP of the ground. Both are removed from the tier mask.
2. Tiers: cells more than TIER_MIN_ABOVE above the ground estimate, 4-connected where neighbouring heights differ by
   less than TIER_DH (sloped roofs stay one tier, steps split). Tiers under TIER_MIN_CELLS are dropped.
3. Outline of each tier (marching squares, holes included), simplified with SIMPLIFY m tolerance, kept as closed
   rings of edges. Along every edge, samples every metre compare the roof just inside (max over 0.6 and 1.2 m in)
   with the surface just outside (min over 1 and 2 m out). A facade run is where the roof is > FACADE_MIN_DROP higher,
   split where the roof height jumps by > RUN_JUMP. Runs meeting at an outline vertex are joined when the straight
   joined run stays within MERGE_DEV of the vertices it replaces (MSM2 panels span wall relief of ~2 m, conventions
   section 1), so one run is one facade face.
4. Street level per run: the lowest heightmap surface within 60 m outward (5 positions along the run, median),
   not below the ground estimate.
5. Wall plane per run: 3 x 3 horizontal rays toward the wall from 4 m out; the median hit moves the run onto the wall
   when at least 5 rays hit.
6. Per tier: top (p90 of its cells), ground (median street level of its runs, else the ground estimate under it), minimum rotated rectangle and the
   fraction of it the tier fills, support (median outside surface along the boundary) and roof_frac (share of
   boundary samples whose outside surface is more than ROOF_ABOVE above the ground).
"""
import contourpy
import numpy as np
import open3d as o3d
from scipy import ndimage
from scipy.sparse import coo_matrix
from scipy.sparse.csgraph import connected_components
from shapely.geometry import LineString, MultiPoint

import features
import gta_collision as gc

TIER_MIN_ABOVE = 3.0
TIER_DH = 1.0
TIER_MIN_CELLS = 8
SIMPLIFY = 1.5
MERGE_DEV = 1.5
FACADE_MIN_DROP = 3.0
RUN_JUMP = 2.5
MIN_RUN = 2.0
ROOF_ABOVE = 4.0
STREET_SAMPLES = np.arange(2.0, 61.0, 2.0)   # outward distances for a run's local street level

SLAB_MAX_THICK = 4.0
SLAB_MIN_GAP = 4.5
SLAB_MIN_CELLS = 12
DECK_ROAD_FRAC = 0.3
CANOPY_MAX_GAP = 15.0
ROAD = ("TARMAC", "TARMAC_PAINTED", "TARMAC_POTHOLE", "RUMBLE_STRIP")


def scene_of(V, T):
    sc = o3d.t.geometry.RaycastingScene()
    sc.add_triangles(o3d.core.Tensor(np.asarray(V, np.float32)), o3d.core.Tensor(np.asarray(T, np.uint32)))
    return sc


def cast(sc, org, d, tmax=np.inf):
    org = np.asarray(org, np.float32).reshape(-1, 3)
    d = np.broadcast_to(np.asarray(d, np.float32), org.shape)
    ans = sc.cast_rays(o3d.core.Tensor(np.concatenate([org, d], 1)))
    t = ans["t_hit"].numpy()
    t[t > tmax] = np.inf
    return t, ans["primitive_normals"].numpy()


def default_scene(col):
    """Ray scene of the default-state collision (static map + kept props), the same surface as heightmap_1m.npz."""
    V, T, _ = col.subset(col.default_mask())
    return scene_of(V, T)


# ---------------------------------------------------------------------------------------------------------------
def slabs(col, sc, hm):
    """(deck mask, canopy mask, underside z, ground z below) on the heightmap grid."""
    xs, ys, top = hm["x"], hm["y"], hm["z"]
    X, Y = np.meshgrid(xs, ys)
    ok = np.isfinite(top)
    P = np.stack([X[ok], Y[ok], top[ok] - 0.05], 1)
    t1, n1 = cast(sc, P, [0, 0, -1.0], 400.0)
    sheet = n1[:, 2] > 0.3                     # first hit faces up: the top was a one-sided sheet
    under = np.where(sheet, top[ok], top[ok] - 0.05 - t1)
    P2 = np.stack([X[ok], Y[ok], np.where(sheet, top[ok] - 0.05 - t1, under - 0.05)], 1)
    t2, _ = cast(sc, P2, [0, 0, -1.0], 400.0)
    ground = np.where(sheet, top[ok] - 0.05 - t1, under - 0.05 - t2)
    thick = top[ok] - under
    gap = under - ground
    cand = np.isfinite(t1) & np.isfinite(ground) & (thick <= SLAB_MAX_THICK) & (gap >= SLAB_MIN_GAP)
    # open space: at mid gap, at least 3 of 8 horizontal 25 m rays escape (rules out hollow building shells)
    ci = np.nonzero(cand)[0]
    esc = np.zeros(len(ci), int)
    zmid = 0.5 * (under[ci] + ground[ci])
    for a in np.arange(8) * np.pi / 4:
        t, _ = cast(sc, np.stack([X[ok][ci], Y[ok][ci], zmid], 1), [np.cos(a), np.sin(a), 0.0], 25.0)
        esc += ~np.isfinite(t)
    cand[ci[esc < 3]] = False
    mats = np.array(col.index["materials"])
    road = np.isin(mats[col.tri_material[np.maximum(hm["tri"][ok], 0)]], ROAD)

    def full(v, fill):
        a = np.full(top.shape, fill, v.dtype)
        a[ok] = v
        return a

    cand, road, under, ground = full(cand, False), full(road, False), full(under, np.nan), full(ground, np.nan)
    lab, nl = ndimage.label(cand, np.ones((3, 3), bool))
    sizes = np.bincount(lab.ravel())
    cand &= sizes[lab] >= SLAB_MIN_CELLS
    road_frac = np.r_[0.0, ndimage.mean(road, lab, np.arange(1, nl + 1))]
    deck = cand & (road_frac[lab] >= DECK_ROAD_FRAC)
    canopy = cand & ~deck & (under - ground <= CANOPY_MAX_GAP)
    return deck, canopy, under, ground


# ---------------------------------------------------------------------------------------------------------------
def tier_labels(H, ground, exclude):
    ok = np.isfinite(H) & (H - ground > TIER_MIN_ABOVE) & ~exclude
    idx = np.arange(H.size).reshape(H.shape)
    Hf = H.ravel()
    rows, cols = [], []
    for a, b in ((idx[:, :-1], idx[:, 1:]), (idx[:-1, :], idx[1:, :])):
        a, b = a.ravel(), b.ravel()
        m = ok.ravel()[a] & ok.ravel()[b] & (np.abs(Hf[a] - Hf[b]) < TIER_DH)
        rows.append(a[m])
        cols.append(b[m])
    r, c = np.concatenate(rows), np.concatenate(cols)
    g = coo_matrix((np.ones(len(r), np.int8), (r, c)), shape=(H.size, H.size))
    _, lab = connected_components(g, directed=False)
    lab = lab.reshape(H.shape) + 1
    lab[~ok] = 0
    sizes = np.bincount(lab.ravel())
    lab[sizes[lab] < TIER_MIN_CELLS] = 0
    _, lab = np.unique(lab, return_inverse=True)
    return lab.reshape(H.shape)


def sample(H, xs, ys, p):
    ix = np.clip(np.round(p[..., 0] - xs[0]).astype(int), 0, len(xs) - 1)
    iy = np.clip(np.round(p[..., 1] - ys[0]).astype(int), 0, len(ys) - 1)
    return H[iy, ix]


def rings(lab, tid, sl, xs, ys):
    """Simplified closed outline rings of tier `tid`: list of (V (k,2)) with V[0] == V[-1]."""
    m = np.pad(lab[sl] == tid, 1).astype(np.float64)
    out = []
    for ln in contourpy.contour_generator(z=m).lines(0.5):
        if len(ln) < 4:
            continue
        # contour coordinates are (col, row) in padded cell units; cell (r, c) centre = (xs[c], ys[r])
        pts = np.stack([xs[0] + (ln[:, 0] - 1 + sl[1].start), ys[0] + (ln[:, 1] - 1 + sl[0].start)], 1)
        simp = np.asarray(LineString(pts).simplify(SIMPLIFY).coords)
        if len(simp) >= 4:
            out.append(simp)
    return out


def edge_runs(H, lab, tid, xs, ys, a, b, n):
    """Facade runs along one outline edge: list of dicts (s0, s1 along the edge, top, outside) + all samples. The roof
    samples only count cells of the tier itself."""
    L = np.linalg.norm(b - a)
    u = (b - a) / L
    k = max(2, int(np.ceil(L)))
    s = (np.arange(k) + 0.5) * L / k
    p = a + s[:, None] * u
    own = [np.where(sample(lab, xs, ys, q) == tid, sample(H, xs, ys, q), np.nan) for q in (p - 0.6 * n, p - 1.2 * n)]
    inside = np.fmax(*own)
    outside = np.fmin(sample(H, xs, ys, p + 1.0 * n), sample(H, xs, ys, p + 2.0 * n))
    fac = np.isfinite(inside) & np.isfinite(outside) & (inside - outside > FACADE_MIN_DROP)
    runs, cur = [], []
    for j in range(k):
        if fac[j] and cur and abs(inside[j] - inside[cur[-1]]) > RUN_JUMP:
            runs.append(cur)
            cur = []
        if fac[j]:
            cur.append(j)
        elif cur:
            runs.append(cur)
            cur = []
    if cur:
        runs.append(cur)
    step = L / k
    out = []
    for r in runs:
        s0, s1 = max(0.0, s[r[0]] - step / 2), min(L, s[r[-1]] + step / 2)
        out.append({"s0": float(s0), "s1": float(s1), "top": float(np.median(inside[r])),
                    "outside": float(np.median(outside[r])), "n_samples": len(r)})
    return out, inside, outside


def merge_ring_runs(runs):
    """Join runs that meet at an outline vertex when the joined straight run stays within MERGE_DEV of every vertex
    it replaces and the roof heights agree within RUN_JUMP. `runs` are in ring order; each has a, b, top, outside,
    at_start, at_end, pts (outline points it covers). Cyclic."""
    if not runs:
        return []

    def joinable(p, q):
        if not (p["at_end"] and q["at_start"]) or abs(p["top"] - q["top"]) > RUN_JUMP:
            return False
        a, b = p["a"], q["b"]
        d = b - a
        L = np.linalg.norm(d)
        if L < 1e-6:
            return False
        nrm = np.array([d[1], -d[0]]) / L
        pts = np.array(p["pts"] + q["pts"])
        return np.abs((pts - a) @ nrm).max() <= MERGE_DEV and np.dot(p["b"] - p["a"], d) > 0 and np.dot(q["b"] - q["a"], d) > 0

    def join(p, q):
        w = p["len"] + q["len"]
        return {"a": p["a"], "b": q["b"], "top": (p["top"] * p["len"] + q["top"] * q["len"]) / w,
                "outside": min(p["outside"], q["outside"]), "at_start": p["at_start"], "at_end": q["at_end"],
                "pts": p["pts"] + q["pts"], "len": w, "n_hint": p["n_hint"] * p["len"] + q["n_hint"] * q["len"]}

    out = list(runs)
    changed = True
    while changed and len(out) > 1:
        changed = False
        i = 0
        while i < len(out) and len(out) > 1:
            j = (i + 1) % len(out)
            if joinable(out[i], out[j]):
                out[i] = join(out[i], out[j])
                del out[j]
                if j < i:
                    i -= 1
                changed = True
            else:
                i += 1
    return out


def snap_walls(sc, pieces):
    """Move each piece (a, b, n, outside, top) onto the wall plane measured by horizontal rays from 4 m out."""
    if not pieces:
        return
    org, dirs = [], []
    for pc in pieces:
        for fu in (0.2, 0.5, 0.8):
            for fz in (0.25, 0.5, 0.75):
                q = pc["a"] + fu * (pc["b"] - pc["a"]) + 4.0 * pc["n"]
                org.append([q[0], q[1], pc["outside"] + fz * (pc["top"] - pc["outside"])])
                dirs.append([-pc["n"][0], -pc["n"][1], 0.0])
    t, nrm = cast(sc, np.array(org), np.array(dirs), 8.0)
    t = t.reshape(len(pieces), 9)
    nz = np.abs(nrm[:, 2]).reshape(len(pieces), 9)
    for pc, tt, zz in zip(pieces, t, nz):
        hit = np.isfinite(tt)
        pc["wall_hits"] = int(hit.sum())
        pc["wall_nz"] = float(np.median(zz[hit])) if hit.any() else 1.0
        pc["wall_offset"] = 4.0 - float(np.median(tt[hit])) if hit.sum() >= 5 else 0.0
        pc["a"] = pc["a"] + pc["wall_offset"] * pc["n"]
        pc["b"] = pc["b"] + pc["wall_offset"] * pc["n"]


def extract(col, sc, hm):
    """Tiers with their outline rings, facade runs (snapped to the wall) and summary numbers."""
    xs, ys, H = hm["x"], hm["y"], hm["z"].astype(np.float64)
    ground, _ = features.ground_estimate(H)
    deck, canopy, under, slab_ground = slabs(col, sc, hm)
    lab = tier_labels(H, ground, deck | canopy)
    tiers, pieces = [], []
    for tid, sl in enumerate(ndimage.find_objects(lab), start=1):
        if sl is None:
            continue
        m = lab[sl] == tid
        iy, ix = np.nonzero(m)
        iy, ix = iy + sl[0].start, ix + sl[1].start
        hz = H[iy, ix]
        pts = np.stack([xs[ix], ys[iy]], 1)
        corners = np.concatenate([pts + [dx, dy] for dx in (-0.5, 0.5) for dy in (-0.5, 0.5)])
        rect = np.array(MultiPoint(corners).minimum_rotated_rectangle.exterior.coords)[:4]
        e1, e2 = rect[1] - rect[0], rect[2] - rect[1]
        if np.linalg.norm(e1) < np.linalg.norm(e2):
            e1, e2 = e2, e1
        t = {"id": tid, "cells": int(len(iy)), "top": float(np.percentile(hz, 90)), "ground": float(np.median(ground[iy, ix])),
             "rect_center": rect.mean(0), "rect_u": e1 / np.linalg.norm(e1), "rect_half": (float(np.linalg.norm(e1) / 2), float(np.linalg.norm(e2) / 2)),
             "rings": []}
        # towers standing inside a podium are holes in the podium's mask; they count as filled footprint
        t["fill"] = int(ndimage.binary_fill_holes(m).sum()) / (4 * t["rect_half"][0] * t["rect_half"][1])
        outs, ins = [], []
        for ri, ring in enumerate(rings(lab, tid, sl, xs, ys)):
            ring_runs = []
            for a, b in zip(ring[:-1], ring[1:]):
                d = b - a
                L = float(np.linalg.norm(d))
                if L < 1e-6:
                    continue
                n = np.array([d[1], -d[0]]) / L
                mid = (a + b) / 2
                if lab[np.clip(int(round(mid[1] + 0.7 * n[1] - ys[0])), 0, lab.shape[0] - 1),
                       np.clip(int(round(mid[0] + 0.7 * n[0] - xs[0])), 0, lab.shape[1] - 1)] == tid:
                    n = -n
                runs, inside, outside = edge_runs(H, lab, tid, xs, ys, a, b, n)
                outs.append(outside)
                ins.append(inside)
                u = d / L
                for r in runs:
                    ra, rb = a + r["s0"] * u, a + r["s1"] * u
                    ring_runs.append({"a": ra, "b": rb, "top": r["top"], "outside": r["outside"], "at_start": r["s0"] < 1.0,
                                      "at_end": r["s1"] > L - 1.0, "pts": [ra, rb], "len": r["s1"] - r["s0"], "n_hint": n})
            merged = merge_ring_runs(ring_runs)
            ring_pieces = []
            for r in merged:
                d = r["b"] - r["a"]
                L = float(np.linalg.norm(d))
                if L < MIN_RUN:
                    continue
                u = d / L
                n = np.array([u[1], -u[0]])
                if n @ r["n_hint"] < 0:
                    n = -n
                base = r["a"] + np.linspace(0, 1, 5)[:, None] * d
                out_h = np.stack([sample(H, xs, ys, base + s * n) for s in STREET_SAMPLES], 1)
                g_est = sample(ground, xs, ys, base + 1.5 * n)
                street = np.maximum(np.nanmin(np.where(np.isfinite(out_h), out_h, np.inf), 1), g_est)
                pc = {"tier": tid, "ring": ri, "a": r["a"], "b": r["b"], "n": n, "u": u, "top": float(r["top"]),
                      "outside": float(r["outside"]), "at_start": r["at_start"], "at_end": r["at_end"],
                      "ground": float(np.median(street))}
                ring_pieces.append(pc)
                pieces.append(pc)
            t["rings"].append(ring_pieces)
        own = [pc["ground"] for rp in t["rings"] for pc in rp]
        if own:
            t["ground"] = float(np.median(own))
        o = np.concatenate(outs) if outs else np.array([])
        i = np.concatenate(ins) if ins else np.array([])
        lower = np.isfinite(o) & np.isfinite(i) & (o < i - 1.0)
        t["support"] = float(np.median(o[lower])) if lower.any() else t["ground"]
        t["roof_frac"] = float(np.mean(np.isfinite(o) & (o - t["ground"] > ROOF_ABOVE))) if len(o) else 0.0
        t["facade_frac"] = float(np.mean(np.isfinite(o) & np.isfinite(i) & (i - o > FACADE_MIN_DROP))) if len(o) else 0.0
        tiers.append(t)
    snap_walls(sc, pieces)
    return {"tiers": tiers, "pieces": pieces, "xs": xs, "ys": ys, "H": H, "ground": ground, "lab": lab,
            "deck": deck, "canopy": canopy, "under": under, "slab_ground": slab_ground}


def load_inputs():
    col = gc.load()
    hm = dict(np.load(gc.COLLISION_DIR / "heightmap_1m.npz"))
    return col, hm, default_scene(col)
