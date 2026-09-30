"""Statistics table MSM2 (Midtown, baked SwingVolumes) vs GTA v1 (generated), same metrics on both sides.

MSM2 numbers come from data/msm2/attach/swing_volumes.npz and data/gta/msm2_conventions/midtown_tiles.json
(measure_conventions.py). GTA tiles are 128 m squares on a grid anchored at the region's low corner, measured with
the same tile_metrics function on the GTA collision converted to MSM2 axes. A GTA tile is "urban" when more than
URBAN_FOOTPRINT of it is more than 6 m above its street level, and "high-rise" when in addition its mean building
height is at least Midtown's 5th percentile.

Writes data/gta/volumes/compare_v1_stats.json and volumes/compare_v1_stats.md (numbers only, no game content).
Usage: python volumes/compare_stats.py
"""
import json
import sys
from pathlib import Path

import numpy as np

import gta_collision as gc
import runtime
import tiers as tr

sys.path.insert(0, str(Path(__file__).resolve().parent / "msm2"))
from measure_conventions import ATTACH, OUT as CONV, tile_metrics  # noqa: E402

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


def local_street(sc, M, H):
    """measure_conventions.measure_panels' street probe: first surface below a point 3 m above the panel bottom and
    4 m out from the panel's outer face (local +Z). NaN when nothing is hit within 60 m."""
    org = M[:, 3, :3] + (H[:, 2:3] + 4.0) * M[:, 2, :3] + (3.0 - H[:, 1:2]) * M[:, 1, :3]
    t, _ = tr.cast(sc, org, np.array([0.0, -1.0, 0.0]), 60.0)
    return org[:, 1] - t


def volume_block(M, H, flags, street, local):
    """Shared per-volume metrics; M, H in MSM2 axes, street = street y of each volume's tile, local = local street
    below each panel (local_street, NaN for other volumes)."""
    cls = classes(flags, H)
    top, bot = M[:, 3, 1] + H[:, 1], M[:, 3, 1] - H[:, 1]
    box = cls["box_flags0"]
    on_street = box & (bot - street < 1.5)
    lp = cls["panel"] & np.isfinite(local)
    return {"sizes": size_block(flags, H),
            "panel_top_above_street_m": q((top - street)[cls["panel"]], (1, 5, 10, 25, 50, 75, 95)),
            "panel_bottom_minus_street_m": q((bot - street)[cls["panel"]], (5, 25, 50, 75, 95)),
            "panel_reaches_street_frac": round(float(((bot - street)[cls["panel"]] <= 1.0).mean()), 3),
            "panel_bottom_minus_local_street_m": q((bot - local)[lp], (5, 25, 50, 75, 95)),
            "panel_reaches_local_street_frac": round(float(((bot - local)[lp] <= 1.0).mean()), 3),
            "boxes_street_standing": int(on_street.sum()), "boxes_elevated": int((box & ~on_street).sum()),
            "box_street_height_m": q((2 * H[:, 1])[on_street]), "box_elevated_height_m": q((2 * H[:, 1])[box & ~on_street])}


TILE_KEYS = ("footprint_frac", "mean_building_height_m", "facade_area_m2", "volumes_per_tile", "volumes_per_1000m2_facade",
             "facade_cov_ground_level", "facade_cov_setback", "overhang_m2", "overhang_cov_any", "overhang_cov_bottom_face")


def tile_block(rows):
    out = {k: q([r.get(k, np.nan) if r.get(k) is not None else np.nan for r in rows]) for k in TILE_KEYS}
    band = {}
    for r in rows:
        for k, (n, c) in (r.get("facade_cov_by_height") or {}).items():
            if c is not None:
                band.setdefault(k, [0, 0.0])
                band[k][0] += n
                band[k][1] += n * c
    out["facade_cov_by_height_band"] = {k: round(v[1] / v[0], 3) for k, v in band.items() if v[0]}
    return out


def tile_row(met, n):
    return {"footprint_frac": met["footprint_m2"] / TILE ** 2, "mean_building_height_m": met["mean_height"],
            "facade_area_m2": met["facade_area_m2"], "volumes_per_tile": n,
            "volumes_per_1000m2_facade": n / met["facade_area_m2"] * 1000 if met["facade_area_m2"] else np.nan,
            **{k: met.get(k) for k in ("facade_cov_ground_level", "facade_cov_setback", "overhang_m2", "overhang_cov_any",
                                       "overhang_cov_bottom_face", "facade_cov_by_height")}}


def msm2_side():
    sv = np.load(ATTACH / "swing_volumes.npz")
    tj = json.loads((CONV / "midtown_tiles.json").read_text())
    tnames = list(sv["tile_names"])
    names = sorted(tj)
    sel = np.isin(sv["tile_index"], [tnames.index(t) for t in names])
    flags, half = sv["kind"][sel].astype(np.uint32), sv["half_extents"][sel].astype(np.float64)
    M = sv["transform"][sel].astype(np.float64)
    street = np.array([tj[tnames[i]]["street_y"] for i in sv["tile_index"][sel]])
    pn = np.load(CONV / "midtown_panel.npz")
    local_all = np.full(len(sv["kind"]), np.nan)
    local_all[pn["index"]] = pn["street_y"]
    local = local_all[sel]
    C = sv["center"].astype(np.float64)
    R = sv["radius"].astype(np.float64)
    lo, hi = C[sel].min(0), C[sel].max(0)
    gx, gz = np.meshgrid(np.arange(lo[0], hi[0], 16.0), np.arange(lo[2], hi[2], 16.0))
    pts = np.stack([gx.ravel(), np.full(gx.size, np.median(street) + 30.0), gz.ravel()], 1)
    g = gather(C, R, pts)
    rows = [tile_row(tj[t], tj[t]["volumes"]) for t in names]
    return {"tiles": len(names), "volumes": int(sel.sum()),
            "flags": {str(int(f)): int((flags == f).sum()) for f in np.unique(flags)},
            **tile_block(rows), **volume_block(M, half, flags, street, local),
            "gather_count_30m": q(g, (5, 50, 95, 99)), "gather_frac_over_128": round(float((g > 128).mean()), 3)}


def gta_side(msm2):
    v = np.load(VOL / "gta_swing_volumes_v1.npz")
    labels = [str(x) for x in v["label_names"]]
    col = gc.load()
    x0, x1, y0, y1 = col.index["region_xy"]
    V, T, _ = col.subset(col.default_mask())
    R3 = runtime.GTA_TO_MSM2[:, :3].astype(np.float64)
    sc = tr.scene_of(V.astype(np.float64) @ R3.T, T)
    hm = dict(np.load(gc.COLLISION_DIR / "heightmap_1m.npz"))
    Mm = runtime.to_msm2(v["transform"])
    H = v["half_extents"].astype(np.float64)
    flags = v["flags"].astype(np.uint32)
    local = np.full(len(flags), np.nan)
    pm = (flags & 2) > 0
    local[pm] = local_street(sc, Mm[pm], H[pm])
    c = v["center"]
    tiles = []
    for tx in np.arange(x0, x1 - TILE + 1, TILE):
        for ty in np.arange(y0, y1 - TILE + 1, TILE):
            ix = (hm["x"] >= tx) & (hm["x"] < tx + TILE)
            iy = (hm["y"] >= ty) & (hm["y"] < ty + TILE)
            h = hm["z"][np.ix_(iy, ix)]
            if not np.isfinite(h).any():
                continue
            street = float(np.nanpercentile(h, 10))
            insq = (c[:, 0] >= tx) & (c[:, 0] < tx + TILE) & (c[:, 1] >= ty) & (c[:, 1] < ty + TILE)
            near = np.nonzero((np.abs(c[:, 0] - tx - 64) < 164) & (np.abs(c[:, 1] - ty - 64) < 164))[0]
            vols = [{"transform": Mm[i], "half_extents": H[i], "flags": int(flags[i])} for i in near]
            met = tile_metrics(sc, (tx, -(ty + TILE)), vols, street)
            tiles.append({"x0": float(tx), "y0": float(ty), "street": street, "in": insq, **tile_row(met, int(insq.sum()))})
    urban = [t for t in tiles if t["footprint_frac"] > URBAN_FOOTPRINT]
    high = [t for t in urban if t["mean_building_height_m"] >= msm2["mean_building_height_m"]["p5"]]
    res = {"tiles_all": len(tiles), "volumes_all": int(len(c)),
           "labels_all": {k: int((v["label"] == i).sum()) for i, k in enumerate(labels)}}
    for name, sub in (("urban", urban), ("highrise", high)):
        m = np.zeros(len(c), bool)
        street = np.zeros(len(c))
        for t in sub:
            m |= t["in"]
            street[t["in"]] = t["street"]
        pts = np.array([[gx, t["street"] + 30.0, -gy] for t in sub for gx in np.arange(t["x0"] + 8, t["x0"] + TILE, 16.0)
                        for gy in np.arange(t["y0"] + 8, t["y0"] + TILE, 16.0)])
        g = gather(Mm[:, 3, :3], v["radius"].astype(np.float64), pts)
        res[name] = {"tiles": len(sub), "volumes": int(m.sum()),
                     "flags": {str(int(f)): int((flags[m] == f).sum()) for f in np.unique(flags[m])},
                     "labels": {k: int((v["label"][m] == i).sum()) for i, k in enumerate(labels)},
                     **tile_block(sub), **volume_block(Mm[m], H[m], flags[m], street[m], local[m]),
                     "gather_count_30m": q(g, (5, 50, 95, 99)), "gather_frac_over_128": round(float((g > 128).mean()), 3)}
    ref = np.array([msm2["footprint_frac"]["p50"], msm2["mean_building_height_m"]["p50"], msm2["facade_area_m2"]["p50"]])
    feat = np.array([[t["footprint_frac"], t["mean_building_height_m"], t["facade_area_m2"]] for t in high])
    order = np.argsort((((feat - ref) / ref) ** 2).sum(1))
    res["closest_tiles_to_midtown_median"] = [{k: t[k] for k in ("x0", "y0", "footprint_frac", "mean_building_height_m",
                                                                  "facade_area_m2", "volumes_per_tile")} for t in (high[i] for i in order[:5])]
    return res


def fmt(d, keys=("p5", "p50", "p95")):
    return " / ".join(str(d.get(k, "-")) for k in keys) if d.get("n") else "-"


def md(ms, gu, gh):
    cols = (ms, gu, gh)
    rows = [("tiles", *[c["tiles"] for c in cols]), ("volumes", *[c["volumes"] for c in cols])]
    for key, label in (("volumes_per_tile", "volumes per tile"), ("volumes_per_1000m2_facade", "volumes per 1000 m2 facade"),
                       ("footprint_frac", "building footprint fraction"), ("mean_building_height_m", "mean building height (m)"),
                       ("facade_area_m2", "facade area per tile (m2)"),
                       ("facade_cov_ground_level", "facade coverage, faces rising from the street"),
                       ("facade_cov_setback", "facade coverage, setback faces"),
                       ("overhang_cov_any", "overhang cells covered by any volume"),
                       ("overhang_cov_bottom_face", "overhang cells covered by a bottom-face volume"),
                       ("gather_count_30m", "volumes in a 65 m gather at street+30 m")):
        rows.append((label + " p5 / p50 / p95", *[fmt(c[key]) for c in cols]))
    rows.append(("gathers over the 128-record cap", *[c["gather_frac_over_128"] for c in cols]))
    for b in ms["facade_cov_by_height_band"]:
        rows.append((f"facade coverage by height band {b} m", *[c["facade_cov_by_height_band"].get(b, "-") for c in cols]))
    fl = sorted(set(ms["flags"]) | set(gu["flags"]), key=int)
    for k in fl:
        rows.append((f"flags {k} share", *[f"{c['flags'].get(k, 0) / c['volumes']:.3f} ({c['flags'].get(k, 0)})" for c in cols]))
    rows.append(("panel top above street p1 / p5 / p10 / p25 / p50",
                 *[fmt(c["panel_top_above_street_m"], ("p1", "p5", "p10", "p25", "p50")) for c in cols]))
    rows.append(("panel bottom minus street p5 / p50 / p95", *[fmt(c["panel_bottom_minus_street_m"]) for c in cols]))
    rows.append(("panels reaching the street (bottom <= street + 1)", *[c["panel_reaches_street_frac"] for c in cols]))
    rows.append(("panel bottom minus local street p5 / p50 / p95", *[fmt(c["panel_bottom_minus_local_street_m"]) for c in cols]))
    rows.append(("panels reaching the local street (bottom <= local street + 1)",
                 *[c["panel_reaches_local_street_frac"] for c in cols]))
    rows.append(("flags-0 boxes standing on the street / elevated", *[f"{c['boxes_street_standing']} / {c['boxes_elevated']}" for c in cols]))
    rows.append(("street box height p5 / p50 / p95", *[fmt(c["box_street_height_m"]) for c in cols]))
    rows.append(("elevated box height p5 / p50 / p95", *[fmt(c["box_elevated_height_m"]) for c in cols]))
    for cls in ms["sizes"]:
        rows.append((f"{cls}: count", *[c["sizes"][cls]["count"] for c in cols]))
        for dim in ("width_x_m", "height_y_m", "depth_z_m"):
            rows.append((f"{cls}: {dim} p5 / p50 / p95", *[fmt(c["sizes"][cls].get(dim, {})) for c in cols]))
    out = ["| metric | MSM2 Midtown (baked) | GTA v1, urban tiles | GTA v1, high-rise tiles |", "|---|---|---|---|"]
    out += ["| " + " | ".join(str(x) for x in r) + " |" for r in rows]
    return "\n".join(out) + "\n"


def main():
    ms = msm2_side()
    gt = gta_side(ms)
    res = {"msm2_midtown": ms, "gta_v1": gt}
    (VOL / "compare_v1_stats.json").write_text(json.dumps(res, indent=1, default=lambda o: None))
    table = md(ms, gt["urban"], gt["highrise"])
    (Path(__file__).resolve().parent / "compare_v1_stats.md").write_text(
        "# MSM2 Midtown vs GTA v1 swing-volume statistics\n\nGenerated by `volumes/compare_stats.py`. Tiles are 128 m squares "
        "measured with the same function on both games (`measure_conventions.tile_metrics`). GTA 'urban' tiles have more than "
        "20% of their area over 6 m above street level; 'high-rise' tiles are urban tiles whose mean building height is at "
        "least Midtown's 5th percentile. Sizes are full extents in local axes (x along the face, y up, z depth/normal). "
        "Coverage = share of facade sample points (0.3 m outside a heightmap step, at 25/50/75% of its height) within "
        "1.5 m of a volume.\n\n" + table)
    print(table)
    print("closest GTA tiles to the Midtown median:", json.dumps(gt["closest_tiles_to_midtown_median"], indent=1))


if __name__ == "__main__":
    main()
