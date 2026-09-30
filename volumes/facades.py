"""Building facade pieces from a map-only 1 m heightmap, for v1 panel generation.

1. Roof patches: cells more than PATCH_MIN_ABOVE above the ground estimate, 4-connected where neighbouring heights
   differ by less than PATCH_DH (sloped roofs stay one patch, steps split). Patches under PATCH_MIN_CELLS are dropped.
2. Each patch outline (marching squares on the patch mask, holes included) is simplified with SIMPLIFY metres
   tolerance. Along every outline edge, samples every metre compare the roof just inside (max over 0.6 and 1.2 m in)
   with the surface just outside (min over 1 and 2 m out). A facade is where the roof is > FACADE_MIN_DROP higher;
   consecutive facade samples form a run, split where the inside or outside height jumps by > RUN_JUMP.
3. Each run's wall plane is measured with horizontal rays against the map collision (3 x 3 rays from 4 m out); the
   median hit offset moves the edge onto the wall when at least 5 rays hit.
Output per piece: outward normal (xy), along-facade axis, wall point range, roof top, outside surface height.
"""
import contourpy
import numpy as np
import open3d as o3d
from scipy import ndimage
from scipy.sparse import coo_matrix
from scipy.sparse.csgraph import connected_components
from shapely.geometry import LineString

import features

PATCH_MIN_ABOVE = 3.0
PATCH_DH = 1.0
PATCH_MIN_CELLS = 20
SIMPLIFY = 0.8
MIN_EDGE = 1.5
FACADE_MIN_DROP = 3.0
RUN_JUMP = 2.5
MIN_RUN = 2.0
TOP_Z = 1500.0


def scene_of(V, T):
    sc = o3d.t.geometry.RaycastingScene()
    sc.add_triangles(o3d.core.Tensor(V.astype(np.float32)), o3d.core.Tensor(T.astype(np.uint32)))
    return sc


def cast(sc, org, d, tmax=np.inf):
    org = np.asarray(org, np.float32).reshape(-1, 3)
    d = np.broadcast_to(np.asarray(d, np.float32), org.shape)
    ans = sc.cast_rays(o3d.core.Tensor(np.concatenate([org, d], 1)))
    t = ans["t_hit"].numpy()
    t[t > tmax] = np.inf
    return t, ans["primitive_normals"].numpy()


def map_mesh(col):
    """Default-state static map collision (.ybn), flat triangles only (no props, no tessellated round primitives)."""
    kinds = np.array([r["kind"] for r in col.records])
    tmask = col.default_mask() & (kinds == "ybn")[col.tri_record] & (col.tri_prim <= 1)
    V, T, tri_ids = col.subset(tmask)
    return V.astype(np.float64), T, tri_ids


def heightmap(sc, region, res=1.0):
    x0, x1, y0, y1 = region
    xs = np.arange(x0, x1, res) + res / 2
    ys = np.arange(y0, y1, res) + res / 2
    gx, gy = np.meshgrid(xs, ys)
    t, _ = cast(sc, np.stack([gx.ravel(), gy.ravel(), np.full(gx.size, TOP_Z)], 1), [0, 0, -1.0])
    return xs, ys, (TOP_Z - t).reshape(gx.shape)


def roof_patches(H, ground):
    ok = np.isfinite(H) & (H - ground > PATCH_MIN_ABOVE)
    idx = np.arange(H.size).reshape(H.shape)
    Hf = H.ravel()
    rows, cols = [], []
    for a, b in ((idx[:, :-1], idx[:, 1:]), (idx[:-1, :], idx[1:, :])):
        a, b = a.ravel(), b.ravel()
        m = ok.ravel()[a] & ok.ravel()[b] & (np.abs(Hf[a] - Hf[b]) < PATCH_DH)
        rows.append(a[m])
        cols.append(b[m])
    r, c = np.concatenate(rows), np.concatenate(cols)
    g = coo_matrix((np.ones(len(r), np.int8), (r, c)), shape=(H.size, H.size))
    _, lab = connected_components(g, directed=False)
    lab = lab.reshape(H.shape) + 1
    lab[~ok] = 0
    sizes = np.bincount(lab.ravel())
    lab[sizes[lab] < PATCH_MIN_CELLS] = 0
    return lab


def sample(H, xs, ys, p):
    ix = np.clip(np.round(p[..., 0] - xs[0]).astype(int), 0, len(xs) - 1)
    iy = np.clip(np.round(p[..., 1] - ys[0]).astype(int), 0, len(ys) - 1)
    return H[iy, ix]


def patch_edges(lab, xs, ys):
    """Simplified outline edges of every patch: list of (patch id, a (2,), b (2,), outward normal (2,))."""
    out = []
    for pid, sl in enumerate(ndimage.find_objects(lab), start=1):
        if sl is None:
            continue
        m = np.pad(lab[sl] == pid, 1).astype(np.float64)
        lines = contourpy.contour_generator(z=m).lines(0.5)
        for ln in lines:
            if len(ln) < 4:
                continue
            # contour coordinates are (col, row) in padded cell units; cell (r, c) centre = (xs[c], ys[r])
            pts = np.stack([xs[0] + (ln[:, 0] - 1 + sl[1].start), ys[0] + (ln[:, 1] - 1 + sl[0].start)], 1)
            simp = np.asarray(LineString(pts).simplify(SIMPLIFY).coords)
            for a, b in zip(simp[:-1], simp[1:]):
                d = b - a
                L = np.linalg.norm(d)
                if L < MIN_EDGE:
                    continue
                n = np.array([d[1], -d[0]]) / L
                mid = (a + b) / 2
                if lab[np.clip(int(round(mid[1] + 0.7 * n[1] - ys[0])), 0, lab.shape[0] - 1),
                       np.clip(int(round(mid[0] + 0.7 * n[0] - xs[0])), 0, lab.shape[1] - 1)] == pid:
                    n = -n
                out.append((pid, a, b, n))
    return out


def facade_pieces(sc, H, ground, xs, ys, lab):
    pieces = []
    for pid, a, b, n in patch_edges(lab, xs, ys):
        L = np.linalg.norm(b - a)
        u = (b - a) / L
        k = max(2, int(np.ceil(L)))
        s = (np.arange(k) + 0.5) * L / k
        p = a + s[:, None] * u
        inside = np.maximum(sample(H, xs, ys, p - 0.6 * n), sample(H, xs, ys, p - 1.2 * n))
        outside = np.fmin(sample(H, xs, ys, p + 1.0 * n), sample(H, xs, ys, p + 2.0 * n))
        outside = np.where(np.isfinite(outside), outside, sample(ground, xs, ys, p + 1.0 * n))
        fac = np.isfinite(inside) & (inside - outside > FACADE_MIN_DROP)
        runs, cur = [], []
        for j in range(k):
            if fac[j] and cur and (abs(inside[j] - inside[cur[-1]]) > RUN_JUMP or abs(outside[j] - outside[cur[-1]]) > RUN_JUMP):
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
        for r in runs:
            s0, s1 = max(0.0, s[r[0]] - step / 2), min(L, s[r[-1]] + step / 2)
            if s1 - s0 < MIN_RUN:
                continue
            pieces.append({"patch": int(pid), "a": a + s0 * u, "b": a + s1 * u, "n": n, "u": u,
                           "top": float(np.median(inside[r])), "outside": float(np.median(outside[r])),
                           "ground": float(np.median(sample(ground, xs, ys, p[r] + 1.5 * n)))})
    # wall plane: horizontal rays toward the wall from 4 m out
    if pieces:
        org, dirs = [], []
        for pc in pieces:
            for fu in (0.2, 0.5, 0.8):
                for fz in (0.25, 0.5, 0.75):
                    q = pc["a"] + fu * (pc["b"] - pc["a"]) + 4.0 * pc["n"]
                    org.append([q[0], q[1], pc["outside"] + fz * (pc["top"] - pc["outside"])])
                    dirs.append([-pc["n"][0], -pc["n"][1], 0.0])
        t, _ = cast(sc, np.array(org), np.array(dirs), 8.0)
        t = t.reshape(len(pieces), 9)
        for pc, tt in zip(pieces, t):
            hit = np.isfinite(tt)
            pc["wall_hits"] = int(hit.sum())
            if hit.sum() >= 5:
                off = 4.0 - float(np.median(tt[hit]))
                pc["a"] = pc["a"] + off * pc["n"]
                pc["b"] = pc["b"] + off * pc["n"]
                pc["wall_offset"] = off
    return pieces


def extract(col, sc, region):
    xs, ys, H = heightmap(sc, region)
    ground, _ = features.ground_estimate(H)
    lab = roof_patches(H, ground)
    return facade_pieces(sc, H, ground, xs, ys, lab), (xs, ys, H, ground, lab)
