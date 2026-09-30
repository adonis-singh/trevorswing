"""Summarise the measurements from measure_conventions.py / point_volumes.py into the numbers quoted in
volumes/MSM2_CONVENTIONS.md. Writes data/gta/msm2_conventions/<district>_summary.json and prints it.

Usage: python volumes/msm2/analyze_conventions.py <district>
"""
import collections
import json
import re
import sys

import numpy as np

from measure_conventions import ATTACH, OUT

GATHER_R = 62.0 + 3.0   # docs/re/attach-points.md: sphere query radius cfg+0x08 + 3, BroadSearchRadius 62
POINT_MAX = 2.5


def q(a, ps=(5, 25, 50, 75, 95)):
    a = np.asarray(a, np.float64)
    a = a[np.isfinite(a)]
    return {"n": int(len(a)), **{f"p{p}": round(float(np.percentile(a, p)), 2) for p in ps}} if len(a) else {"n": 0}


def frac(m):
    m = np.asarray(m)
    return round(float(m.mean()), 3) if len(m) else None


def panel_segmentation(M, h, idx):
    """Panels grouped by facade plane (same normal within 3 deg, plane offset within 0.3 m, overlapping heights):
    panels per facade, gap between neighbours along the facade, and whether neighbours share the same top."""
    Z = M[idx, 2, :3]
    C = M[idx, 3, :3]
    X = M[idx, 0, :3]
    hx, hy, hz = h[idx].T
    d = np.einsum("ij,ij->i", C, Z) + hz          # outer face offset along the normal
    az = np.degrees(np.arctan2(Z[:, 0], Z[:, 2]))
    key = np.round(az / 3).astype(int) * 100000 + np.round(d / 0.3).astype(int)
    groups = collections.defaultdict(list)
    for i, k in enumerate(key):
        groups[k].append(i)
    per, gaps, same_top, same_bottom = [], [], [], []
    for g in groups.values():
        g = np.array(g)
        u = np.einsum("ij,ij->i", C[g], X[g[0]][None])
        order = np.argsort(u)
        g, u = g[order], u[order]
        lo, hi = u - hx[g], u + hx[g]
        # facade = chain of panels whose along-facade intervals touch within 1 m
        runs, cur = [], [0]
        for j in range(1, len(g)):
            if lo[j] - hi[cur[-1]] <= 1.0 and abs(u[j] - u[cur[-1]]) > 0.1:
                cur.append(j)
            else:
                runs.append(cur)
                cur = [j]
        runs.append(cur)
        for r in runs:
            per.append(len(r))
            for a, b in zip(r[:-1], r[1:]):
                gaps.append(lo[b] - hi[a])
                ta, tb = C[g[a], 1] + hy[g[a]], C[g[b], 1] + hy[g[b]]
                ba, bb = C[g[a], 1] - hy[g[a]], C[g[b], 1] - hy[g[b]]
                same_top.append(abs(ta - tb) < 0.5)
                same_bottom.append(abs(ba - bb) < 0.5)
    return {"panels_per_facade_run": q(per, (25, 50, 75, 90, 99)), "gap_between_neighbours_m": q(gaps),
            "neighbours_same_top": frac(same_top), "neighbours_same_bottom": frac(same_bottom)}


def family(name):
    n = re.sub(r"\.model$", "", name)
    return re.sub(r"(_[a-z]?\d+[a-z]?)+$", "", n)


def box_content_class(names):
    fam = [family(n) for n in names]
    s = " ".join(fam)
    if not fam:
        return "empty"
    if re.search(r"water_?tower|watertank", s):
        return "water_tower"
    if re.search(r"hvac|vent|ac_unit|fan|chiller|cooling", s):
        return "hvac"
    if re.search(r"stair|bulkhead|elevator|penthouse|roof_access|door", s):
        return "roof_access"
    if re.search(r"billboard|sign", s):
        return "sign"
    if re.search(r"_mts_|_mtg_|building|facade|window|wall|storefront|column|trim|roof", s):
        return "building_kit"
    return "other"


def main():
    district = sys.argv[1]
    sv = np.load(ATTACH / "swing_volumes.npz")
    tiles = json.loads((ATTACH / "tiles.json").read_text())
    tnames = list(sv["tile_names"])
    M, H, kind = sv["transform"].astype(np.float64), sv["half_extents"].astype(np.float64), sv["kind"]
    res = {}

    P = dict(np.load(OUT / f"{district}_panel.npz"))
    i = P["index"]
    hx, hy, hz = H[i].T
    cy = M[i, 3, 1]
    wall_ok = np.isfinite(P["wall_s"]) & (P["wall_hit_frac"] >= 0.6) & (P["wall_facing_frac"] >= 0.6)
    top, bot = cy + hy, cy - hy
    res["panel"] = {
        "count": int(len(i)), "wall_found_frac": frac(wall_ok),
        "thickness_m": q(2 * hz), "thickness_eq_0.4_frac": frac(np.abs(2 * hz - 0.4) < 0.01),
        "width_m": q(2 * hx), "height_m": q(2 * hy),
        # > 0: the outer (+Z) face stands proud of the wall; < 0: it is sunk behind the wall surface
        "outer_face_proud_of_wall_m": q((hz - P["wall_s"])[wall_ok]),
        "wall_flatness_p90_p10_m": q(P["wall_s_spread"][wall_ok]),
        "bottom_minus_street_m": q((bot - P["street_y"])[wall_ok]),
        "bottom_minus_facade_bottom_m": q((bot - P["facade_bottom"])[wall_ok]),
        "facade_bottom_minus_street_m": q((P["facade_bottom"] - P["street_y"])[wall_ok]),
        "facade_top_minus_top_m": q((P["facade_top"] - top)[wall_ok]),
        "roof_minus_top_m": q((P["roof_y"] - top)[wall_ok]),
        "vertical_cover_of_facade": q(((top - np.maximum(bot, P["facade_bottom"])) /
                                        (P["facade_top"] - P["facade_bottom"]))[wall_ok]),
        "reaches_street_frac(bottom<=street+1)": frac((bot - P["street_y"])[wall_ok] <= 1.0),
        "facade_end_minus_panel_end_m": q(np.r_[(P["facade_u_hi"] - hx)[wall_ok], (-hx - P["facade_u_lo"])[wall_ok]]),
        "facade_width_m": q((P["facade_u_hi"] - P["facade_u_lo"])[wall_ok]),
        "width_cover_of_facade": q((2 * hx / (P["facade_u_hi"] - P["facade_u_lo"]))[wall_ok]),
        "bottom_abs_y": q(bot), "street_y": q(P["street_y"]),
    }
    res["panel"].update(panel_segmentation(M, H, i))

    B = dict(np.load(OUT / f"{district}_box.npz"))
    cont = json.loads((OUT / f"{district}_box_contents.json").read_text())
    i = B["index"]
    big = (2 * H[i]).max(1) > POINT_MAX
    bi = i[big]
    top = M[bi, 3, 1] + H[bi, 1]
    base = M[bi, 3, 1] - H[bi, 1]
    so = B["side_offset"][big]
    cls = collections.Counter(box_content_class(c) for c, b in zip(cont, big) if b)
    res["box"] = {
        "count": int(len(i)), "point_like(<=2.5m)": int((~big).sum()), "building_boxes": int(big.sum()),
        "size_x_m": q(2 * H[bi, 0]), "size_y_m": q(2 * H[bi, 1]), "size_z_m": q(2 * H[bi, 2]),
        "footprint_m2": q(4 * H[bi, 0] * H[bi, 2]),
        "geom_top_minus_top_m": q(B["geom_top"][big] - top),
        "base_minus_outside_support_m": q(base - B["outside_base_y"][big]),
        "base_minus_street_m": q(base - B["street"][big]),
        # side offset: wall surface position minus the face position along the outward axis (0 = flush,
        # > 0 = wall outside the box face = box inset)
        "side_wall_minus_face_m": q(so[np.isfinite(so)]),
        "side_faces_with_wall_within_1m_frac": frac(np.abs(so[np.isfinite(so)]) < 1.0),
        "contents_class": dict(cls.most_common()),
        "top_content_families": collections.Counter(f for c, b in zip(cont, big) if b for f in {family(n) for n in c}).most_common(25),
    }
    # stacked boxes: boxes whose footprint centre lies inside another box's footprint and share the face plane
    bc = M[bi, 3, :3]
    stacked = 0
    for a in range(len(bi)):
        loc = (bc - bc[a]) @ M[bi[a], :3, :3].T
        on_top = (np.abs(loc[:, 0]) <= H[bi[a], 0]) & (np.abs(loc[:, 2]) <= H[bi[a], 2]) & \
                 (np.abs((M[bi, 3, 1] - H[bi, 1]) - top[a]) < 0.6)
        stacked += bool(on_top.any())
    res["box"]["boxes_with_another_box_stacked_on_top"] = int(stacked)

    if (OUT / f"{district}_slab.npz").exists():
        S = dict(np.load(OUT / f"{district}_slab.npz"))
        i = S["index"]
        res["slab"] = {"count": int(len(i)), "size_x_m": q(2 * H[i, 0]), "size_y_m": q(2 * H[i, 1]), "size_z_m": q(2 * H[i, 2]),
                       "bottom_minus_underside_m": q(M[i, 3, 1] - H[i, 1] - S["underside_y"]),
                       "top_minus_deck_top_m": q(M[i, 3, 1] + H[i, 1] - S["deck_top_y"]),
                       "clearance_above_ground_m": q(M[i, 3, 1] - H[i, 1] - S["ground_y"])}

    pts = json.loads((OUT / f"points_{district}.json").read_text())
    rows, famc = pts["points"], pts["family_instances"]
    res["points"] = {}
    for f in sorted({r["flags"] for r in rows}):
        rs = [r for r in rows if r["flags"] == f]
        fams = collections.Counter(r["family"] for r in rs if "family" in r)
        res["points"][str(f)] = {
            "count": len(rs), "size_m": q([r["size"] for r in rs]),
            "families": [{"family": k, "points": n, "instances_with_points": len({r["instance"] for r in rs if r.get("family") == k}),
                          "instances_total": famc.get(k, 0),
                          "top_gap_m": q([r["top_gap"] for r in rs if r.get("family") == k], (50,))["p50"],
                          "h_off_m": q([r["h_off"] for r in rs if r.get("family") == k], (50,))["p50"]}
                         for k, n in fams.most_common(12)]}

    tj = json.loads((OUT / f"{district}_tiles.json").read_text())
    names = sorted(tj)
    arr = lambda k: np.array([tj[t].get(k) if tj[t].get(k) is not None else np.nan for t in names], np.float64)
    vols, fp, fa, mh = arr("volumes"), arr("footprint_m2"), arr("facade_area_m2"), arr("mean_height")
    res["tiles"] = {
        "count": len(names), "volumes_per_tile": q(vols), "panels_per_tile": q(arr("n_panel")), "boxes_per_tile": q(arr("n_box")),
        "footprint_frac": q(fp / 128 ** 2), "mean_building_height_m": q(mh), "facade_area_m2": q(fa),
        "volumes_per_1000m2_facade": q(vols / fa * 1000),
        "corr_volumes_vs_facade_area": round(float(np.corrcoef(vols, fa)[0, 1]), 2),
        "corr_volumes_vs_footprint": round(float(np.corrcoef(vols, fp)[0, 1]), 2),
        "facade_cov_ground_level": q(arr("facade_cov_ground_level")), "facade_cov_setback": q(arr("facade_cov_setback")),
        "overhang_m2": q(arr("overhang_m2")), "overhang_cov_any": q(arr("overhang_cov_any")),
        "overhang_cov_bottom_face": q(arr("overhang_cov_bottom_face")),
    }
    band = collections.defaultdict(lambda: [0, 0.0])
    for t in names:
        for k, (n, c) in (tj[t].get("facade_cov_by_height") or {}).items():
            if c is not None:
                band[k][0] += n
                band[k][1] += n * c
    res["tiles"]["facade_cov_by_height_band"] = {k: round(v[1] / v[0], 3) for k, v in band.items() if v[0]}

    # gather load: volumes whose bounding sphere intersects the 65 m query sphere, at hero positions on a 16 m grid
    # at 30 m above street, over the district
    sel = np.isin(sv["tile_index"], [tnames.index(t) for t in names])
    C, R = sv["center"][sel].astype(np.float64), sv["radius"][sel].astype(np.float64)
    lo, hi = C.min(0), C.max(0)
    gx, gz = np.meshgrid(np.arange(lo[0], hi[0], 16.0), np.arange(lo[2], hi[2], 16.0))
    street = np.nanmedian(arr("street_y"))
    counts, ccounts = [], []
    allC, allR = sv["center"].astype(np.float64), sv["radius"].astype(np.float64)
    for x, z in zip(gx.ravel(), gz.ravel()):
        p = np.array([x, street + 30.0, z])
        near = np.abs(allC[:, 0] - x) < 300
        near &= np.abs(allC[:, 2] - z) < 300
        dd = np.linalg.norm(allC[near] - p, axis=1)
        counts.append(int((dd < GATHER_R + allR[near]).sum()))
        ccounts.append(int((dd < GATHER_R).sum()))
    counts, ccounts = np.array(counts), np.array(ccounts)
    res["gather"] = {"radius_m": GATHER_R, "positions": int(len(counts)),
                     "sphere_overlap_count": q(counts, (5, 50, 95, 99, 100)), "sphere_overlap_frac_over_128": frac(counts > 128),
                     "centre_inside_count": q(ccounts, (5, 50, 95, 99, 100)), "centre_inside_frac_over_128": frac(ccounts > 128)}
    (OUT / f"{district}_summary.json").write_text(json.dumps(res, indent=1))
    print(json.dumps(res, indent=1))


if __name__ == "__main__":
    main()
