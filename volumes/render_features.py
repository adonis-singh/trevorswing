"""Overlay renders of data/gta/features on the collision (top-down and depth-tested perspective)."""
import json

import matplotlib
matplotlib.use("Agg")
import matplotlib.pyplot as plt
import numpy as np
from matplotlib.collections import LineCollection
from matplotlib.patches import Polygon

import gta_collision as gc
import render

F = gc.REPO / "data" / "gta" / "features"


def load_features():
    E = dict(np.load(F / "edges.npz")); C = dict(np.load(F / "corners.npz"))
    P = json.loads((F / "poles.json").read_text()); B = json.loads((F / "boxes.json").read_text())
    return E, C, P, B


def box_corners(b):
    c = np.array(b["center_xy"]); u = np.array(b["axis_u"]) * b["half_u"]; v = np.array(b["axis_v"]) * b["half_v"]
    return np.array([c - u - v, c + u - v, c + u + v, c - u + v])


def topdown(E, C, P, B, hm, region, path, title):
    xs, ys, z = hm["x"], hm["y"], hm["z"]
    m = (xs >= region[0]) & (xs < region[1]); n = (ys >= region[2]) & (ys < region[3])
    zz = z[np.ix_(n, m)]
    shade = render.hillshade(zz)
    fig, ax = plt.subplots(figsize=(18, 16), dpi=110)
    ax.imshow(0.25 + 0.5 * shade, cmap="gray", vmin=0, vmax=1, origin="lower",
              extent=[xs[m][0], xs[m][-1], ys[n][0], ys[n][-1]], interpolation="nearest")
    for b in B:
        ax.add_patch(Polygon(box_corners(b), closed=True, fill=False, ec="white", lw=0.6, alpha=0.7))
    sel = (E["length"] >= 3) & E["top_exposed"]
    segs = np.stack([E["p0"][sel][:, :2], E["p1"][sel][:, :2]], 1)
    lc = LineCollection(segs, cmap="turbo", norm=plt.Normalize(0, 330), linewidths=1.2)
    lc.set_array(0.5 * (E["p0"][sel][:, 2] + E["p1"][sel][:, 2])); ax.add_collection(lc)
    span = C["z1"] - C["z0"]; cs = span >= 10
    ax.scatter(C["xy"][cs, 0], C["xy"][cs, 1], s=np.clip(span[cs] / 8, 2, 30), c="magenta", lw=0, alpha=0.8, label="vertical corners (span >= 10 m)")
    pe = np.array([p["top"] for p in P if p["source"] == "entity"])
    pp = np.array([p["top"] for p in P if p["source"] == "ybn_primitive" and not p["tree_trunk"]])
    pt = np.array([p["top"] for p in P if p["source"] == "ybn_primitive" and p["tree_trunk"]])
    ax.scatter(pe[:, 0], pe[:, 1], s=6, c="yellow", lw=0, label="pole tops (props)")
    ax.scatter(pp[:, 0], pp[:, 1], s=6, c="cyan", lw=0, label="pole tops (static ybn primitives)")
    ax.scatter(pt[:, 0], pt[:, 1], s=4, c="lime", lw=0, label="tree trunks (ybn)")
    fig.colorbar(lc, ax=ax, fraction=0.03, label="roof/ledge edge z (m), top-exposed edges >= 3 m")
    ax.legend(loc="lower left", facecolor="black", labelcolor="white")
    ax.set_xlim(region[0], region[1]); ax.set_ylim(region[2], region[3]); ax.set_title(title)
    fig.tight_layout(); fig.savefig(path); plt.close(fig)


def perspective(scene, E, C, P, eye, center, path, title, w=1920, h=1080, fov=55.0):
    img, dist, project = render.shade_view(scene, eye, center, w, h, fov)
    img = 0.55 * img + 0.45 * img.mean(-1, keepdims=True) * 0.6
    fig = plt.figure(figsize=(w / 100, h / 100), dpi=100)
    ax = fig.add_axes([0, 0, 1, 1]); ax.imshow(img); ax.axis("off")
    ax.set_xlim(0, w); ax.set_ylim(h, 0)

    def visible(P3):
        px, d, front = project(P3)
        ix = np.clip(np.round(px[:, 0]).astype(int), 0, w - 1); iy = np.clip(np.round(px[:, 1]).astype(int), 0, h - 1)
        inside = front & (px[:, 0] >= 0) & (px[:, 0] < w) & (px[:, 1] >= 0) & (px[:, 1] < h)
        return px, inside & (d <= dist[iy, ix] * 1.01 + 1.0)

    sel = E["length"] >= 2
    p0, p1 = E["p0"][sel].astype(np.float64), E["p1"][sel].astype(np.float64)
    o = E["outward"][sel].astype(np.float64)
    k = 8
    t = np.linspace(0, 1, k)
    pts = p0[:, None] + (p1 - p0)[:, None] * t[None, :, None] + o[:, None] * 0.15 + [0, 0, 0.1]
    px, vis = visible(pts.reshape(-1, 3))
    px = px.reshape(-1, k, 2); vis = vis.reshape(-1, k)
    segs = [px[i, j:j + 2] for i in range(len(px)) for j in range(k - 1) if vis[i, j] and vis[i, j + 1]]
    ax.add_collection(LineCollection(segs, colors="white", linewidths=1.3))
    span = C["z1"] - C["z0"]; cs = span >= 6
    k = 12
    t = np.linspace(0, 1, k)
    base = np.concatenate([C["xy"][cs], C["z0"][cs, None]], 1).astype(np.float64)
    pts = base[:, None] + np.array([0, 0, 1.0])[None, None] * (span[cs][:, None, None] * t[None, :, None]) \
        + C["outward"][cs][:, None].astype(np.float64) * 0.15
    px, vis = visible(pts.reshape(-1, 3))
    px = px.reshape(-1, k, 2); vis = vis.reshape(-1, k)
    segs = [px[i, j:j + 2] for i in range(len(px)) for j in range(k - 1) if vis[i, j] and vis[i, j + 1]]
    ax.add_collection(LineCollection(segs, colors="magenta", linewidths=1.3))
    tops = np.array([p["top"] for p in P if not p.get("tree_trunk")], np.float64) + [0, 0, 0.3]
    px, vis = visible(tops)
    ax.scatter(px[vis, 0], px[vis, 1], s=14, c="yellow", lw=0)
    ax.text(20, 40, title + "   white: ledge/roof edges, magenta: vertical corners, yellow: pole tops",
            color="white", fontsize=15, bbox=dict(fc="black", alpha=0.6, lw=0))
    fig.savefig(path); plt.close(fig)


def main():
    col = gc.load()
    hm = dict(np.load(gc.COLLISION_DIR / "heightmap_1m.npz"))
    E, C, P, B = load_features()
    region = col.index["region_xy"]
    topdown(E, C, P, B, hm, region, render.RENDERS / "features_topdown.png", "Attach-candidate features, downtown")
    topdown(E, C, P, B, hm, [-350, 350, -1100, -450], render.RENDERS / "features_topdown_zoom.png",
            "Attach-candidate features, Maze Bank / FIB / IAA / Mile High")
    scene, _, _ = render.build_scene(col)
    views = {
        "features_persp_mazebank": ((-300, -1050, 260), (-75, -818, 220)),
        "features_persp_fib_iaa": ((350, -900, 230), (120, -690, 180)),
        "features_persp_street": ((-250, -1000, 45), (0, -700, 80)),
        "features_persp_overview": ((-150, -1900, 450), (-60, -800, 150)),
    }
    for name, (eye, center) in views.items():
        perspective(scene, E, C, P, eye, center, render.RENDERS / f"{name}.png", name)
        print("rendered", name)


if __name__ == "__main__":
    main()
