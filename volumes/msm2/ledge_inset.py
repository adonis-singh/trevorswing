"""Where MSM2's roof-edge perches (PerchType 3, InteractType 1) sit relative to the edge they mark.

For each such path in the given tiles, at its arc midpoint with the horizontal normal pointing to the side with the
larger drop: downward rays from 0.5 m above the path at s = -2 .. +2 m along the normal (0.05 m steps). The edge is
the first s where the surface below lies more than 1 m under the path. Reports inset = -edge_s (> 0: the path lies
inside the edge, on the roof) and dy = path y - roof surface at s = edge_s - 0.3.

Usage: cd volumes/msm2 && ../.venv/bin/python ledge_inset.py tile ...
"""
import json
import sys

import numpy as np

from measure_conventions import OUT, UP, Geo, build_scene, cast
from measure_ledgepaths import LP, mid_frame


def main():
    z = dict(np.load(LP))
    tnames = list(z["tile_names"])
    P, st, npts = z["points"].astype(np.float64), z["start"], z["npts"]
    geo = Geo()
    S = np.arange(-2.0, 2.0001, 0.05)
    inset, dy = [], []
    for tile in sys.argv[1:]:
        sc = build_scene(geo, tile)[0]
        idx = np.nonzero((z["tile"] == tnames.index(tile)) & (z["perch"] == 3) & (z["interact"] == 1) & (npts > 1))[0]
        for i in idx:
            m, _, n = mid_frame(P[st[i]:st[i] + npts[i]], z["looping"][i])
            org = m + np.array([0, 0.5, 0]) + S[:, None] * n
            t, _ = cast(sc, org, -UP, 200)
            h = org[:, 1] - t
            if np.nanmean(h[S > 1]) > np.nanmean(h[S < -1]):
                n = -n
                h = h[::-1]
            below = ~(h > m[1] - 1.0)
            k = np.argmax(below)
            if not below.any() or k == 0 or not np.isfinite(h[max(k - 6, 0)]):
                continue
            inset.append(-S[k])
            dy.append(m[1] - h[max(k - 6, 0)])
        print(tile, len(idx), flush=True)
    inset, dy = np.array(inset), np.array(dy)
    res = {"paths": len(inset), "inset_m_p10_25_50_75_90": np.percentile(inset, [10, 25, 50, 75, 90]).round(3).tolist(),
           "dy_m_p10_25_50_75_90": np.percentile(dy, [10, 25, 50, 75, 90]).round(3).tolist()}
    (OUT / "midtown_ledge_inset.json").write_text(json.dumps(res, indent=1))
    print(json.dumps(res))


if __name__ == "__main__":
    main()
