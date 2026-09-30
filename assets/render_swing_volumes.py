"""Render baked swing volumes of a tile block (top-down footprints + oblique 3D) colored by kind.

Usage: python assets/render_swing_volumes.py tile_i22 [radius_tiles=1]
Reads data/msm2/attach/swing_volumes.npz (scan_swing_volumes.py), writes data/msm2/renders/attach_<tile>_*.png
and data/msm2/attach/sample_<tile>_r<radius>.json.
"""
import json
import os
import re
import sys

import matplotlib

matplotlib.use("Agg")
import matplotlib.pyplot as plt
import numpy as np
from matplotlib.patches import Polygon
from mpl_toolkits.mplot3d.art3d import Poly3DCollection

sys.path.insert(0, os.path.dirname(__file__))
from msm2lib.zone import flag_names

ROOT = os.path.join(os.path.dirname(__file__), "..", "data", "msm2")
COLORS = {0: "tab:blue", 1: "tab:orange", 2: "tab:green", 3: "tab:red", 16: "tab:purple", 17: "tab:brown"}
CORNERS = np.array([[x, y, z] for x in (-1, 1) for y in (-1, 1) for z in (-1, 1)], np.float32)
FACES = [[0, 1, 3, 2], [4, 5, 7, 6], [0, 1, 5, 4], [2, 3, 7, 6], [0, 2, 6, 4], [1, 3, 7, 5]]


def box_corners(T, he):
    return (CORNERS * he) @ T[:3, :3] + T[3, :3]


def block(tile, r):
    if r == 0:
        return {tile}
    m = re.match(r"tile_([a-z])(\d+)$", tile)
    letters, num = m.group(1), int(m.group(2))
    return {f"tile_{chr(ord(letters) + dl)}{num + dn}" for dl in range(-r, r + 1) for dn in range(-r, r + 1)}


def main():
    tile = sys.argv[1]
    r = int(sys.argv[2]) if len(sys.argv) > 2 else 1
    z = np.load(os.path.join(ROOT, "attach", "swing_volumes.npz"))
    names = z["tile_names"]
    want = block(tile, r)
    sel = np.isin(names[z["tile_index"]], list(want))
    T, he, kind = z["transform"][sel], z["half_extents"][sel], z["kind"][sel]
    print(f"{sel.sum()} volumes in {sorted(want)}")
    sample = [{"tile": str(tn), "center": T[i, 3, :3].tolist(), "axes_rows_xyz": T[i, :3, :3].tolist(),
               "half_extents": he[i].tolist(), "u0": int(u0), "kind": int(kind[i]), "flags": flag_names(int(kind[i]))}
              for i, (tn, u0) in enumerate(zip(names[z["tile_index"][sel]], z["u0"][sel]))]
    with open(os.path.join(ROOT, "attach", f"sample_{tile}_r{r}.json"), "w") as f:
        json.dump(sample, f, indent=0)
    out = os.path.join(ROOT, "renders")
    os.makedirs(out, exist_ok=True)

    fig, ax = plt.subplots(figsize=(14, 14))
    order = np.argsort(-(he[:, 0] * he[:, 2]))
    for i in order:
        c = box_corners(T[i], he[i])
        top = c[[2, 3, 7, 6]][:, [0, 2]]
        ax.add_patch(Polygon(top, closed=True, fc=COLORS[int(kind[i])], ec="k", lw=0.2, alpha=0.5))
    for k, col in COLORS.items():
        ax.plot([], [], "s", color=col, label=f"kind {k} ({(kind == k).sum()})")
    ax.autoscale_view()
    ax.set_aspect("equal")
    ax.invert_yaxis()
    ax.set_xlabel("x (m)")
    ax.set_ylabel("z (m)")
    ax.legend()
    ax.set_title(f"Swing volumes, top-down (x/z), {tile} +-{r} tiles")
    fig.savefig(os.path.join(out, f"attach_{tile}_top.png"), dpi=110, bbox_inches="tight")
    plt.close(fig)

    fig = plt.figure(figsize=(16, 12))
    ax = fig.add_subplot(projection="3d")
    for k, col in COLORS.items():
        idx = np.where(kind == k)[0]
        if not len(idx):
            continue
        polys = [box_corners(T[i], he[i])[f][:, [0, 2, 1]] for i in idx for f in FACES]
        ax.add_collection3d(Poly3DCollection(polys, fc=col, ec="k", lw=0.05, alpha=0.35))
        ax.plot([], [], "s", color=col, label=f"kind {k}")
    c = T[:, 3, :3]
    ax.set_xlim(c[:, 0].min(), c[:, 0].max())
    ax.set_ylim(c[:, 2].min(), c[:, 2].max())
    ax.set_zlim(0, max(1.0, (c[:, 1] + he[:, 1]).max()))
    span = np.ptp(c, 0)
    ax.set_box_aspect((span[0], span[2], (c[:, 1] + he[:, 1]).max()))
    ax.view_init(elev=30, azim=-60)
    ax.set_xlabel("x")
    ax.set_ylabel("z")
    ax.set_zlabel("y (up)")
    ax.legend()
    ax.set_title(f"Swing volumes, oblique, {tile} +-{r} tiles")
    fig.savefig(os.path.join(out, f"attach_{tile}_3d.png"), dpi=100, bbox_inches="tight")
    plt.close(fig)


if __name__ == "__main__":
    main()
