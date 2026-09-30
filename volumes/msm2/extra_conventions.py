"""Second pass over the Midtown measurements (measure_conventions.py, point_volumes.py outputs) for the rules the v1
generator needs and analyze_conventions.py does not report: panel height threshold and width cap, how setback
panels are extended, what stands on the street as a box, which trees and lights get point volumes and how far
apart the marked trees are.

Writes data/gta/msm2_conventions/<district>_extra.json and prints it.
Usage: python volumes/msm2/extra_conventions.py <district>
"""
import collections
import json
import sys

import numpy as np

import msm2geo as g
from analyze_conventions import frac, q
from measure_conventions import ATTACH, OUT

POINT_MAX = 2.5


def coplanar_panel(Mb, hb, Mp, hp, face_axis, sgn):
    """Is there a panel whose outer face lies within 1 m of this box side face, same outward normal (< 10 deg),
    overlapping it along the face and in height?"""
    n = sgn * Mb[face_axis, :3]
    c_face = Mb[3, :3] + n * hb[face_axis]
    Z = Mp[:, 2, :3]
    ok = Z @ n > 0.985
    outer = Mp[:, 3, :3] + Z * hp[:, 2:3]
    ok &= np.abs((outer - c_face) @ n) < 1.0
    t_axis = 2 if face_axis == 0 else 0
    t = Mb[t_axis, :3]
    du = np.abs((Mp[:, 3, :3] - c_face) @ t)
    ok &= du < hp[:, 0] + hb[t_axis]
    ok &= np.abs(Mp[:, 3, 1] - Mb[3, 1]) < hp[:, 1] + hb[1]
    return bool(ok.any())


def main():
    district = sys.argv[1]
    sv = np.load(ATTACH / "swing_volumes.npz")
    tj = json.loads((OUT / f"{district}_tiles.json").read_text())
    tnames = list(sv["tile_names"])
    names = sorted(tj)
    M, H, kind = sv["transform"].astype(np.float64), sv["half_extents"].astype(np.float64), sv["kind"].astype(int)
    tile_of = sv["tile_index"]
    street_of_tile = {tnames.index(t): tj[t]["street_y"] for t in names}
    res = {}

    # panels ----------------------------------------------------------------------------------------------------
    P = dict(np.load(OUT / f"{district}_panel.npz"))
    pi = P["index"]
    st = np.array([street_of_tile[t] for t in tile_of[pi]])
    top = M[pi, 3, 1] + H[pi, 1]
    bot = M[pi, 3, 1] - H[pi, 1]
    w = 2 * H[pi, 0]
    wall_ok = np.isfinite(P["wall_s"]) & (P["wall_hit_frac"] >= 0.6) & (P["wall_facing_frac"] >= 0.6)
    setback = wall_ok & (P["facade_bottom"] - P["street_y"] > 8)
    at_street = wall_ok & (P["facade_bottom"] - P["street_y"] <= 2)
    fw = P["facade_u_hi"] - P["facade_u_lo"]
    res["panel"] = {
        "top_above_street_m": q(top - st, (1, 5, 10, 25, 50)),
        "width_max_m": round(float(w.max()), 2), "width_ge_42.9_frac": frac(w >= 42.9),
        "width_m_on_facades_wider_than_43m": q(w[wall_ok & (fw > 45)]),
        "setback_walls(facade bottom > street+8)": int(setback.sum()),
        "setback_bottom_minus_street_m": q((bot - P["street_y"])[setback]),
        "setback_bottom_at_street_frac(<=street+1)": frac((bot - P["street_y"])[setback] <= 1.0),
        "setback_bottom_on_lower_roof_frac(within 1.5 m of facade bottom)": frac(np.abs(bot - P["facade_bottom"])[setback] <= 1.5),
        "street_walls_bottom_minus_street_m": q((bot - P["street_y"])[at_street]),
        "outer_face_proud_of_wall_m(flat walls, spread < 0.5)": q((H[pi, 2] - P["wall_s"])[wall_ok & (P["wall_s_spread"] < 0.5)]),
        "flags_3_count": int((kind[pi] == 3).sum()),
        "flags_3_size_m": {"x": q(w[kind[pi] == 3]), "y": q(2 * H[pi, 1][kind[pi] == 3]), "z": q(2 * H[pi, 2][kind[pi] == 3])},
    }

    # boxes: on the street vs elevated, and whether their side faces duplicate a panel -------------------------
    B = dict(np.load(OUT / f"{district}_box.npz"))
    bi = B["index"]
    big = (2 * H[bi]).max(1) > POINT_MAX
    base = M[bi, 3, 1] - H[bi, 1]
    street_b = base - B["street"] < 1.5
    rows = {}
    panel_sel = np.nonzero((kind & 2) > 0)[0]
    for label, m in (("street_standing", big & street_b), ("elevated", big & ~street_b)):
        idx = bi[m]
        hgt = 2 * H[idx, 1]
        dup = []
        for i in idx:
            near = panel_sel[np.linalg.norm(M[panel_sel, 3][:, [0, 2]] - M[i, 3, [0, 2]], axis=1) < 150]
            sides = [coplanar_panel(M[i], H[i], M[near], H[near], a, s) for a in (0, 2) for s in (-1, 1)]
            dup.append(sum(sides))
        dup = np.array(dup)
        rows[label] = {"count": int(len(idx)), "height_m": q(hgt), "footprint_long_side_m": q(2 * H[idx][:, [0, 2]].max(1)),
                       "footprint_short_side_m": q(2 * H[idx][:, [0, 2]].min(1)),
                       "side_faces_with_coplanar_panel": dict(collections.Counter(int(x) for x in dup)),
                       "base_minus_outside_support_m": q((base - B["outside_base_y"])[m])}
    tall_st = big & street_b & (2 * H[bi, 1] > 15)
    rows["street_standing_taller_than_15m"] = {"count": int(tall_st.sum()),
                                               "footprint_long_side_m": q(2 * H[bi[tall_st]][:, [0, 2]].max(1)),
                                               "height_m": q(2 * H[bi[tall_st], 1]),
                                               "top_minus_geom_top_m": q((M[bi, 3, 1] + H[bi, 1] - B["geom_top"])[tall_st])}
    res["box"] = rows

    # trees and lights --------------------------------------------------------------------------------------------
    pts = json.loads((OUT / f"points_{district}.json").read_text())
    rowsP = [r for r in pts["points"] if "family" in r]
    fams = collections.defaultdict(list)
    for r in rowsP:
        fams[r["family"]].append(r)
    # instance positions of every tree / light family in the district (AABB centres)
    inst = collections.defaultdict(list)
    for t in names:
        nm, bx = g.tile_instance_boxes(t)
        for k, (n, b) in enumerate(zip(nm, bx)):
            f = n.split("\\")[-1]
            f = __import__("point_volumes").family(f)
            if f.startswith("cg_tree_stock") or "light" in f or "signal" in f or "antenna" in f or "flag" in f:
                inst[f].append((f"{t}#{k}", (b[:3] + b[3:]) / 2, b[4] - b[1], max(b[3] - b[0], b[5] - b[2])))
    trees = {}
    for f in sorted(inst):
        if not f.startswith("cg_tree_stock"):
            continue
        items = inst[f]
        marked_keys = {r["instance"] for r in fams.get(f, [])}
        pos = np.array([c[[0, 2]] for _, c, _, _ in items])
        mk = np.array([k in marked_keys for k, _, _, _ in items])
        per = collections.Counter(r["instance"] for r in fams.get(f, []))
        flags = collections.Counter(r["flags"] for r in fams.get(f, []))
        e = {"instances": len(items), "marked": int(mk.sum()), "height_m": round(float(np.median([h for _, _, h, _ in items])), 1),
             "width_m": round(float(np.median([w for _, _, _, w in items])), 1),
             "points_per_marked": dict(collections.Counter(per.values())), "flags": dict(flags)}
        if mk.sum() >= 2:
            d = np.linalg.norm(pos[mk][:, None] - pos[mk][None], axis=2)
            np.fill_diagonal(d, np.inf)
            e["nn_marked_to_marked_m"] = q(d.min(1), (10, 50, 90))
        if len(items) >= 2:
            d = np.linalg.norm(pos[:, None] - pos[None], axis=2)
            np.fill_diagonal(d, np.inf)
            e["nn_any_to_any_m"] = q(d.min(1), (10, 50, 90))
        if mk.any():
            rs = fams[f]
            e["top_gap_m"] = q([r["top_gap"] for r in rs], (10, 50, 90))
            e["h_off_over_half_width"] = q([r["h_off"] / (r["inst_width"] / 2) for r in rs], (10, 50, 90))
            e["size_m"] = q([r["size"] for r in rs], (10, 50, 90))
            # vertical spread of the cubes of one tree
            by = collections.defaultdict(list)
            for r in rs:
                by[r["instance"]].append(r["y"])
            e["cube_y_spread_within_tree_m"] = q([max(v) - min(v) for v in by.values() if len(v) > 1], (10, 50, 90))
        trees[f] = e
    res["trees"] = trees
    # all tree instances >= 15 m tall pooled: marked fraction by height band
    allt = [(k, h, f) for f in inst if f.startswith("cg_tree_stock") for k, _, h, _ in inst[f]]
    mkeys = {r["instance"] for r in rowsP if r["family"].startswith("cg_tree_stock")}
    bands = {}
    for lo, hi in ((0, 8), (8, 12), (12, 16), (16, 20), (20, 60)):
        s = [k in mkeys for k, h, _ in allt if lo <= h < hi]
        bands[f"{lo}-{hi}"] = [len(s), round(float(np.mean(s)), 3) if s else None]
    res["tree_marked_frac_by_height"] = bands
    lights = {}
    for f in sorted(inst):
        if f.startswith("cg_tree_stock") or len(inst[f]) < 10:
            continue
        rs = fams.get(f, [])
        mk = {r["instance"] for r in rs}
        lights[f] = {"instances": len(inst[f]), "marked": len(mk), "height_m": round(float(np.median([h for _, _, h, _ in inst[f]])), 1),
                     "flags": dict(collections.Counter(r["flags"] for r in rs)),
                     "top_gap_m": q([r["top_gap"] for r in rs], (50,)).get("p50"), "size_m": q([r["size"] for r in rs], (50,)).get("p50")}
    res["lights_poles_antennas_flags"] = lights
    (OUT / f"{district}_extra.json").write_text(json.dumps(res, indent=1))
    print(json.dumps(res, indent=1))


if __name__ == "__main__":
    main()
