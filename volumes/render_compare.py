"""Side-by-side evidence render: an MSM2 Midtown tile with its baked SwingVolumes next to a 128 m downtown LS tile with
the generated v1 volumes, same camera offset, same shading, both in MSM2 space (GTA converted with runtime.to_msm2).

Usage: python volumes/render_compare.py <msm2 tile> <gta x0> <gta y0> <out.png> [eye_dx eye_dy eye_dz]
  (gta x0, y0 = GTA world low corner of the 128 m square)
"""
import sys

import matplotlib
matplotlib.use("Agg")
import matplotlib.pyplot as plt
import numpy as np
import open3d as o3d

sys.path.insert(0, str(__import__("pathlib").Path(__file__).resolve().parent / "msm2"))
import gta_collision as gc  # noqa: E402
import measure_conventions as mc  # noqa: E402
import render_msm2 as rm  # noqa: E402
import runtime  # noqa: E402

TILE = 128.0
MARGIN = 50.0


def gta_scene(x0, y0):
    col = gc.load()
    V, T, _ = col.subset(col.default_mask())
    c = V[T].mean(1)
    keep = (c[:, 0] > x0 - MARGIN) & (c[:, 0] < x0 + TILE + MARGIN) & (c[:, 1] > y0 - MARGIN) & (c[:, 1] < y0 + TILE + MARGIN)
    Vm = V.astype(np.float64) @ runtime.GTA_TO_MSM2[:, :3].T.astype(np.float64)
    sc = o3d.t.geometry.RaycastingScene()
    sc.add_triangles(o3d.core.Tensor(Vm.astype(np.float32)), o3d.core.Tensor(T[keep].astype(np.uint32)))
    return sc, int(keep.sum())


def gta_volumes(x0, y0):
    v = np.load(gc.REPO / "data" / "gta" / "volumes" / "gta_swing_volumes_v1.npz")
    c = v["center"]
    m = (c[:, 0] >= x0) & (c[:, 0] < x0 + TILE) & (c[:, 1] >= y0) & (c[:, 1] < y0 + TILE)
    T = runtime.to_msm2(v["transform"][m])
    return [{"transform": t, "half_extents": h, "flags": int(f)} for t, h, f in zip(T, v["half_extents"][m], v["flags"][m])]


def msm2_volumes(tile):
    sv = np.load(mc.ATTACH / "swing_volumes.npz")
    idx = np.nonzero(sv["tile_index"] == list(sv["tile_names"]).index(tile))[0]
    return [{"transform": sv["transform"][i].astype(np.float64), "half_extents": sv["half_extents"][i],
             "flags": int(sv["kind"][i])} for i in idx]


def panel(ax, sc, center, eye_off, vols, title):
    eye = center + np.array(eye_off, float)
    img, depth, project = rm.shade(sc, eye, center)
    project.eye = eye
    ax.imshow(img, cmap="gray", vmin=0, vmax=1)
    rm.draw_volumes(ax, vols, project, depth)
    ax.set_xlim(0, img.shape[1])
    ax.set_ylim(img.shape[0], 0)
    for f, c in rm.FLAG_COLORS.items():
        ax.plot([], [], color=c, label=f"flags {f} ({sum(v['flags'] == f for v in vols)})")
    ax.legend(loc="upper right", fontsize=9)
    ax.set_axis_off()
    ax.set_title(title, fontsize=11)


def main():
    tile, gx0, gy0, out = sys.argv[1], float(sys.argv[2]), float(sys.argv[3]), sys.argv[4]
    eye_off = tuple(float(x) for x in sys.argv[5:8]) if len(sys.argv) > 7 else (-140, 160, 170)
    fig, axs = plt.subplots(1, 2, figsize=(28, 10), dpi=90)
    geo = mc.Geo()
    sc, ntri, _, _ = mc.build_scene(geo, tile)
    x0, z0 = mc.tile_origin(tile)
    mv = msm2_volumes(tile)
    panel(axs[0], sc, np.array([x0 + 64, 30, z0 + 64]), eye_off, mv,
          f"MSM2 {tile} (Midtown): decoded geometry + baked SwingVolumes ({len(mv)})")
    gsc, gtri = gta_scene(gx0, gy0)
    gv = gta_volumes(gx0, gy0)
    # MSM2-space centre of the GTA square: x = gta x, z = -gta y
    street = float(np.median([v["transform"][3, 1] - v["half_extents"][1] for v in gv if v["flags"] == 2] or [0.0]))
    c = np.array([gx0 + 64, street + 30, -(gy0 + 64)])
    panel(axs[1], gsc, c, eye_off, gv,
          f"GTA V downtown LS x {gx0:.0f}..{gx0 + 128:.0f}, y {gy0:.0f}..{gy0 + 128:.0f}: collision + generated v1 volumes ({len(gv)}), MSM2 axes")
    fig.tight_layout()
    fig.savefig(out)
    plt.close(fig)
    print(out, len(mv), len(gv))


if __name__ == "__main__":
    main()
