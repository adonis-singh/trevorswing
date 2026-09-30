"""Compares engine collision (instantiated in world space by tse_collision_dump through the runtime code) with the
Phase 1 extraction in data/gta/collision (volumes/cwextract, independent C# path with tessellated primitives).

Per Phase 1 record (static ybn by file name, prop entity by archetype + position within 1 cm): triangle count, and box, sphere,
capsule, cylinder and disc counts (Phase 1 tessellates these; the engine keeps them analytic). Geometry: every
triangle vertex compared in order. Also lists what the engine has beyond Phase 1 and why.
Usage: verify_collision.py [--out data/engine/verify/collision_report.json]
"""
import argparse
import collections
import json
import sys
from pathlib import Path

import numpy as np

REPO = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(REPO / "volumes"))
import gta_collision  # noqa: E402

PRIM = {"Triangle": 0, "Box": 1, "Sphere": 2, "Capsule": 3, "Cylinder": 4, "Disc": 5}


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--out", default=str(REPO / "data/engine/verify/collision_report.json"))
    args = ap.parse_args()
    ref = gta_collision.load()
    recs = ref.records
    vdir = REPO / "data/engine/verify"
    rows = [l.rstrip("\n").split("\t") for l in open(vdir / "collision_index.tsv")]
    hdr, rows = rows[0], rows[1:]
    mine = [dict(zip(hdr, r)) for r in rows]
    tris = np.fromfile(vdir / "collision_world.f32", dtype=np.float32).reshape(-1, 3, 3)

    index = collections.defaultdict(list)
    for m in mine:
        index[("ybn", m["name"]) if m["kind"] == "ybn" else ("entity", m["name"])].append(m)
        m["p"] = np.array([float(m["x"]), float(m["y"]), float(m["z"])])

    # Phase 1 per-record counts
    tri_rec, tri_prim = ref.tri_record, ref.tri_prim
    n_rec = len(recs)
    tri_cnt = np.bincount(tri_rec[tri_prim == PRIM["Triangle"]], minlength=n_rec)
    box_cnt = np.bincount(tri_rec[tri_prim == PRIM["Box"]], minlength=n_rec) // 12
    prim_cnt = {k: np.bincount(ref.prim_record[ref.prim_kind == PRIM[k.capitalize()]], minlength=n_rec)
                for k in ("sphere", "capsule", "cylinder", "disc")}
    ref_tri_idx = np.nonzero(tri_prim == PRIM["Triangle"])[0]
    ref_tri_by_rec = np.split(ref_tri_idx, np.searchsorted(tri_rec[ref_tri_idx], np.arange(1, n_rec)))

    missing, count_mismatch, geo_mismatch = [], [], []
    matched = 0
    max_err = 0.0
    err_hist = collections.Counter()
    used = set()
    checked_tris = 0
    for r in recs:
        cands = [m for m in index.get((r["kind"], r["name"]), []) if id(m) not in used]
        if r["kind"] == "entity":  # same archetype within 1 cm (the dump prints 4 decimals)
            cands = [m for m in cands if np.abs(m["p"] - np.array(r["position"])).max() < 0.01]
        if not cands:
            missing.append(f"{r['kind']} {r['name']} {r.get('position', '')}")
            continue
        m = cands[0]
        used.add(id(m))
        matched += 1
        i = r["id"]
        exp = {"tri_count": int(tri_cnt[i]), "box": int(box_cnt[i]), **{k2: int(v[i]) for k2, v in prim_cnt.items()}}
        got = {k2: int(m[k2]) for k2 in exp}
        if exp != got:
            count_mismatch.append({"record": f"{r['kind']} {r['name']}", "phase1": exp, "engine": got})
            continue
        # geometry: vertices of every triangle, in walk order
        rt = ref.vertices[ref.triangles[ref_tri_by_rec[i]]]
        et = tris[int(m["tri_start"]):int(m["tri_start"]) + int(m["tri_count"])]
        if len(rt):
            err = float(np.abs(rt.astype(np.float64) - et).max())
            scale = max(1.0, float(np.abs(rt).max()))
            rel = err / scale
            max_err = max(max_err, err)
            err_hist["<=1e-6 rel" if rel <= 1e-6 else "<=1e-5 rel" if rel <= 1e-5 else "<=1e-4 rel" if rel <= 1e-4 else ">1e-4 rel"] += 1
            if rel > 1e-5:
                geo_mismatch.append({"record": f"{r['kind']} {r['name']}", "max_abs_err_m": err})
            checked_tris += len(rt)

    extra = [m for ms in index.values() for m in ms if id(m) not in used]
    extra_kinds = collections.Counter()
    for m in extra:
        if m["kind"] == "ybn":
            f = int(m["flags"])
            extra_kinds["ybn hi@ (weapon-detail layer)" if f & 4 else "ybn ma@" if f & 8 else "ybn other"] += 1
        else:
            extra_kinds["entity (Phase 1 keeps only props >= 3 m tall, no flag-4, root entities of cache.dat ymaps)"] += 1

    rep = {
        "phase1_records": n_rec, "matched": matched, "missing_in_engine": len(missing), "count_mismatches": len(count_mismatch),
        "geometry_mismatches_rel_gt_1e-5": len(geo_mismatch), "triangles_compared": checked_tris, "max_abs_vertex_error_m": max_err,
        "record_error_histogram": dict(err_hist), "engine_records_not_in_phase1": dict(extra_kinds),
        "missing": missing[:200], "count_mismatch_examples": count_mismatch[:50], "geometry_mismatch_examples": geo_mismatch[:50],
    }
    Path(args.out).write_text(json.dumps(rep, indent=1))
    for k in ("phase1_records", "matched", "missing_in_engine", "count_mismatches", "geometry_mismatches_rel_gt_1e-5",
              "triangles_compared", "max_abs_vertex_error_m", "record_error_histogram", "engine_records_not_in_phase1"):
        print(f"{k}: {rep[k]}")
    for x in missing[:10]:
        print("  missing:", x)
    for x in count_mismatch[:10]:
        print("  count mismatch:", x)
    for x in geo_mismatch[:10]:
        print("  geometry mismatch:", x)
    return 0 if not missing and not count_mismatch and not geo_mismatch else 1


if __name__ == "__main__":
    sys.exit(main())
