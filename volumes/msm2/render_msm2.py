"""Render decoded MSM2 tile geometry (ray-cast, Y up) with the tile's baked SwingVolumes drawn as box outlines.

Usage: python volumes/msm2/render_msm2.py <tile> <out.png> [eye_dx eye_dy eye_dz]
"""
import sys
from pathlib import Path

import matplotlib
matplotlib.use("Agg")
import matplotlib.pyplot as plt
import numpy as np

import measure_conventions as mc

FLAG_COLORS = {0: "tab:blue", 1: "tab:orange", 2: "tab:green", 3: "tab:olive", 16: "tab:purple", 17: "tab:pink"}


def camera(eye, center, w, h, fov):
    f = center - eye
    f /= np.linalg.norm(f)
    r = np.cross(f, [0, 1, 0])
    r /= np.linalg.norm(r)
    u = np.cross(r, f)
    t = np.tan(np.radians(fov) / 2)
    xs = (np.arange(w) + 0.5) / w * 2 - 1
    ys = 1 - (np.arange(h) + 0.5) / h * 2
    X, Y = np.meshgrid(xs * t * w / h, ys * t)
    d = f + X[..., None] * r + Y[..., None] * u
    d /= np.linalg.norm(d, axis=-1, keepdims=True)

    def project(p):
        q = np.asarray(p) - eye
        z = q @ f
        return np.stack([((q @ r) / z / (t * w / h) + 1) / 2 * w, (1 - (q @ u) / z / t) / 2 * h], -1), z

    return d.reshape(-1, 3), project


def shade(sc, eye, center, w=1400, h=1000, fov=55):
    d, project = camera(eye, center, w, h, fov)
    t, n = mc.cast(sc, np.broadcast_to(eye, d.shape), d)
    light = np.array([0.4, 0.8, 0.3])
    light /= np.linalg.norm(light)
    lam = np.abs(n @ light) * 0.7 + 0.3
    img = np.where(np.isfinite(t), lam, 1.0).reshape(h, w)
    return img, t.reshape(h, w), project


def draw_volumes(ax, vols, project, depth, color_by_flags=True):
    edges = [(0, 1), (2, 3), (4, 5), (6, 7), (0, 2), (1, 3), (4, 6), (5, 7), (0, 4), (1, 5), (2, 6), (3, 7)]
    H, W = depth.shape
    for v in vols:
        M, h = v["transform"], v["half_extents"]
        cs = np.array([M[3, :3] + sx * h[0] * M[0, :3] + sy * h[1] * M[1, :3] + sz * h[2] * M[2, :3]
                       for sx in (-1, 1) for sy in (-1, 1) for sz in (-1, 1)])
        col = FLAG_COLORS.get(v["flags"], "k")
        for a, b in edges:
            s = np.linspace(0, 1, 24)[:, None]
            pts = cs[a] * (1 - s) + cs[b] * s
            uv, z = project(pts)
            ok = z > 0.5
            ui = np.clip(uv[:, 0].astype(int), 0, W - 1)
            vi = np.clip(uv[:, 1].astype(int), 0, H - 1)
            dist = np.linalg.norm(pts - project.eye, axis=1)
            vis = ok & (dist <= depth[vi, ui] + 1.0)
            uv[~vis] = np.nan
            ax.plot(uv[:, 0], uv[:, 1], color=col, lw=0.8)


def render(tile, out, eye_off=(-140, 160, 170)):
    geo = mc.Geo()
    sc, ntri, _, _ = mc.build_scene(geo, tile)
    x0, z0 = mc.tile_origin(tile)
    center = np.array([x0 + 64, 30, z0 + 64])
    eye = center + np.array(eye_off, float)
    img, depth, project = shade(sc, eye, center)
    project.eye = eye
    sv = np.load(mc.ATTACH / "swing_volumes.npz")
    idx = np.nonzero(sv["tile_index"] == list(sv["tile_names"]).index(tile))[0]
    vols = [{"transform": sv["transform"][i].astype(np.float64), "half_extents": sv["half_extents"][i],
             "flags": int(sv["kind"][i])} for i in idx]
    fig, ax = plt.subplots(figsize=(14, 10), dpi=100)
    ax.imshow(img, cmap="gray", vmin=0, vmax=1)
    draw_volumes(ax, vols, project, depth)
    for f, c in FLAG_COLORS.items():
        ax.plot([], [], color=c, label=f"flags {f} ({sum(v['flags'] == f for v in vols)})")
    ax.legend(loc="upper right")
    ax.set_axis_off()
    ax.set_title(f"MSM2 {tile}: decoded geometry ({ntri / 1e6:.1f}M tris incl. neighbours) + baked SwingVolumes")
    fig.tight_layout()
    fig.savefig(out)
    plt.close(fig)


if __name__ == "__main__":
    render(sys.argv[1], sys.argv[2], tuple(float(x) for x in sys.argv[3:6]) if len(sys.argv) > 5 else (-140, 160, 170))
