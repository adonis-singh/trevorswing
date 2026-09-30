"""Summary numbers for volumes/MSM2_LEDGEPATHS.md: global LedgePaths statistics (all 1,797 tiles, ledgepaths.npz) and
the Midtown relation to geometry (measure_ledgepaths.py output).

Writes data/gta/msm2_conventions/ledgepaths_summary.json and prints it.
Usage: cd volumes/msm2 && ../.venv/bin/python analyze_ledgepaths.py
"""
import collections
import json
import re

import numpy as np

from measure_conventions import OUT
from measure_ledgepaths import CATS, LP, category


def q(a, ps=(10, 25, 50, 75, 90)):
    a = np.asarray(a, np.float64)
    a = a[np.isfinite(a)]
    return {f"p{p}": round(float(np.percentile(a, p)), 2) for p in ps} if len(a) else {}


def model_family(name):
    return re.sub(r"(_v?\d+[a-z]?)*(_\d+x\d*)?$", "", name.split(".")[0]) if name else "(none)"


def main():
    z = dict(np.load(LP))
    n = len(z["flags"])
    cat = np.array([category(a, b, c) for a, b, c in zip(z["perch"], z["interact"], z["has_custom"])])
    glob = {"paths": n, "points": int(len(z["points"])), "tiles": int(len(z["tile_names"])),
            "tiles_with_paths": int(len(np.unique(z["tile"]))), "total_length_km": round(float(z["length"].sum()) / 1000, 1),
            "curve_type": {int(k): int(v) for k, v in zip(*np.unique(z["ctype"], return_counts=True))},
            "looping_frac": round(float(z["looping"].mean()), 3), "custom_point_launch": int(z["has_custom"].sum()),
            "targeting_helper": int(z["has_helper"].sum()), "link_nonzero": int((z["link"] != 0).sum()),
            "material_nonzero": int((z["material"] != 0).sum()), "kinds": {}}
    for c in CATS:
        m = cat == c
        if not m.any():
            continue
        glob["kinds"][c] = {"paths": int(m.sum()), "share": round(float(m.mean()), 3),
                            "flags_top": [(hex(int(k)), int(v)) for k, v in collections.Counter(z["flags"][m].tolist()).most_common(3)],
                            "flags2_top": [(hex(int(k)), int(v)) for k, v in collections.Counter(z["flags2"][m].tolist()).most_common(2)],
                            "length_m": q(z["length"][m]), "npts": q(z["npts"][m], (50, 90, 99)),
                            "looping_frac": round(float(z["looping"][m].mean()), 3),
                            "linear_frac": round(float((z["ctype"][m] == 2).mean()), 3),
                            "link_frac": round(float((z["link"][m] != 0).mean()), 3)}
    mt = dict(np.load(OUT / "midtown_ledgepaths.npz"))
    tj = json.loads((OUT / "midtown_ledgepaths_tiles.json").read_text())
    idx = mt["index"]
    mc = cat[idx]
    mid = {"tiles": len(tj), "paths": int(len(idx)), "kinds": {}}
    for c in CATS:
        m = mc == c
        if not m.any():
            continue
        fam = collections.Counter(model_family(x) for x in mt["model"][m])
        mid["kinds"][c] = {"paths": int(m.sum()), "support_m": q(mt["support"][m]), "drop_large_m": q(np.nan_to_num(mt["drop_a"][m], posinf=np.nan)),
                           "drop_small_m": q(np.nan_to_num(mt["drop_b"][m], posinf=np.nan)),
                           "drop_large_ge_6m": round(float(np.mean(np.nan_to_num(mt["drop_a"][m], posinf=1e9) >= 6)), 3),
                           "open_sky": round(float(np.mean(~np.isfinite(mt["sky"][m]))), 3),
                           "height_above_street_m": q(mt["y_street"][m]),
                           "models_top": fam.most_common(8),
                           "per_tile": q([t["paths"][c] for t in tj.values()], (25, 50, 75)),
                           "length_per_tile_m": q([t["length"][c] for t in tj.values()], (25, 50, 75)),
                           "edge_cover": q([t["edge_cover"][c] for t in tj.values()], (25, 50, 75))}
    ec = np.array([t["edge_cells"] for t in tj.values()], np.float64)
    tot = np.array([sum(t["paths"].values()) for t in tj.values()], np.float64)
    b3 = np.array([t["length"]["beam3"] for t in tj.values()], np.float64)
    inst = np.array([t["instances"] for t in tj.values()], np.float64)
    mid["density"] = {"edge_cells_per_tile": q(ec, (25, 50, 75)), "paths_per_tile": q(tot, (25, 50, 75)),
                      "edge_cover_any": q([t["edge_cover_any"] for t in tj.values()], (25, 50, 75)),
                      "corr_beam3_length_vs_edge_cells": round(float(np.corrcoef(b3, ec)[0, 1]), 2),
                      "corr_paths_vs_instances": round(float(np.corrcoef(tot, inst)[0, 1]), 2),
                      "beam3_m_per_edge_cell": q(b3 / np.maximum(ec, 1), (25, 50, 75))}
    ins = json.loads((OUT / "midtown_ledge_inset.json").read_text())
    res = {"global": glob, "midtown": mid, "roof_edge_placement": ins}
    (OUT / "ledgepaths_summary.json").write_text(json.dumps(res, indent=1))
    print(json.dumps(res, indent=1))


if __name__ == "__main__":
    main()
