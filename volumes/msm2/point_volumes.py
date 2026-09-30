"""What MSM2's small (point-like) swing volumes sit on.

Every volume whose largest full extent is <= 2.5 m is matched to the smallest model instance whose world AABB
contains its centre (0.5 m pad); built model AABBs only, no mesh decode. Reports the instance name, the volume
centre relative to the instance top, and the horizontal offset from the instance axis.

Output: data/gta/msm2_conventions/points_<label>.json
Usage: python volumes/msm2/point_volumes.py <label> <district or tile> [...]
"""
import collections
import json
import re
import sys
from functools import lru_cache

import numpy as np

import msm2geo as g
from measure_conventions import ATTACH, OUT, tile_cr, tile_name

MAX_EXTENT = 2.5
PAD = 0.5


@lru_cache(maxsize=64)
def boxes(tile):
    z = g.tile_zone(tile)
    if z is None:
        return [], np.zeros((0, 6))
    return g.tile_instance_boxes(tile)


def family(name):
    n = re.sub(r"\.model$", "", name)
    n = re.sub(r"(_[a-z]?\d+[a-z]?)+$", "", n)
    return n


def main():
    label, sel = sys.argv[1], sys.argv[2:]
    tiles = json.loads((ATTACH / "tiles.json").read_text())
    sv = np.load(ATTACH / "swing_volumes.npz")
    tnames = list(sv["tile_names"])
    sel_tiles = [t for t in sel if t.startswith("tile_")] + sorted(k for k, v in tiles.items() if v["district"] in sel and v["count"])
    rows, fam_count = [], collections.Counter()
    for ti, tile in enumerate(sel_tiles):
        fam_count.update(family(n) for n in boxes(tile)[0])
        idx = np.nonzero(sv["tile_index"] == tnames.index(tile))[0]
        idx = idx[(2 * sv["half_extents"][idx]).max(1) <= MAX_EXTENT]
        if not len(idx):
            continue
        c, r = tile_cr(tile)
        nb = [boxes(tile_name(c + dc, r + dr)) for dc in (-1, 0, 1) for dr in (-1, 0, 1)]
        names = sum((n for n, _ in nb), [])
        keys = [f"{tile_name(c + dc, r + dr)}#{k}" for dc in (-1, 0, 1) for dr in (-1, 0, 1)
                for k in range(len(boxes(tile_name(c + dc, r + dr))[0]))]
        B = np.concatenate([b for _, b in nb])
        vol = np.prod(B[:, 3:] - B[:, :3], axis=1)
        for i in idx:
            C = sv["transform"][i][3, :3].astype(np.float64)
            inside = np.all((C >= B[:, :3] - PAD) & (C <= B[:, 3:] + PAD), axis=1)
            j = int(np.argmin(np.where(inside, vol, np.inf))) if inside.any() else -1
            row = {"index": int(i), "tile": tile, "flags": int(sv["kind"][i]),
                   "size": float((2 * sv["half_extents"][i]).max()), "y": float(C[1])}
            if j >= 0:
                b = B[j]
                row.update(name=names[j], family=family(names[j]), instance=keys[j], top_gap=float(C[1] - b[4]),
                           inst_height=float(b[4] - b[1]), inst_base=float(b[1]),
                           inst_width=float(max(b[3] - b[0], b[5] - b[2])),
                           h_off=float(np.hypot(C[0] - (b[0] + b[3]) / 2, C[2] - (b[2] + b[5]) / 2)))
            rows.append(row)
        print(f"{ti + 1}/{len(sel_tiles)} {tile} points {len(idx)}", flush=True)
    (OUT / f"points_{label}.json").write_text(json.dumps({"points": rows, "family_instances": fam_count}))
    for f in sorted({r["flags"] for r in rows}):
        rs = [r for r in rows if r["flags"] == f]
        fam = collections.Counter(r["family"] for r in rs if "family" in r)
        print(f"flags {f}: {len(rs)} points, matched {sum('name' in r for r in rs)}")
        for name, n in fam.most_common(15):
            sel_r = [r for r in rs if r.get("family") == name]
            gaps = np.array([r["top_gap"] for r in sel_r])
            hs = np.array([r["inst_height"] for r in sel_r])
            ho = np.array([r["h_off"] for r in sel_r])
            per = collections.Counter(r["instance"] for r in sel_r)
            print(f"   {n:5d} {name:44s} on {len(per):4d}/{fam_count[name]:5d} instances (max {max(per.values())}/inst)"
                  f"  top_gap med {np.median(gaps):6.2f}  h_off med {np.median(ho):5.2f}  inst_h med {np.median(hs):6.1f}")
    with_pts = collections.Counter(r.get("family") for r in rows)
    print("pole-like and tree families (instances, points):")
    for name, n in fam_count.most_common():
        if re.search(r"light|lamp|signal|pole|tree|antenna|flag|mast|sign", name) and n >= 10:
            print(f"   {name:50s} {n:6d} {with_pts.get(name, 0):6d}")


if __name__ == "__main__":
    main()
