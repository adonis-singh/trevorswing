"""Evidence render: an MSM2 tile with its baked LedgePaths next to a GTA area with the generated LS ledge paths, same
camera offset, both ray-cast from decoded / extracted collision. Colours: roof-edge perches (MSM2 PerchType 3,
GTA roof_edge) red, point perches (PerchType 4, pole_perch and roof_perch) cyan, street-light perches (PerchType 1, light_perch)
purple, parkour ledges (InteractType 2, prop_ledge) gold, railings (PerchType 2, railing) orange, other MSM2 kinds as in
the legend. The GTA side uses the collision with props from 0.3 m tall (data/gta/collision_props).

Usage: python volumes/render_ledgepaths.py <msm2 tile> <gta cx> <gta cy> <out.png> [eye dx dy dz]
  (eye offset in metres from the area centre at street + 30 m, GTA axes: x east, y north, z up)
"""
import sys
from pathlib import Path

import matplotlib
matplotlib.use("Agg")
import matplotlib.pyplot as plt
import numpy as np

import gta_collision as gc
import render_area as ra
import tiers as tr

sys.path.insert(0, str(Path(__file__).resolve().parent / "msm2"))
import measure_conventions as mc  # noqa: E402
import render_msm2 as rm  # noqa: E402
from measure_ledgepaths import LP, category  # noqa: E402

MSM2_COLORS = {"beam3": "red", "perch4": "cyan", "beam2": "orange", "ledge": "gold", "ledge_noparkour": "lime",
               "line4": "tab:blue", "launch": "magenta", "perch1": "tab:purple", "other": "k"}
GTA_COLORS = {"roof_edge": "red", "pole_perch": "cyan", "light_perch": "tab:purple", "roof_perch": "cyan",
              "prop_ledge": "gold", "railing": "orange"}
MSM2_NAMES = {"beam3": "PerchType 3 roof edge / beam", "perch4": "PerchType 4 point perch", "beam2": "PerchType 2 railing",
              "ledge": "InteractType 2 parkour ledge", "ledge_noparkour": "InteractType 3 ledge", "line4": "InteractType 4 trim",
              "launch": "CustomPointLaunch perch", "perch1": "PerchType 1", "other": "other"}


def draw(ax, paths, project, depth, eye, colors, tol=1.5):
    H, W = depth.shape
    for P, loop, kind in paths:
        q = np.vstack([P, P[:1]]) if loop else P
        seg = [q[k] + (q[k + 1] - q[k]) * np.linspace(0, 1, max(2, int(np.linalg.norm(q[k + 1] - q[k]) / 0.5)))[:, None]
               for k in range(len(q) - 1)]
        pts = np.concatenate(seg) if seg else q
        uv, z = project(pts)
        ui = np.clip(uv[:, 0].astype(int), 0, W - 1)
        vi = np.clip(uv[:, 1].astype(int), 0, H - 1)
        vis = (z > 0.5) & (np.linalg.norm(pts - eye, axis=1) <= depth[vi, ui] + tol)
        uv[~vis] = np.nan
        if np.linalg.norm(q[-1] - q[0]) < 1.0 and len(q) <= 2:
            if vis.any():
                ax.scatter(uv[vis, 0][:1], uv[vis, 1][:1], s=10, color=colors[kind], zorder=3)
        else:
            ax.plot(uv[:, 0], uv[:, 1], color=colors[kind], lw=1.6)


def msm2_panel(ax, tile, eye_off):
    geo = mc.Geo()
    sc = mc.build_scene(geo, tile)[0]
    x0, z0 = mc.tile_origin(tile)
    street = float(mc.cast(sc, [[x0 + 64, 1000.0, z0 + 64]], -mc.UP)[0][0])
    center = np.array([x0 + 64, 30.0, z0 + 64])
    eye = center + np.array([eye_off[0], eye_off[2], -eye_off[1]])
    img, depth, project = rm.shade(sc, eye, center, w=1400, h=1000)
    z = dict(np.load(LP))
    idx = np.nonzero((z["tile"] == list(z["tile_names"]).index(tile)) & (z["npts"] > 0))[0]
    paths = [(z["points"][z["start"][i]:z["start"][i] + z["npts"][i]].astype(np.float64), bool(z["looping"][i]),
              category(z["perch"][i], z["interact"][i], z["has_custom"][i])) for i in idx]
    ax.imshow(img, cmap="gray", vmin=0, vmax=1)
    draw(ax, paths, project, depth, eye, MSM2_COLORS)
    for k, c in MSM2_COLORS.items():
        n = sum(p[2] == k for p in paths)
        if n:
            ax.plot([], [], color=c, label=f"{MSM2_NAMES[k]} ({n})")
    ax.legend(loc="upper right", fontsize=9)
    ax.set_xlim(0, 1400)
    ax.set_ylim(1000, 0)
    ax.set_axis_off()
    ax.set_title(f"MSM2 {tile}: decoded geometry + baked LedgePaths ({len(paths)} paths)")
    del street


def gta_panel(ax, cx, cy, eye_off, half=64.0):
    col = gc.load(gc.REPO / "data" / "gta" / "collision_props")
    V, T, _ = col.subset(col.default_mask())
    c = V[T].mean(1)
    m = (np.abs(c[:, 0] - cx) < half + 120) & (np.abs(c[:, 1] - cy) < half + 120)
    sc = tr.scene_of(V, T[m])
    hm = dict(np.load(gc.COLLISION_DIR / "heightmap_1m.npz"))
    win = np.ix_((hm["y"] >= cy - half) & (hm["y"] <= cy + half), (hm["x"] >= cx - half) & (hm["x"] <= cx + half))
    street = float(np.nanpercentile(hm["z"][win], 10))
    center = np.array([cx, cy, street + 30.0])
    eye = center + np.asarray(eye_off, float)
    w, h = 1400, 1000
    d, project = ra.camera(eye, center, w, h, 55)
    t, n = tr.cast(sc, np.broadcast_to(eye, d.shape), d)
    light = np.array([0.4, 0.3, 0.8])
    light /= np.linalg.norm(light)
    img = np.where(np.isfinite(t), np.abs(n @ light) * 0.7 + 0.3, 1.0).reshape(h, w)
    depth = t.reshape(h, w)
    g = np.load(gc.REPO / "data" / "gta" / "ledgepaths" / "gta_ledgepaths.npz")
    names = [str(x) for x in g["label_names"]]
    P = g["points_gta"].astype(np.float64)
    paths = []
    for i in range(len(g["npts"])):
        q = P[g["start"][i]:g["start"][i] + g["npts"][i]]
        if np.any((np.abs(q[:, 0] - cx) < half + 60) & (np.abs(q[:, 1] - cy) < half + 60)):
            paths.append((q, bool(g["looping"][i]), names[g["label"][i]]))
    ax.imshow(img, cmap="gray", vmin=0, vmax=1)
    draw(ax, paths, project, depth, eye, GTA_COLORS)
    for k, c in GTA_COLORS.items():
        ax.plot([], [], color=c, label=f"{k} ({sum(p[2] == k for p in paths)})")
    ax.legend(loc="upper right", fontsize=9)
    ax.set_xlim(0, w)
    ax.set_ylim(h, 0)
    ax.set_axis_off()
    ax.set_title(f"GTA V collision + generated LS ledge paths around ({cx:.0f}, {cy:.0f}) ({len(paths)} paths)")


def main():
    tile, cx, cy, out = sys.argv[1], float(sys.argv[2]), float(sys.argv[3]), sys.argv[4]
    eye_off = [float(x) for x in sys.argv[5:8]] if len(sys.argv) > 7 else [-140.0, -170.0, 160.0]
    fig, axs = plt.subplots(1, 2, figsize=(28, 10), dpi=80)
    msm2_panel(axs[0], tile, eye_off)
    gta_panel(axs[1], cx, cy, eye_off)
    fig.tight_layout()
    fig.savefig(out)
    plt.close(fig)
    print(out)


if __name__ == "__main__":
    main()
