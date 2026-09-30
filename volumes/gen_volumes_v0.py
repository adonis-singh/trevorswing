"""v0 generated swing volumes for downtown Los Santos in MSM2's SwingVolumes record layout (assets/ATTACH_DATA.md).

GTA world space (z up, metres). Local axes follow MSM2's conventions: row 0 = local X (along the face),
row 1 = local Y (world up), row 2 = local Z (outward normal for panels); rows are right-handed.
MSM2 space is Y-up; the proper rotation (x, y, z)_gta -> (x, z, -y) maps one to the other (see README).

Kinds generated (flags per ATTACH_DATA.md, bit assignment inferred there and not yet confirmed in code):
  2  AttachToInterior   0.4 m facade panels on every side face of each building tier box
  0  -                  solid boxes for small tiers (rooftop structures, kiosks), max half extent <= 12 m
  16 CustomLineAttach   1 m cubes at pole tops (street lights, signals, masts) and tree-trunk tops
Not generated yet: bridges/overpasses (flags 1), canopy slabs (17).
"""
import json

import matplotlib
matplotlib.use("Agg")
import matplotlib.pyplot as plt
import numpy as np
from mpl_toolkits.mplot3d.art3d import Poly3DCollection

import gta_collision as gc

F = gc.REPO / "data" / "gta" / "features"
OUT = gc.REPO / "data" / "gta" / "volumes"
RENDERS = gc.REPO / "data" / "gta" / "renders"
PANEL_THICK = 0.4
PANEL_MAX_W = 43.0
SMALL_BOX_HALF = 12.0
CUBE = 1.0
TREE_MIN_H = 6.0
UP = np.array([0.0, 0.0, 1.0])


def in_box(b, p):
    d = np.asarray(p[:2]) - b["center_xy"]
    return abs(d @ b["axis_u"]) <= b["half_u"] and abs(d @ b["axis_v"]) <= b["half_v"]


def volume(center, x_axis, y_axis, z_axis, half, flags, kind, src):
    m = np.eye(4)
    m[0, :3], m[1, :3], m[2, :3], m[3, :3] = x_axis, y_axis, z_axis, center
    half = np.asarray(half, np.float64)
    return {"transform": m, "half_extents": half, "center": np.asarray(center, np.float64),
            "radius": float(np.linalg.norm(half)), "u0": 1, "flags": flags, "kind": kind, "source": src}


def facade_panels(boxes):
    vols = []
    by_bld = {}
    for i, b in enumerate(boxes):
        by_bld.setdefault(b["building"], []).append(i)
    for i, b in enumerate(boxes):
        c = np.array(b["center_xy"]); u = np.array(b["axis_u"]); v = np.array(b["axis_v"])
        for n2, t2, half_n, half_t in ((u, v, b["half_u"], b["half_v"]), (-u, -v, b["half_u"], b["half_v"]),
                                       (v, -u, b["half_v"], b["half_u"]), (-v, u, b["half_v"], b["half_u"])):
            n = np.array([n2[0], n2[1], 0.0])
            x = np.cross(UP, n)
            width = 2 * half_t
            k = int(np.ceil(width / PANEL_MAX_W))
            for j in range(k):
                s = -half_t + width * (j + 0.5) / k
                wall_xy = c + n2 * half_n + np.array(x[:2]) * s
                probe = wall_xy + n2 * 0.5
                below = [boxes[o]["z_top"] for o in by_bld[b["building"]]
                         if o != i and boxes[o]["z_top"] < b["z_top"] and in_box(boxes[o], probe)]
                z0 = max(below) if below else b["z_bottom"]
                if b["z_top"] - z0 < 1.0:
                    continue
                center = np.array([*(wall_xy - n2 * PANEL_THICK / 2), 0.5 * (z0 + b["z_top"])])
                vols.append(volume(center, x, UP, n, [width / k / 2, (b["z_top"] - z0) / 2, PANEL_THICK / 2],
                                   2, "facade_panel", {"box": i}))
    return vols


def solid_boxes(boxes):
    vols = []
    for i, b in enumerate(boxes):
        if max(b["half_u"], b["half_v"]) > SMALL_BOX_HALF:
            continue
        u = np.array([*b["axis_u"], 0.0])
        below = [o["z_top"] for o in boxes if o["building"] == b["building"] and o["z_top"] < b["z_top"] and in_box(o, b["center_xy"])]
        z0 = max(below) if below else b["z_bottom"]
        center = np.array([*b["center_xy"], 0.5 * (z0 + b["z_top"])])
        vols.append(volume(center, u, UP, np.cross(u, UP), [b["half_u"], (b["z_top"] - z0) / 2, b["half_v"]],
                           0, "solid_box", {"box": i}))
    return vols


def point_cubes(poles):
    vols = []
    ex, ey = np.array([1.0, 0, 0]), np.array([0, 1.0, 0])
    for i, p in enumerate(poles):
        if p.get("tree_trunk") and p["height"] < TREE_MIN_H:
            continue
        top = np.array(p["top"])
        kind = "tree_top" if p.get("tree_trunk") else "pole_top"
        # local Y = world up, local Z = -world y keeps the frame right-handed (x cross up = -y)
        vols.append(volume(top, ex, UP, -ey, [CUBE / 2] * 3, 16, kind, {"pole": i}))
    return vols


def draw_box(ax, vol, color):
    m = vol["transform"]; h = vol["half_extents"]
    corners = np.array([m[3, :3] + sx * h[0] * m[0, :3] + sy * h[1] * m[1, :3] + sz * h[2] * m[2, :3]
                        for sx in (-1, 1) for sy in (-1, 1) for sz in (-1, 1)])
    faces = [[0, 1, 3, 2], [4, 5, 7, 6], [0, 1, 5, 4], [2, 3, 7, 6], [0, 2, 6, 4], [1, 3, 7, 5]]
    ax.add_collection3d(Poly3DCollection([corners[f] for f in faces], facecolor=color, edgecolor="k", lw=0.15, alpha=0.35))


def render(vols, center_xy, half, path, title):
    colors = {"facade_panel": "tab:green", "solid_box": "tab:blue", "pole_top": "tab:purple", "tree_top": "tab:olive"}
    fig = plt.figure(figsize=(12, 12), dpi=100)
    ax = fig.add_subplot(projection="3d")
    sel = [v for v in vols if abs(v["center"][0] - center_xy[0]) < half and abs(v["center"][1] - center_xy[1]) < half]
    for v in sel:
        draw_box(ax, v, colors[v["kind"]])
    ax.set_xlim(center_xy[0] - half, center_xy[0] + half); ax.set_ylim(center_xy[1] - half, center_xy[1] + half)
    ax.set_zlim(0, 340); ax.set_box_aspect((1, 1, 340 / (2 * half)))
    ax.set_xlabel("x"); ax.set_ylabel("y"); ax.set_zlabel("z (up)")
    for k, c in colors.items():
        ax.scatter([], [], c=c, label=f"{k} ({sum(v['kind'] == k for v in sel)})")
    ax.legend(); ax.set_title(title); ax.view_init(28, -60)
    fig.tight_layout(); fig.savefig(path); plt.close(fig)


def main():
    OUT.mkdir(parents=True, exist_ok=True)
    boxes = json.loads((F / "boxes.json").read_text())
    poles = json.loads((F / "poles.json").read_text())
    vols = facade_panels(boxes) + solid_boxes(boxes) + point_cubes(poles)
    kinds = ["facade_panel", "solid_box", "pole_top", "tree_top"]
    np.savez_compressed(
        OUT / "gta_swing_volumes_v0.npz",
        transform=np.array([v["transform"] for v in vols], np.float32),
        half_extents=np.array([v["half_extents"] for v in vols], np.float32),
        center=np.array([v["center"] for v in vols], np.float32),
        radius=np.array([v["radius"] for v in vols], np.float32),
        u0=np.array([v["u0"] for v in vols], np.uint32),
        flags=np.array([v["flags"] for v in vols], np.uint32),
        kind=np.array([kinds.index(v["kind"]) for v in vols], np.uint8),
        kind_names=np.array(kinds),
        source_index=np.array([next(iter(v["source"].values())) for v in vols], np.int32),
    )
    c = np.array([v["center"] for v in vols])
    x0, x1, y0, y1 = json.loads((gc.COLLISION_DIR / "index.json").read_text())["region_xy"]
    tiles = np.floor((c[:, 0] - x0) / 130).astype(int) * 1000 + np.floor((c[:, 1] - y0) / 130).astype(int)
    per_tile = np.bincount(np.unique(tiles, return_inverse=True)[1])
    stats = {k: int(sum(v["kind"] == k for v in vols)) for k in kinds}
    stats.update({"total": len(vols), "tiles_130m_with_volumes": int(len(per_tile)),
                  "per_tile_median": float(np.median(per_tile)), "per_tile_max": int(per_tile.max()),
                  "msm2_midtown_per_tile_median": 112})
    (OUT / "gta_swing_volumes_v0_stats.json").write_text(json.dumps(stats, indent=1))
    print(json.dumps(stats, indent=1))
    render(vols, (-60, -800), 260, RENDERS / "volumes_v0_core_3d.png", "Generated swing volumes v0, Pillbox Hill core (520 m square)")
    render(vols, (-150, -950), 110, RENDERS / "volumes_v0_milehigh_3d.png", "Generated swing volumes v0, Mile High Club block")


if __name__ == "__main__":
    main()
