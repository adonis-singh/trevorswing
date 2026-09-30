"""Statistics table MSM2 (Midtown, baked SwingVolumes) vs GTA v1 (generated), same metrics on both sides.

MSM2 numbers come from data/msm2/attach/swing_volumes.npz and data/gta/msm2_conventions/midtown_tiles.json
(measure_conventions.py). GTA tiles are 128 m squares on a grid anchored at the region's low corner; a tile is
"urban" when more than URBAN_FOOTPRINT of it is more than 6 m above its street level (all Midtown tiles are).

Writes data/gta/volumes/compare_v1_stats.json and volumes/compare_v1_stats.md (numbers only, no game content).
Usage: python volumes/compare_stats.py
"""
import json
import sys
from pathlib import Path

import numpy as np

import gta_collision as gc
import runtime

sys.path.insert(0, str(Path(__file__).resolve().parent / "msm2"))
from measure_conventions import ATTACH, OUT as CONV  # noqa: E402

TILE = 128.0
URBAN_FOOTPRINT = 0.2
GATHER_R = 65.0
POINT_MAX = 2.5
VOL = gc.REPO / "data" / "gta" / "volumes"


def q(a, ps=(5, 25, 50, 75, 95)):
    a = np.asarray(a, np.float64)
    a = a[np.isfinite(a)]
    return {f"p{p}": round(float(np.percentile(a, p)), 2) for p in ps} | {"n": int(len(a))} if len(a) else {"n": 0}


def classes(flags, half):
    """Common classes for both games: panel (bit1), point (<= 2.5 m), box (flags 0), bottom-face box (bit0 set,
    bit1 clear), six-face (bit4)."""
    size = (2 * half).max(1)
    point = size <= POINT_MAX
    return {"panel": (flags & 2) > 0, "point": point & ((flags & 2) == 0),
            "box_flags0": (flags == 0) & ~point, "box_bottom_face(1)": (flags == 1) & ~point,
            "six_face(16,17)": ((flags & 16) > 0) & ~point}


def size_block(flags, half):
    out = {}
    for k, m in classes(flags, half).items():
        if not m.any():
            out[k] = {"count": 0}
            continue
        h = half[m]
        out[k] = {"count": int(m.sum()), "width_x_m": q(2 * h[:, 0]), "height_y_m": q(2 * h[:, 1]), "depth_z_m": q(2 * h[:, 2])}
    return out


def gather(C, R, pts):
    counts = []
    for p in pts:
        near = (np.abs(C[:, 0] - p[0]) < 400) & (np.abs(C[:, 2] - p[2]) < 400)
        d = np.linalg.norm(C[near] - p, axis=1)
        counts.append(int((d < GATHER_R + R[near]).sum()))
    return np.array(counts)


def msm2_side():
    sv = np.load(ATTACH / "swing_volumes.npz")
    tj = json.loads((CONV / "midtown_tiles.json").read_text())
    tnames = list(sv["tile_names"])
    names = sorted(tj)
    sel = np.isin(sv["tile_index"], [tnames.index(t) for t in names])
    flags, half = sv["kind"][sel].astype(np.uint32), sv["half_extents"][sel].astype(np.float64)
    C = sv["center"].astype(np.float64)
    R = sv["radius"].astype(np.float64)
    lo, hi = C[sel].min(0), C[sel].max(0)
    gx, gz = np.meshgrid(np.arange(lo[0], hi[0], 16.0), np.arange(lo[2], hi[2], 16.0))
    street = np.median([tj[t]["street_y"] for t in names])
    pts = np.stack([gx.ravel(), np.full(gx.size, street + 30.0), gz.ravel()], 1)
    g = gather(C, R, pts)
    vols = np.array([tj[t]["volumes"] for t in names], float)
    fa = np.array([tj[t]["facade_area_m2"] for t in names], float)
    return {"tiles": len(names), "volumes": int(sel.sum()),
            "flags": {str(int(f)): int((flags == f).sum()) for f in np.unique(flags)},
            "per_tile": q(vols), "per_1000m2_facade": q(vols / fa * 1000),
            "footprint_frac": q([tj[t]["footprint_m2"] / TILE ** 2 for t in names]),
            "mean_building_height_m": q([tj[t]["mean_height"] for t in names]),
            "facade_area_m2_per_tile": q(fa),
            "sizes": size_block(flags, half),
            "gather_count_30m": q(g, (5, 50, 95, 99)), "gather_frac_over_128": round(float((g > 128).mean()), 3)}


def gta_tile_metrics(hm, x0, y0):
    xs, ys, H = hm["x"], hm["y"], hm["z"]
    ix = (xs >= x0) & (xs < x0 + TILE)
    iy = (ys >= y0) & (ys < y0 + TILE)
    h = H[np.ix_(iy, ix)]
    if not np.isfinite(h).any():
        return None
    street = float(np.nanpercentile(h, 10))
    h = np.where(np.isfinite(h), h, street)
    rel = h - street
    fp = rel > 6
    area = 0.0
    for ax in (0, 1):
        d = np.abs(np.diff(h, axis=ax))
        area += float(d[d > 3].sum())
    return {"street": street, "footprint_frac": float(fp.mean()), "mean_height": float(rel[fp].mean()) if fp.any() else 0.0,
            "facade_area_m2": area}


def gta_side(msm2):
    v = np.load(VOL / "gta_swing_volumes_v1.npz")
    hm = dict(np.load(gc.COLLISION_DIR / "heightmap_1m.npz"))
    x0, x1, y0, y1 = gc.load().index["region_xy"]
    c = v["center"]
    tiles = []
    for tx in np.arange(x0, x1 - TILE + 1, TILE):
        for ty in np.arange(y0, y1 - TILE + 1, TILE):
            m = gta_tile_metrics(hm, tx, ty)
            if m is None:
                continue
            sel = (c[:, 0] >= tx) & (c[:, 0] < tx + TILE) & (c[:, 1] >= ty) & (c[:, 1] < ty + TILE)
            m.update(x0=float(tx), y0=float(ty), volumes=int(sel.sum()))
            tiles.append(m)
    urban = [t for t in tiles if t["footprint_frac"] > URBAN_FOOTPRINT]
    flags, half = v["flags"].astype(np.uint32), v["half_extents"].astype(np.float64)
    in_urban = np.zeros(len(c), bool)
    for t in urban:
        in_urban |= (c[:, 0] >= t["x0"]) & (c[:, 0] < t["x0"] + TILE) & (c[:, 1] >= t["y0"]) & (c[:, 1] < t["y0"] + TILE)
    Cm = runtime.to_msm2(v["transform"])[:, 3, :3]
    R = v["radius"].astype(np.float64)
    pts = []
    for t in urban:
        for gx in np.arange(t["x0"] + 8, t["x0"] + TILE, 16.0):
            for gy in np.arange(t["y0"] + 8, t["y0"] + TILE, 16.0):
                pts.append([gx, t["street"] + 30.0, -gy])
    g = gather(Cm, R, np.array(pts))
    vols = np.array([t["volumes"] for t in urban], float)
    fa = np.array([t["facade_area_m2"] for t in urban], float)
    # closest urban tile to the Midtown median (footprint, mean height, facade area), for the side-by-side render
    ref = np.array([msm2["footprint_frac"]["p50"], msm2["mean_building_height_m"]["p50"], msm2["facade_area_m2_per_tile"]["p50"]])
    feat = np.array([[t["footprint_frac"], t["mean_height"], t["facade_area_m2"]] for t in urban])
    best = urban[int(np.argmin((((feat - ref) / ref) ** 2).sum(1)))]
    return {"tiles_all": len(tiles), "tiles_urban": len(urban), "volumes_all": int(len(c)), "volumes_urban": int(in_urban.sum()),
            "flags_urban": {str(int(f)): int((flags[in_urban] == f).sum()) for f in np.unique(flags[in_urban])},
            "per_tile": q(vols), "per_1000m2_facade": q(vols / fa * 1000),
            "footprint_frac": q([t["footprint_frac"] for t in urban]),
            "mean_building_height_m": q([t["mean_height"] for t in urban]),
            "facade_area_m2_per_tile": q(fa),
            "sizes": size_block(flags[in_urban], half[in_urban]),
            "gather_count_30m": q(g, (5, 50, 95, 99)), "gather_frac_over_128": round(float((g > 128).mean()), 3),
            "closest_tile_to_midtown_median": best}


def md(ms, gt):
    rows = [("tiles", ms["tiles"], gt["tiles_urban"]), ("volumes", ms["volumes"], gt["volumes_urban"])]
    f = lambda d, k="p50": d.get(k, "-")
    for key, label in (("per_tile", "volumes per tile"), ("per_1000m2_facade", "volumes per 1000 m2 facade"),
                       ("footprint_frac", "building footprint fraction"), ("mean_building_height_m", "mean building height (m)"),
                       ("facade_area_m2_per_tile", "facade area per tile (m2)"), ("gather_count_30m", "volumes in a 65 m gather at street+30 m")):
        rows.append((label + " p5 / p50 / p95", f"{f(ms[key], 'p5')} / {f(ms[key])} / {f(ms[key], 'p95')}",
                     f"{f(gt[key], 'p5')} / {f(gt[key])} / {f(gt[key], 'p95')}"))
    rows.append(("gathers over the 128-record cap", ms["gather_frac_over_128"], gt["gather_frac_over_128"]))
    fl = sorted(set(ms["flags"]) | set(gt["flags_urban"]), key=int)
    for k in fl:
        a, b = ms["flags"].get(k, 0), gt["flags_urban"].get(k, 0)
        rows.append((f"flags {k} share", f"{a / ms['volumes']:.3f} ({a})", f"{b / gt['volumes_urban']:.3f} ({b})"))
    for cls in ms["sizes"]:
        a, b = ms["sizes"][cls], gt["sizes"][cls]
        rows.append((f"{cls}: count", a["count"], b["count"]))
        for dim in ("width_x_m", "height_y_m", "depth_z_m"):
            if a["count"] or b["count"]:
                rows.append((f"{cls}: {dim} p5 / p50 / p95",
                             f"{f(a.get(dim, {}), 'p5')} / {f(a.get(dim, {}))} / {f(a.get(dim, {}), 'p95')}" if a["count"] else "-",
                             f"{f(b.get(dim, {}), 'p5')} / {f(b.get(dim, {}))} / {f(b.get(dim, {}), 'p95')}" if b["count"] else "-"))
    out = ["| metric | MSM2 Midtown (baked) | GTA v1 downtown urban tiles |", "|---|---|---|"]
    out += [f"| {a} | {b} | {c} |" for a, b, c in rows]
    return "\n".join(out) + "\n"


def main():
    ms = msm2_side()
    gt = gta_side(ms)
    res = {"msm2_midtown": ms, "gta_v1": gt}
    (VOL / "compare_v1_stats.json").write_text(json.dumps(res, indent=1))
    table = md(ms, gt)
    (Path(__file__).resolve().parent / "compare_v1_stats.md").write_text(
        "# MSM2 Midtown vs GTA v1 swing-volume statistics\n\nGenerated by `volumes/compare_stats.py`. Tiles are 128 m squares; "
        "GTA 'urban' tiles have more than 20% of their area over 6 m above street level. Sizes are full extents in local "
        "axes (x along the face, y up, z depth/normal).\n\n" + table)
    print(table)
    print("closest GTA tile to the Midtown median:", gt["closest_tile_to_midtown_median"])


if __name__ == "__main__":
    main()
