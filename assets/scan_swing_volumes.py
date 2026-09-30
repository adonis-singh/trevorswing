"""Scan every open-world tile ground.zone for baked SwingVolumes; write data/msm2/attach/.

Outputs:
  swing_volumes.npz   all records (SWING_VOLUME_DTYPE fields) + tile index per record
  tiles.json          per tile: district, volume count, bbox
  stats.json          aggregate statistics
Usage: python assets/scan_swing_volumes.py
"""
import collections
import json
import os
import re
import sys
import time

import numpy as np

sys.path.insert(0, os.path.dirname(__file__))
from msm2lib.core import crc64_path, dag, toc
from msm2lib.zone import SWING_VOLUME_DTYPE, swing_volumes, zone_dat1

OUT = os.path.join(os.path.dirname(__file__), "..", "data", "msm2", "attach")
TILE_RX = re.compile(r"^levels\\i20_city\\openarea\\open_world\\(tile_[a-z]+\d+)\\\1_ground\.zone$")
DISTRICT_RX = re.compile(r"i30_open_world_impostors_([a-z_]+?)_([a-z]+\d+)_ground\.zone")


def districts(names):
    m = {}
    for n in names:
        r = DISTRICT_RX.search(n)
        if r:
            m["tile_" + r.group(2)] = r.group(1)
    return m


def main():
    d, t = dag(), toc()
    dist = districts(d.names)
    tiles = sorted((TILE_RX.match(n).group(1), n) for n in d.names if TILE_RX.match(n))
    os.makedirs(OUT, exist_ok=True)
    recs, tile_idx, info = [], [], {}
    t0 = time.time()
    for ti, (tile, name) in enumerate(tiles):
        sv = swing_volumes(zone_dat1(t.extract(t.find(crc64_path(name))[0])))
        n = 0 if sv is None else len(sv)
        entry = {"zone": name, "district": dist.get(tile, "?"), "count": n, "has_swing_volumes_asset": sv is not None}
        if n:
            c = sv["center"]
            entry["bbox_min"] = c.min(0).tolist()
            entry["bbox_max"] = c.max(0).tolist()
            recs.append(sv)
            tile_idx.append(np.full(n, ti, np.int32))
        info[tile] = entry
        if ti % 200 == 0:
            print(f"{ti}/{len(tiles)} {tile} {n} ({time.time() - t0:.0f}s)", flush=True)
    allv = np.concatenate(recs)
    tidx = np.concatenate(tile_idx)
    np.savez(os.path.join(OUT, "swing_volumes.npz"), tile_index=tidx, tile_names=np.array([x[0] for x in tiles]),
             **{f: allv[f] for f in SWING_VOLUME_DTYPE.names})
    with open(os.path.join(OUT, "tiles.json"), "w") as f:
        json.dump(info, f, indent=1)

    he = allv["half_extents"].astype(np.float64)
    size = 2 * he
    rot = allv["transform"][:, :3, :3]
    kinds = collections.Counter(allv["kind"].tolist())
    by_district = collections.Counter()
    for tile, e in info.items():
        by_district[e["district"]] += e["count"]
    bottom = allv["center"][:, 1] - he[:, 1]
    stats = {
        "tiles_scanned": len(tiles),
        "tiles_with_volumes": sum(1 for e in info.values() if e["count"]),
        "total_volumes": int(len(allv)),
        "per_district": dict(by_district.most_common()),
        "kind_counts": {str(k): v for k, v in kinds.items()},
        "u0_values": sorted(set(allv["u0"].tolist())),
        "u1_nonzero": int((allv["u1"] != 0).any(1).sum()),
        "rotation_axis_y_up": int((np.abs(rot[:, 1, 1] - 1) < 1e-4).sum()),
        "size_percentiles_xyz": {p: np.percentile(size, p, axis=0).round(3).tolist() for p in (1, 10, 50, 90, 99)},
        "thin_z_le_0.5m": int((size[:, 2] <= 0.5).sum()),
        "bottom_y_percentiles": {p: float(np.percentile(bottom, p).round(3)) for p in (1, 10, 50, 90, 99)},
        "top_y_percentiles": {p: float(np.percentile(allv["center"][:, 1] + he[:, 1], p).round(3)) for p in (1, 10, 50, 90, 99)},
        "per_kind_size_median": {str(k): np.median(size[allv["kind"] == k], 0).round(3).tolist() for k in kinds},
    }
    with open(os.path.join(OUT, "stats.json"), "w") as f:
        json.dump(stats, f, indent=1)
    print(json.dumps(stats, indent=1))


if __name__ == "__main__":
    main()
