"""Verification renders of the extracted collision plus a 1 m top-down heightmap and landmark report.

Writes data/gta/renders/*.png, data/gta/collision/heightmap_1m.npz, data/gta/renders/landmarks.json.
"""
import json
import sys
from pathlib import Path

import matplotlib
matplotlib.use("Agg")
import matplotlib.pyplot as plt
import numpy as np
import open3d as o3d

import gta_collision as gc

RENDERS = gc.DATA / "renders"
TOP_Z = 2000.0


def build_scene(col):
    mask = col.default_mask()
    V, T, tri_ids = col.subset(mask)
    scene = o3d.t.geometry.RaycastingScene()
    scene.add_triangles(o3d.core.Tensor(V.astype(np.float32)), o3d.core.Tensor(T.astype(np.uint32)))
    return scene, tri_ids, int(mask.sum())


def heightmap(scene, tri_ids, region, res=1.0):
    x0, x1, y0, y1 = region
    xs = np.arange(x0, x1, res) + res / 2
    ys = np.arange(y0, y1, res) + res / 2
    gx, gy = np.meshgrid(xs, ys)
    rays = np.zeros((gx.size, 6), np.float32)
    rays[:, 0] = gx.ravel(); rays[:, 1] = gy.ravel(); rays[:, 2] = TOP_Z; rays[:, 5] = -1
    out = scene.cast_rays(o3d.core.Tensor(rays))
    t = out["t_hit"].numpy()
    prim = out["primitive_ids"].numpy().astype(np.int64)
    hit = np.isfinite(t)
    z = np.where(hit, TOP_Z - t, np.nan).reshape(gx.shape)
    tri = np.full(prim.shape, -1, np.int64)
    tri[hit] = tri_ids[prim[hit]]
    return xs, ys, z.astype(np.float32), tri.reshape(gx.shape)


def hillshade(z, res=1.0):
    zz = np.nan_to_num(z, nan=np.nanmin(z))
    dy, dx = np.gradient(zz, res)
    n = np.dstack([-dx, -dy, np.ones_like(zz)])
    n /= np.linalg.norm(n, axis=2, keepdims=True)
    sun = np.array([-0.5, 0.6, 0.62]); sun /= np.linalg.norm(sun)
    return np.clip(n @ sun, 0, 1)


def landmark_report(col, xs, ys, z, tri, res=1.0):
    from scipy import ndimage
    mask = col.default_mask()
    cen = col.vertices[col.triangles[mask]].mean(1)
    cix = np.clip(((cen[:, 0] - xs[0]) / res + 0.5).astype(int), 0, len(xs) - 1)
    ciy = np.clip(((cen[:, 1] - ys[0]) / res + 0.5).astype(int), 0, len(ys) - 1)
    report = {}
    for name, (lx, ly) in gc.LANDMARKS.items():
        gx, gy = np.meshgrid(xs, ys)
        d = np.hypot(gx - lx, gy - ly)
        near = (d < 45) & np.isfinite(z)
        iy, ix = np.unravel_index(np.nanargmax(np.where(near, z, -np.inf)), z.shape)
        top_tri = int(tri[iy, ix])
        rec = col.records[int(col.tri_record[top_tri])]
        ring = (d < 150) & np.isfinite(z)
        ground = float(np.percentile(z[ring], 5))
        # footprint: connected cells around the top above ground+30 m
        tall = np.isfinite(z) & (z > ground + 30) & (d < 120)
        bld = near & (z > ground + 30)
        lab, _ = ndimage.label(np.isfinite(z) & (z > ground + 30))
        foot = lab == lab[iy, ix]
        fy, fx = np.nonzero(foot)
        in_foot = foot[ciy, cix] & (cen[:, 2] > ground + 2)
        report[name] = {
            "query_xy": [lx, ly],
            "top_z": float(z[iy, ix]),
            "roof_z_p90": float(np.percentile(z[bld], 90)),
            "roof_z_median": float(np.median(z[bld])),
            "top_xy": [float(xs[ix]), float(ys[iy])],
            "z_at_query_xy": float(z[np.argmin(np.abs(ys - ly)), np.argmin(np.abs(xs - lx))]),
            "street_z_p5_150m": ground,
            "height_above_street": float(z[iy, ix] - ground),
            "cells_above_street_plus_30m_within_120m": int(tall.sum()),
            "footprint_cells_m2": int(foot.sum()),
            "footprint_bbox_xy": [float(xs[fx.min()]), float(xs[fx.max()]), float(ys[fy.min()]), float(ys[fy.max()])],
            "triangles_in_footprint_above_street": int(in_foot.sum()),
            "triangles_in_footprint_by_kind": {k: int((in_foot & (np.array([r["kind"] == k for r in col.records])[col.tri_record[mask]])).sum()) for k in ("ybn", "entity")},
            "top_record": {k: rec.get(k) for k in ("id", "kind", "name", "source", "tri_count", "bbox_min", "bbox_max", "bound_types")},
        }
    return report


def render_topdown(xs, ys, z, report, region, path, title):
    shade = hillshade(z)
    zn = np.clip((np.nan_to_num(z, nan=0) - 0) / 330.0, 0, 1)
    rgb = plt.get_cmap("turbo")(zn)[..., :3] * (0.35 + 0.65 * shade[..., None])
    rgb[~np.isfinite(z)] = 0
    fig, ax = plt.subplots(figsize=(18, 16), dpi=110)
    ax.imshow(rgb, origin="lower", extent=[xs[0], xs[-1], ys[0], ys[-1]], interpolation="nearest")
    for name, r in report.items():
        ax.plot(*r["query_xy"], "wo", ms=10, mfc="none", mew=2)
        ax.plot(*r["top_xy"], "k+", ms=12, mew=2)
        ax.annotate(f"{name}\ntop z={r['top_z']:.1f} m\n(+{r['height_above_street']:.0f} m over street)",
                    r["query_xy"], xytext=(12, 12), textcoords="offset points", color="white", fontsize=11,
                    bbox=dict(fc="black", alpha=0.6, lw=0))
    sm = plt.cm.ScalarMappable(cmap="turbo", norm=plt.Normalize(0, 330))
    fig.colorbar(sm, ax=ax, fraction=0.03, label="collision top z (m)")
    ax.set_xlabel("world x (m)"); ax.set_ylabel("world y (m)"); ax.set_title(title)
    ax.set_xlim(region[0], region[1]); ax.set_ylim(region[2], region[3])
    fig.tight_layout(); fig.savefig(path); plt.close(fig)


def camera_rays(eye, center, w, h, fov):
    eye = np.asarray(eye, np.float64); center = np.asarray(center, np.float64)
    fwd = (center - eye) / np.linalg.norm(center - eye)
    right = np.cross(fwd, [0, 0, 1.0]); right /= np.linalg.norm(right)
    up = np.cross(right, fwd)
    th = np.tan(np.radians(fov) / 2)
    u = (2 * (np.arange(w) + 0.5) / w - 1) * th * w / h
    v = (1 - 2 * (np.arange(h) + 0.5) / h) * th
    dirs = fwd + u[None, :, None] * right + v[:, None, None] * up
    r = np.concatenate([np.broadcast_to(eye, dirs.shape), dirs], -1).astype(np.float32)

    def project(P):
        """world points (N,3) -> pixel (N,2), distance (N,), in-front mask"""
        q = np.asarray(P, np.float64) - eye
        zc = q @ fwd
        px = (q @ right) / np.maximum(zc, 1e-6) / (th * w / h)
        py = (q @ up) / np.maximum(zc, 1e-6) / th
        return np.stack([(px + 1) * w / 2 - 0.5, (1 - py) * h / 2 - 0.5], 1), np.linalg.norm(q, axis=1), zc > 0.1

    return r, project


def shade_view(scene, eye, center, w=1920, h=1080, fov=55.0):
    r, project = camera_rays(eye, center, w, h, fov)
    out = scene.cast_rays(o3d.core.Tensor(r))
    t = out["t_hit"].numpy(); n = out["primitive_normals"].numpy()
    hit = np.isfinite(t)
    dlen = np.linalg.norm(r[..., 3:], axis=-1)
    dist = np.where(hit, t * dlen, np.inf)
    pts = r[..., :3] + r[..., 3:] * np.where(hit, t, 0)[..., None]
    d = r[..., 3:] / dlen[..., None]
    n = np.where((np.sum(n * d, -1) > 0)[..., None], -n, n)
    sun = np.array([-0.45, 0.55, 0.7]); sun /= np.linalg.norm(sun)
    lam = np.clip(n @ sun, 0, 1)
    col = plt.get_cmap("turbo")(np.clip(pts[..., 2] / 330.0, 0, 1))[..., :3]
    img = col * (0.3 + 0.7 * lam[..., None])
    fog = np.clip(np.where(hit, dist, 0) / 3500.0, 0, 0.6)[..., None]
    img = img * (1 - fog) + np.array([0.75, 0.8, 0.9]) * fog
    img[~hit] = [0.08, 0.09, 0.12]
    return img, dist, project


def render_perspective(scene, eye, center, path, title, w=1920, h=1080, fov=55.0):
    img, _, _ = shade_view(scene, eye, center, w, h, fov)
    fig = plt.figure(figsize=(w / 100, h / 100), dpi=100)
    ax = fig.add_axes([0, 0, 1, 1]); ax.imshow(img); ax.axis("off")
    ax.text(20, 40, title, color="white", fontsize=16, bbox=dict(fc="black", alpha=0.6, lw=0))
    fig.savefig(path); plt.close(fig)


def main():
    RENDERS.mkdir(parents=True, exist_ok=True)
    col = gc.load()
    region = col.index["region_xy"]
    scene, tri_ids, ntri = build_scene(col)
    print(f"scene: {ntri} default-state triangles")
    xs, ys, z, tri = heightmap(scene, tri_ids, region)
    np.savez_compressed(gc.COLLISION_DIR / "heightmap_1m.npz", x=xs, y=ys, z=z, tri=tri)
    if sys.argv[1:] == ["heightmap"]:  # a whole-map tile (run_world.sh): the downtown landmarks and views do not apply
        return
    report = landmark_report(col, xs, ys, z, tri)
    (RENDERS / "landmarks.json").write_text(json.dumps(report, indent=1))
    for k, v in report.items():
        print(f"{k:16s} top z {v['top_z']:7.1f} roof p90 {v['roof_z_p90']:7.1f} at {v['top_xy']} street {v['street_z_p5_150m']:.1f} "
              f"height {v['height_above_street']:.1f} footprint {v['footprint_cells_m2']} m2 bbox {v['footprint_bbox_xy']} tris {v['triangles_in_footprint_above_street']}  record {v['top_record']['name']} ({v['top_record']['tri_count']} tris)")
    render_topdown(xs, ys, z, report, region, RENDERS / "topdown_height.png",
                   f"GTA V downtown collision, top-down max z (1 m grid), {ntri:,} triangles")
    zoom = [-350, 350, -1100, -450]
    m = (xs >= zoom[0]) & (xs < zoom[1]); n = (ys >= zoom[2]) & (ys < zoom[3])
    render_topdown(xs[m], ys[n], z[np.ix_(n, m)], report, zoom, RENDERS / "topdown_landmarks_zoom.png",
                   "Landmark zoom: Maze Bank, FIB, IAA, Mile High Club")
    views = {
        "persp_from_south": ((-150, -1900, 450), (-60, -800, 150)),
        "persp_from_southwest": ((-1300, -1700, 500), (-100, -800, 120)),
        "persp_from_east": ((900, -800, 350), (0, -800, 130)),
        "persp_mazebank_close": ((-300, -1050, 260), (-75, -818, 220)),
        "persp_fib_iaa_close": ((350, -900, 230), (120, -690, 180)),
        "persp_milehigh_close": ((-400, -1150, 250), (-150, -950, 190)),
        "persp_street_level": ((-250, -1000, 45), (0, -700, 80)),
    }
    for name, (eye, center) in views.items():
        render_perspective(scene, eye, center, RENDERS / f"{name}.png", f"{name}  eye={eye}")
        print("rendered", name)


if __name__ == "__main__":
    sys.exit(main())
