"""Whole-map swing volumes and ledge paths for the Phase 1 host: downtown's (run.sh, data/gta/volumes and
data/gta/ledgepaths, first and in their order, so downtown queries answer as before), then each tile of
run_world.sh (data/gta/world/<x>_<y>/) with its volumes and paths whose centre is in the tile, outside downtown and
above SEA_BED.
Writes data/gta/volumes/gta_swing_volumes_world{.npz,.tsvol,_stats.json} and
data/gta/ledgepaths/gta_ledgepaths_world{.tslp,_stats.json}. Downtown's volume and path records (and path points) are
byte-identical to its own .tsvol and .tslp (checked; its npz holds the float64 points the .tslp was written from).
"""
import json
import os
import struct
from pathlib import Path

import numpy as np

import gta_collision as gc
import gen_ledgepaths as gl
import gen_volumes_v1 as gv
import runtime
from msm2lib.core import crc64_path

D = Path(os.environ.get("TS_GTA_ROOT") or (gc.REPO / "data" / "gta"))
TILE = 1500.0
# The tile pipeline takes the sea bed's relief for buildings (run.sh's ground estimate is tuned on downtown, which has
# no open sea): volumes and paths whose centre is under this height (m, GTA z; sea level 0) are dropped.
SEA_BED = -2.0


def inside(p, r):
    return (p[:, 0] >= r[0]) & (p[:, 0] < r[1]) & (p[:, 1] >= r[2]) & (p[:, 1] < r[3])


def tiles():
    for d in sorted((D / "world").glob("*_*")):
        if (d / "done").exists():
            x, y = map(float, d.name.split("_"))
            yield d, (x, x + TILE, y, y + TILE)


def labels_of(v):
    """A part's label names are gen_volumes_v1.LABELS or its start (downtown's file predates the later generators)."""
    names = [str(x) for x in v["label_names"]]
    assert names == gv.LABELS[:len(names)], names


def paths_of(npz, ids):
    g = dict(np.load(npz))
    names = list(g["label_names"])
    out = []
    for i in range(len(g["label"])):
        s, n = g["start"][i], g["npts"][i]
        label = names[g["label"][i]]
        out.append({"label": label, "gta": g["points_gta"][s:s + n].astype(np.float64),
                    "msm2": g["points_msm2"][s:s + n].astype(np.float64), "looping": bool(g["looping"][i]),
                    "length": float(g["length"][i]), "actor_id": ids(label, i)})
    return out


def check_downtown(world, own, n):
    """The first n records of the world .tslp equal downtown's own .tslp: path records and points."""
    def read(p):
        b = Path(p).read_bytes()
        h = struct.unpack_from("<8s7I12f3f6I2I", b, 0)
        return np.frombuffer(b, gl.PATH_DTYPE, h[3], h[23]), np.frombuffer(b, "<f4", 6 * h[4], h[24]).reshape(-1, 6)
    (a, p), (a0, p0) = read(world), read(own)
    assert len(a0) == n and a[:n].tobytes() == a0.tobytes() and p[:len(p0)].tobytes() == p0.tobytes(), \
        f"{world}: downtown's path records differ from {own}"


def main():
    keys = ["transform", "half_extents", "center", "radius", "u0", "flags", "label"]
    downtown_idx = D / "collision" / "index.json"
    has_downtown = downtown_idx.exists() and (D / "volumes" / "gta_swing_volumes_v1.npz").exists()
    if has_downtown:
        downtown = json.loads(downtown_idx.read_text())["region_xy"]
        v = np.load(D / "volumes" / "gta_swing_volumes_v1.npz")
        labels_of(v)
        parts, counts = [{k: v[k] for k in keys}], {"downtown": len(v["label"])}
        paths = paths_of(D / "ledgepaths" / "gta_ledgepaths.npz", lambda label, i: crc64_path(f"trevorswing/ls/ledgepath/{label}/{i}"))
        counts_lp = {"downtown": len(paths)}
    else:
        downtown = None
        parts, counts, paths, counts_lp = [], {}, [], {}
    for d, core in tiles():
        t = np.load(d / "volumes" / "gta_swing_volumes_v1.npz")
        labels_of(t)
        keep = inside(t["center"], core) & (t["center"][:, 2] >= SEA_BED)
        if downtown is not None:
            keep = keep & ~inside(t["center"], downtown)
        parts.append({k: t[k][keep] for k in keys})
        counts[d.name] = int(keep.sum())
        tp = paths_of(d / "ledgepaths" / "gta_ledgepaths.npz",
                      lambda label, i, n=d.name: crc64_path(f"trevorswing/ls/ledgepath/{n}/{label}/{i}"))
        c = np.array([p["gta"].mean(0) for p in tp]).reshape(-1, 3)
        keep = inside(c, core) & (c[:, 2] >= SEA_BED)
        if downtown is not None:
            keep = keep & ~inside(c, downtown)
        paths += [p for p, k in zip(tp, keep) if k]
        counts_lp[d.name] = int(keep.sum())
    arrays = {k: np.concatenate([p[k] for p in parts]) for k in keys}
    arrays["label_names"] = np.array(gv.LABELS)
    (D / "volumes").mkdir(parents=True, exist_ok=True)
    (D / "ledgepaths").mkdir(parents=True, exist_ok=True)
    out = D / "volumes" / "gta_swing_volumes_world"
    np.savez_compressed(out.with_suffix(".npz"), **arrays)
    runtime.write(out.with_suffix(".tsvol"), arrays["transform"], arrays["half_extents"], arrays["flags"], arrays["label"])
    check = runtime.validate(out.with_suffix(".tsvol"), out.with_suffix(".npz"))
    if has_downtown:
        own = runtime.TsVol(D / "volumes" / "gta_swing_volumes_v1.tsvol")
        assert runtime.TsVol(out.with_suffix(".tsvol")).rec[:own.n].tobytes() == own.rec.tobytes(), \
            "downtown's volume records differ from gta_swing_volumes_v1.tsvol"
    stats = {"total": len(arrays["label"]), "per_tile": counts, "tsvol": check}
    Path(str(out) + "_stats.json").write_text(json.dumps(stats, indent=1))
    dat1 = gl.lf.dat1(gl.records(paths))
    lp = D / "ledgepaths" / "gta_ledgepaths_world.tslp"
    info = gl.write_tslp(lp, paths, dat1)
    info["validate"] = gl.validate(lp, paths)
    if has_downtown:
        check_downtown(lp, D / "ledgepaths" / "gta_ledgepaths.tslp", counts_lp["downtown"])
    (D / "ledgepaths" / "gta_ledgepaths_world_stats.json").write_text(
        json.dumps({"paths": len(paths), "per_tile": counts_lp, "tslp": info}, indent=1))
    print(json.dumps({"volumes": stats["total"], "tsvol": check, "ledgepaths": len(paths), "tslp": info}, indent=1))


if __name__ == "__main__":
    main()
