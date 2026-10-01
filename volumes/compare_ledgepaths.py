"""Statistics table MSM2 Midtown baked LedgePaths vs generated LS ledge paths, same metrics on both sides.

MSM2: data/gta/msm2_conventions/midtown_ledgepaths{.npz,_tiles.json} (msm2/measure_ledgepaths.py). LS: the paths of
data/gta/ledgepaths/gta_ledgepaths.npz measured with the same per-path probes (support, drop on both sides at 1 m,
sky, height above the tile street) on the GTA collision with props from 0.3 m tall (data/gta/collision_props) in MSM2
axes, and the same per-tile roof-edge coverage on
the GTA 1 m heightmap (edge cell: a 4-neighbour >= 6 m lower and >= 6 m above the tile street; covered when a path
point lies within 1.5 m in XZ and 2 m in height). GTA tiles are the compare_stats.py 128 m grid; "urban" tiles have
more than 20% of their area over 6 m above the street. Kinds compared: MSM2 PerchType 3 roof edges / beams vs LS
roof_edge, MSM2 PerchType 4 point perches vs LS pole_perch + roof_perch (point_perch), MSM2 PerchType 1 street-light perches vs LS light_perch,
MSM2 PerchType 0 / InteractType 2 parkour ledges vs LS prop_ledge, MSM2 PerchType 2 railings vs LS railing.

Writes volumes/compare_ledgepaths.md and data/gta/ledgepaths/compare_ledgepaths.json.
Usage: python volumes/compare_ledgepaths.py
"""
import json
import sys
from pathlib import Path

import numpy as np
from scipy.spatial import cKDTree

import gta_collision as gc
import runtime
import tiers as tr

sys.path.insert(0, str(Path(__file__).resolve().parent / "msm2"))
from measure_conventions import OUT as CONV  # noqa: E402
from measure_ledgepaths import LP, category, mid_frame, _densify  # noqa: E402

TILE = 128.0
URBAN = 0.2
EDGE_DROP = 6.0
LS = gc.REPO / "data" / "gta" / "ledgepaths"
PAIRS = (("beam3", "roof_edge"), ("perch4", "point_perch"), ("perch1", "light_perch"), ("ledge", "prop_ledge"),
         ("beam2", "railing"))


def q(a, ps=(10, 25, 50, 75, 90)):
    a = np.asarray(a, np.float64)
    a = a[np.isfinite(a)]
    return {f"p{p}": round(float(np.percentile(a, p)), 2) for p in ps} | {"n": int(len(a))} if len(a) else {"n": 0}


def path_block(length, npts, loop, support, da, db, sky, ystreet):
    return {"paths": int(len(length)), "length_m": q(length), "npts": q(npts), "looping_frac": round(float(np.mean(loop)), 3),
            "support_m": q(support), "drop_large_side_m": q(da), "drop_small_side_m": q(db),
            "open_sky_frac": round(float(np.mean(~np.isfinite(sky))), 3), "height_above_street_m": q(ystreet),
            "drop_ge_6m_frac": round(float(np.mean(np.nan_to_num(da, posinf=1e9) >= 6)), 3)}


def msm2_side():
    z = dict(np.load(LP))
    m = dict(np.load(CONV / "midtown_ledgepaths.npz"))
    tj = json.loads((CONV / "midtown_ledgepaths_tiles.json").read_text())
    idx = m["index"]
    cat = np.array([category(z["perch"][i], z["interact"][i], z["has_custom"][i]) for i in idx])
    res = {"tiles": len(tj), "paths": int(len(idx))}
    for k, _ in PAIRS:
        s = cat == k
        res[k] = path_block(z["length"][idx][s], z["npts"][idx][s], z["looping"][idx][s], m["support"][s], m["drop_a"][s],
                            m["drop_b"][s], m["sky"][s], m["y_street"][s])
        res[k]["per_tile"] = q([t["paths"][k] for t in tj.values()])
        res[k]["per_100_edge_cells"] = q([100 * t["paths"][k] / t["edge_cells"] for t in tj.values() if t["edge_cells"]])
        res[k]["length_per_tile_m"] = q([t["length"][k] for t in tj.values()])
        res[k]["edge_cover"] = q([t["edge_cover"][k] for t in tj.values()])
    res["edge_cells_per_tile"] = q([t["edge_cells"] for t in tj.values()])
    res["edge_cover_any_kind"] = q([t["edge_cover_any"] for t in tj.values()])
    res["kinds_per_tile"] = {c: q([t["paths"][c] for t in tj.values()], (50,))["p50"] for c in next(iter(tj.values()))["paths"]}
    return res


def gta_side():
    g = np.load(LS / "gta_ledgepaths.npz")
    names = [str(x) for x in g["label_names"]]
    lab = np.array([names[i] for i in g["label"]])
    lab = np.where(np.isin(lab, ["pole_perch", "roof_perch"]), "point_perch", lab)
    P = g["points_msm2"].astype(np.float64)
    st, npts, loop = g["start"], g["npts"], g["looping"]
    col = gc.load(LS.parent / "collision_props")
    V, T, _ = col.subset(col.default_mask())
    R3 = runtime.GTA_TO_MSM2[:, :3].astype(np.float64)
    sc = tr.scene_of(V.astype(np.float64) @ R3.T, T)
    hm = dict(np.load(gc.COLLISION_DIR / "heightmap_1m.npz"))
    UP = np.array([0.0, 1.0, 0.0])
    M, N = [], []
    for i in range(len(npts)):
        mm, _, n = mid_frame(P[st[i]:st[i] + npts[i]], loop[i])
        M.append(mm)
        N.append(n)
    M, N = np.array(M), np.array(N)
    up3 = np.array([0, 0.3, 0])
    sup, _ = tr.cast(sc, M + up3, -UP)
    da, _ = tr.cast(sc, M + N + up3, -UP)
    db, _ = tr.cast(sc, M - N + up3, -UP)
    sky, _ = tr.cast(sc, M + np.array([0, 0.2, 0]), UP)
    da, db = np.maximum(da, db) - 0.3, np.minimum(da, db) - 0.3
    x0, x1, y0, y1 = col.index["region_xy"]
    tiles = []
    gx = M[:, 0]
    gy = -M[:, 2]
    for tx in np.arange(x0, x1 - TILE + 1, TILE):
        for ty in np.arange(y0, y1 - TILE + 1, TILE):
            ix = (hm["x"] >= tx) & (hm["x"] < tx + TILE)
            iy = (hm["y"] >= ty) & (hm["y"] < ty + TILE)
            H = hm["z"][np.ix_(iy, ix)].astype(np.float64)
            if not np.isfinite(H).any():
                continue
            street = float(np.nanpercentile(H, 10))
            Hf = np.where(np.isfinite(H), H, street)
            if np.mean(Hf - street > 6.0) <= URBAN:
                continue
            low = np.full(H.shape, np.inf)
            for sh in ((1, 0), (-1, 0), (0, 1), (0, -1)):
                low = np.minimum(low, np.roll(Hf, sh, axis=(0, 1)))
            edge = (Hf - low >= EDGE_DROP) & (Hf - street >= EDGE_DROP)
            edge[0, :] = edge[-1, :] = edge[:, 0] = edge[:, -1] = False
            X, Y = np.meshgrid(hm["x"][ix], hm["y"][iy])
            E = np.stack([X[edge], Hf[edge], -Y[edge]], 1)          # MSM2 axes
            inside = (gx >= tx) & (gx < tx + TILE) & (gy >= ty) & (gy < ty + TILE)
            near = (gx >= tx - 10) & (gx < tx + TILE + 10) & (gy >= ty - 10) & (gy < ty + TILE + 10)
            row = {"street": street, "edge_cells": int(edge.sum()), "in": inside}
            for _, k in PAIRS:
                sel = np.nonzero(near & (lab == k))[0]
                if len(sel) and len(E):
                    pts = np.concatenate([_densify(P[st[i]:st[i] + npts[i]], loop[i]) for i in sel])
                    tr_ = cKDTree(pts[:, [0, 2]])
                    hit = np.array([bool(nb) and np.any(np.abs(pts[nb, 1] - e[1]) <= 2.0)
                                    for e, nb in zip(E, tr_.query_ball_point(E[:, [0, 2]], 1.5))])
                    row[f"cover_{k}"] = float(hit.mean())
                else:
                    row[f"cover_{k}"] = 0.0
                row[f"n_{k}"] = int((inside & (lab == k)).sum())
                row[f"len_{k}"] = float(g["length"][inside & (lab == k)].sum())
            tiles.append(row)
    ystreet = np.full(len(M), np.nan)
    for t in tiles:
        ystreet[t["in"]] = M[t["in"], 1] - t["street"]
    urban_in = np.zeros(len(M), bool)
    for t in tiles:
        urban_in |= t["in"]
    res = {"urban_tiles": len(tiles), "paths": int(urban_in.sum())}
    for _, k in PAIRS:
        s = (lab == k) & urban_in
        res[k] = path_block(g["length"][s], npts[s], loop[s], sup[s] - 0.3, da[s], db[s], sky[s], ystreet[s])
        res[k]["per_tile"] = q([t[f"n_{k}"] for t in tiles])
        res[k]["per_100_edge_cells"] = q([100 * t[f"n_{k}"] / t["edge_cells"] for t in tiles if t["edge_cells"]])
        res[k]["length_per_tile_m"] = q([t[f"len_{k}"] for t in tiles])
        res[k]["edge_cover"] = q([t[f"cover_{k}"] for t in tiles])
    res["edge_cells_per_tile"] = q([t["edge_cells"] for t in tiles])
    return res


def fmt(d, keys=("p25", "p50", "p75")):
    return " / ".join(str(d.get(k, "-")) for k in keys) if d.get("n") else "-"


def md(ms, gt):
    rows = [("tiles (MSM2 Midtown / LS urban)", ms["tiles"], gt["urban_tiles"]),
            ("roof-edge cells per tile p25 / p50 / p75", fmt(ms["edge_cells_per_tile"]), fmt(gt["edge_cells_per_tile"])),
            ("roof-edge cells covered by any MSM2 kind p25 / p50 / p75", fmt(ms["edge_cover_any_kind"]), "-")]
    for mk, gk in PAIRS:
        a, b = ms[mk], gt[gk]
        rows.append((f"**{mk} (MSM2) vs {gk} (LS)**", "", ""))
        for key, label in (("per_tile", "paths per tile"), ("per_100_edge_cells", "paths per 100 roof-edge cells"),
                           ("length_per_tile_m", "path length per tile (m)"),
                           ("edge_cover", "roof-edge cells covered"), ("length_m", "path length (m)"), ("npts", "points per path"),
                           ("support_m", "support below path (m)"), ("drop_large_side_m", "drop 1 m out, larger side (m)"),
                           ("drop_small_side_m", "drop 1 m out, smaller side (m)"), ("height_above_street_m", "height above tile street (m)")):
            rows.append((f"{label} p25 / p50 / p75", fmt(a[key]), fmt(b[key])))
        for key, label in (("looping_frac", "looping"), ("open_sky_frac", "open sky above"), ("drop_ge_6m_frac", "drop >= 6 m")):
            rows.append((label, a[key], b[key]))
    out = ["| metric | MSM2 Midtown (baked) | LS generated |", "|---|---|---|"]
    out += ["| " + " | ".join(str(x) for x in r) + " |" for r in rows]
    return "\n".join(out) + "\n"


def main():
    ms, gt = msm2_side(), gta_side()
    (LS / "compare_ledgepaths.json").write_text(json.dumps({"msm2_midtown": ms, "ls": gt}, indent=1))
    table = md(ms, gt)
    (Path(__file__).resolve().parent / "compare_ledgepaths.md").write_text(
        "# MSM2 Midtown vs LS ledge-path statistics\n\nGenerated by `volumes/compare_ledgepaths.py` (method in its docstring). "
        f"MSM2 kinds per tile p50: {ms['kinds_per_tile']}.\n\n" + table)
    print(table)


if __name__ == "__main__":
    main()
