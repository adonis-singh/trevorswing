"""Evidence renders of generated v1 volumes in a GTA area: a ray-cast perspective view of the collision with the volumes
drawn as box outlines, and a top view on the heightmap, both coloured by generator label.

Usage: python volumes/render_area.py <gta cx> <gta cy> <half size m> <out.png> [eye_dx eye_dy eye_dz]
  (eye offset in GTA axes, metres from the area centre at street level + 30 m)
"""
import sys

import matplotlib
matplotlib.use("Agg")
import matplotlib.pyplot as plt
import numpy as np

import gta_collision as gc
import tiers as tr

COLORS = {"facade_panel": "tab:green", "tier_box": "tab:blue", "roof_box": "tab:cyan", "tree_point": "tab:purple",
          "mast_point": "tab:red", "flag_point": "tab:olive", "deck_slab": "tab:orange", "deck_light": "tab:brown",
          "tree_crown": "tab:pink", "billboard_box": "gold", "water_tank_box": "tab:gray"}
EDGES = [(0, 1), (2, 3), (4, 5), (6, 7), (0, 2), (1, 3), (4, 6), (5, 7), (0, 4), (1, 5), (2, 6), (3, 7)]


def load_volumes(path=gc.DATA / "volumes" / "gta_swing_volumes_v1.npz"):  # the pipeline's data dir: data/gta or a world tile
    v = np.load(path)
    names = [str(x) for x in v["label_names"]]
    return v["transform"].astype(np.float64), v["half_extents"].astype(np.float64), v["flags"], [names[i] for i in v["label"]]


def corners(M, h):
    return np.array([M[3, :3] + sx * h[0] * M[0, :3] + sy * h[1] * M[1, :3] + sz * h[2] * M[2, :3]
                     for sx in (-1, 1) for sy in (-1, 1) for sz in (-1, 1)])


def camera(eye, center, w, h, fov):
    f = center - eye
    f /= np.linalg.norm(f)
    r = np.cross(f, [0, 0, 1.0])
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


def perspective(ax, sc, eye, center, vols, sel, title, w=1600, h=1100, fov=55):
    d, project = camera(eye, center, w, h, fov)
    t, n = tr.cast(sc, np.broadcast_to(eye, d.shape), d)
    light = np.array([0.4, 0.3, 0.8])
    light /= np.linalg.norm(light)
    img = np.where(np.isfinite(t), np.abs(n @ light) * 0.7 + 0.3, 1.0).reshape(h, w)
    depth = t.reshape(h, w)
    ax.imshow(img, cmap="gray", vmin=0, vmax=1)
    M, H, _, labels = vols
    for i in sel:
        cs = corners(M[i], H[i])
        for a, b in EDGES:
            s = np.linspace(0, 1, 24)[:, None]
            pts = cs[a] * (1 - s) + cs[b] * s
            uv, z = project(pts)
            ui = np.clip(uv[:, 0].astype(int), 0, w - 1)
            vi = np.clip(uv[:, 1].astype(int), 0, h - 1)
            vis = (z > 0.5) & (np.linalg.norm(pts - eye, axis=1) <= depth[vi, ui] + 1.0)
            uv[~vis] = np.nan
            ax.plot(uv[:, 0], uv[:, 1], color=COLORS[labels[i]], lw=0.8)
    ax.set_xlim(0, w)
    ax.set_ylim(h, 0)
    ax.set_axis_off()
    ax.set_title(title, fontsize=11)


def top_view(ax, hm, cx, cy, half, vols, sel):
    xs, ys, z = hm["x"], hm["y"], hm["z"]
    ix = (xs >= cx - half) & (xs <= cx + half)
    iy = (ys >= cy - half) & (ys <= cy + half)
    ax.imshow(z[np.ix_(iy, ix)], origin="lower", cmap="gray", extent=[xs[ix][0], xs[ix][-1], ys[iy][0], ys[iy][-1]])
    M, H, _, labels = vols
    for i in sel:
        c = M[i, 3, :2]
        X, Z = M[i, 0, :2] * H[i, 0], M[i, 2, :2] * H[i, 2]
        q = np.array([c - X - Z, c + X - Z, c + X + Z, c - X + Z, c - X - Z])
        ax.plot(q[:, 0], q[:, 1], color=COLORS[labels[i]], lw=1.0)
        if labels[i] == "facade_panel":
            ax.plot([c[0], c[0] + M[i, 2, 0] * 2.5], [c[1], c[1] + M[i, 2, 1] * 2.5], color=COLORS[labels[i]], lw=0.6)
    ax.set_xlim(cx - half, cx + half)
    ax.set_ylim(cy - half, cy + half)
    ax.set_aspect("equal")


def main():
    cx, cy, half, out = float(sys.argv[1]), float(sys.argv[2]), float(sys.argv[3]), sys.argv[4]
    eye_off = np.array([float(x) for x in sys.argv[5:8]]) if len(sys.argv) > 7 else np.array([-1.1, -1.3, 1.25]) * half
    col = gc.load()
    V, T, _ = col.subset(col.default_mask())
    c = V[T].mean(1)
    m = (np.abs(c[:, 0] - cx) < half + 80) & (np.abs(c[:, 1] - cy) < half + 80)
    sc = tr.scene_of(V, T[m])
    hm = dict(np.load(gc.COLLISION_DIR / "heightmap_1m.npz"))
    vols = load_volumes()
    M = vols[0]
    sel = np.nonzero((np.abs(M[:, 3, 0] - cx) <= half + 60) & (np.abs(M[:, 3, 1] - cy) <= half + 60))[0]
    street = float(np.nanpercentile(hm["z"][np.ix_((hm["y"] >= cy - half) & (hm["y"] <= cy + half), (hm["x"] >= cx - half) & (hm["x"] <= cx + half))], 10))
    center = np.array([cx, cy, street + 30.0])
    fig = plt.figure(figsize=(30, 12), dpi=80)
    ax1 = fig.add_axes([0.0, 0.0, 0.6, 0.95])
    ax2 = fig.add_axes([0.62, 0.05, 0.37, 0.88])
    counts = {k: int(sum(vols[3][i] == k for i in sel)) for k in COLORS}
    perspective(ax1, sc, center + eye_off, center, vols, sel,
                f"GTA V collision + generated v1 swing volumes, {2 * half:.0f} m square at ({cx:.0f}, {cy:.0f}): {len(sel)} volumes")
    top_view(ax2, hm, cx, cy, half, vols, sel)
    for k, col_ in COLORS.items():
        ax2.plot([], [], color=col_, label=f"{k} ({counts[k]})")
    ax2.legend(loc="upper right", fontsize=10)
    ax2.set_title("top view on the heightmap (panel ticks = outward +Z)")
    fig.savefig(out)
    plt.close(fig)
    print(out, len(sel), counts)


if __name__ == "__main__":
    main()
