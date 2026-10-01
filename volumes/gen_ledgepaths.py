"""Los Santos LedgePaths: MSM2 ledge-path records generated from the launch / perch candidates (candidates.py),
following the conventions measured on MSM2's baked Midtown LedgePaths (volumes/MSM2_LEDGEPATHS.md).

Kinds (label: MSM2 header values, copied from the dominant baked combination of that kind):
  roof_edge   PerchType 3, InteractType 1, flags 0xed, flags2 0x00: one path per candidate roof-edge chain (runs of
              one outline ring meeting with roof heights within 1 m), points at the chain's corners (intersection of
              consecutive runs), looping when the chain closes around the ring. MSM2 does not split long edges
              (open paths up to 552 m, loops around whole roofs), so neither do we. Each candidate segment is first
              snapped onto the edge it marks with the probe that measured MSM2's placement (snap_segments): the path
              lies where that probe reads MSM2's median (edge 0.1 m outside), on the surface under it; segments
              without an edge under them are dropped and cut their chain.
  light_perch PerchType 1, InteractType 0, flags 0x140048, flags2 0x40: a 2-point path of LIGHT_LEN on the top of
              every street-light / signal prop, like MSM2's perches on its (breakable, dynamic) street lights, whose
              link id names the light actor; GTA props have no MSM2 actor, so link = 0.
  pole_perch  PerchType 4, InteractType 0, flags 0x410004c, flags2 0x40: a 2-point path of PERCH_LEN on the top of
              every other candidate pole (vertical collision primitives, flag / CCTV poles), like MSM2's point
              perches on HVAC chimneys, skylights and park lamps.
Roof corners get no record of their own: in MSM2 they are vertices of the roof-edge paths (docs/re/abilities/
swing-corner.md: corner swings need no markup); the stats report how many candidate corners are path vertices.
All curves are linear (curve type 2), identity rotation, translation = first point, up = +Y.

Outputs (data/gta/ledgepaths/):
  gta_ledgepaths.dat1   MSM2 LedgePaths asset body (DAT1 type 0xD8CC8FD1), records in MSM2 space (lpformat.py)
  gta_ledgepaths.tslp   runtime file for the plugin (layout below, C view in runtime/tslp.h)
  gta_ledgepaths.npz    the same paths as arrays (GTA and MSM2 space), gta_ledgepaths_stats.json

.tslp layout (little endian, offsets in bytes from the file start):
  Header, 128 bytes
    +0   char[8] magic "TSLP\\0\\0\\0\\1"   +8 u32 version = 1   +12 u32 path_record_size = 56   +16 u32 path_count
    +20  u32 point_count   +24 u32 grid_nx   +28 u32 grid_nz   +32 u32 grid_item_count
    +36  f32[12] gta_to_msm2 [R | t] (as .tsvol)   +84 f32 grid_origin_x   +88 f32 grid_origin_z   +92 f32 grid_cell
    +96  u32 paths_offset   +100 u32 points_offset   +104 u32 cell_start_offset   +108 u32 cell_items_offset
    +112 u32 dat1_offset (the MSM2 asset body, same path order)   +116 u32 dat1_size   +120 u32[2] reserved
  Path, 56 bytes: +0 u64 actor_id (entry +0x40), +8 u64 flags (LedgePath component +0x78), +16 u32 first_point,
    +20 u32 point_count, +24 u16 material (+0x82), +26 u8 flags2 (+0x86 without the 0x80 the loader ORs in),
    +27 u8 perch_type (+0x87), +28 u8 looping, +29 u8 label (LABELS), +30 u16 0, +32 f32[3] center (XZ bounding
    circle centre, y = mean point height), +44 f32 radius (XZ bounding circle), +48 f32 length, +52 u32 0
  Point, 24 bytes: f32[3] position (MSM2 world space), f32[3] up
  Grid: cell (ix, iz) = iz * grid_nx + ix lists every path whose XZ circle overlaps the cell (as .tsvol).

Usage: python volumes/gen_ledgepaths.py            (generate + validate)
"""
import json
import re
import struct
import sys
from pathlib import Path

import numpy as np

import lpformat as lf
import runtime
import tiers as tr

REPO = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(REPO / "assets"))
sys.path.insert(0, str(Path(__file__).resolve().parent / "msm2"))
from msm2lib.core import crc64_path  # noqa: E402

F = REPO / "data" / "gta" / "features"
OUT = REPO / "data" / "gta" / "ledgepaths"
LABELS = ["roof_edge", "pole_perch", "light_perch"]
KIND = {"roof_edge": dict(flags=0xED, flags2=0x00, perch=3, material=0),
        "pole_perch": dict(flags=0x410004C, flags2=0x40, perch=4, material=0),
        "light_perch": dict(flags=0x140048, flags2=0x40, perch=1, material=0)}
LIGHT_RX = re.compile(r"streetlight|traffic|oldlight|_light_", re.I)
LIGHT_LEN = 0.44     # MSM2 PerchType-1 path length (all 0.44 m)
EDGE_SAMPLE = 0.1    # m: MSM2's first sample past the edge lies 0.1 m outside the path (midtown_ledge_inset.json p50)
DY = 0.0             # m above the surface under the path (MSM2: 0.0 above the surface 0.3 m inside, p50)
PROBE_AT = (0.25, 0.5, 0.75)
PROBE_S = 3.0        # m either side of the candidate line (tier outlines are simplified with 1.5 m tolerance)
PROBE_STEP = 0.05    # same step as the MSM2 probe
PROBE_ABOVE = 4.0    # ray start above the candidate roof height (parapets above the tier's p90 roof)
RESAMPLE = 2.0       # m, fine-snap sample spacing (MSM2 roof-edge segment length p50 3.85 m)
SIMPLIFY = 0.1       # m, Douglas-Peucker tolerance after the fine snap
PERCH_LEN = 0.2      # MSM2 PerchType-4 path length p50
JOIN = 3.0           # max distance from a run end to the corner point (candidates.py uses the same limit)
CORNER_ON_PATH = 1.5
MAGIC = b"TSLP\0\0\0\1"
HEADER = 128
PATH_DTYPE = np.dtype([("actor_id", "<u8"), ("flags", "<u8"), ("first_point", "<u4"), ("point_count", "<u4"),
                       ("material", "<u2"), ("flags2", "u1"), ("perch_type", "u1"), ("looping", "u1"), ("label", "u1"),
                       ("pad0", "<u2"), ("center", "<f4", 3), ("radius", "<f4"), ("length", "<f4"), ("pad1", "<u4")])
assert PATH_DTYPE.itemsize == 56


def to_msm2(p):
    return np.asarray(p, np.float64) @ runtime.GTA_TO_MSM2[:, :3].T.astype(np.float64)


def corner_point(p0, p1, q0, q1):
    """Intersection of the lines of runs p and q (GTA xy) if within JOIN of p's end, else the mean of the ends."""
    u, w = p1 - p0, q1 - q0
    den = u[0] * w[1] - u[1] * w[0]
    if abs(den) > 1e-6:
        t = ((q0[0] - p0[0]) * w[1] - (q0[1] - p0[1]) * w[0]) / den
        x = p0 + t * u
        if np.linalg.norm(x - p1) <= JOIN:
            return x
    return (p1 + q0) / 2


def snap_segments(c, sc):
    """Put every candidate ledge segment on the edge it marks, with the probe used on MSM2 (msm2/ledge_inset.py): at
    PROBE_AT along the segment, downward rays from above the roof at s = -PROBE_S .. +PROBE_S along the outward
    normal; the edge sample is the first one whose surface lies more than 1 m below the surface 0.3 m further in.
    Returns per segment the outward shift that leaves the edge sample EDGE_SAMPLE outside the path, the surface
    height under the path, and whether at least 2 of the 3 probes found an edge."""
    a, b = c["ledge_p0"].astype(np.float64), c["ledge_p1"].astype(np.float64)
    n = c["ledge_outward"].astype(np.float64)
    s_edge, z_edge, found = probe(sc, np.concatenate([a + f * (b - a) for f in PROBE_AT]), np.tile(n, (len(PROBE_AT), 1)))
    s_edge, z_edge, found = (x.reshape(len(PROBE_AT), -1).T for x in (s_edge, z_edge, found))
    ok = found.sum(1) >= 2
    shift = np.nanmedian(np.where(ok[:, None], s_edge, 0.0), 1) - EDGE_SAMPLE
    z = np.nanmedian(np.where(ok[:, None], z_edge, 0.0), 1)
    return shift, z, ok


def probe(sc, p, n):
    """Edge probe at points p (GTA, z = roof height guess) along horizontal outward normals n: position of the edge
    sample along n, surface height under the path (EDGE_SAMPLE inside the edge sample), found flag."""
    S = np.arange(-PROBE_S, PROBE_S + 1e-6, PROBE_STEP)
    k6 = int(round(0.3 / PROBE_STEP))
    org = p[:, None, :] + S[None, :, None] * n[:, None, :] + np.array([0, 0, PROBE_ABOVE])
    t, _ = tr.cast(sc, org.reshape(-1, 3), np.array([0.0, 0.0, -1.0]))
    h = org[..., 2] - t.reshape(org.shape[:2])
    drop = (h[:, k6:] < h[:, :-k6] - 1.0) & np.isfinite(h[:, :-k6])   # sample k6 + j vs the sample 0.3 m further in
    found = drop.any(1)
    k = np.argmax(drop, 1) + k6
    kp = k - int(round(EDGE_SAMPLE / PROBE_STEP))
    found &= np.isfinite(h[np.arange(len(p)), kp])
    return (np.where(found, S[k], np.nan), np.where(found, h[np.arange(len(p)), kp], np.nan), found)


def refine(P, loop, N, sc):
    """Fine snap of a coarse polyline P (GTA) with per-segment outward normals N: resample every segment at
    <= RESAMPLE m, snap each sample (vertices along the normal bisector), cut where a sample has no edge, simplify
    each piece to SIMPLIFY m. Returns a list of (points, looping)."""
    nseg = len(P) if loop else len(P) - 1
    pts, nrm = [], []
    for i in range(nseg):
        A, B = P[i], P[(i + 1) % len(P)]
        m = max(1, int(np.ceil(np.linalg.norm((B - A)[:2]) / RESAMPLE)))
        for j in range(m):
            pts.append(A + (B - A) * j / m)
            if j == 0 and (loop or i > 0):
                v = N[i] + N[i - 1]
                nrm.append(v / np.linalg.norm(v) if np.linalg.norm(v) > 1e-6 else N[i])
            else:
                nrm.append(N[i])
    if not loop:
        pts.append(P[-1])
        nrm.append(N[nseg - 1])
    pts, nrm = np.array(pts), np.array(nrm)
    s, z, found = probe(sc, pts, nrm)
    snapped = pts + (s - EDGE_SAMPLE)[:, None] * nrm
    snapped[:, 2] = z + DY
    if found.all():
        return [(simplify(snapped, loop), loop)]
    start = np.nonzero(~found)[0][0]
    order = np.roll(np.arange(len(pts)), -start) if loop else np.arange(len(pts))
    out = []
    for piece in np.split(order, np.nonzero(~found[order])[0]):
        piece = piece[found[piece]]
        if len(piece) >= 2:
            out.append((simplify(snapped[piece], False), False))
    return out


def simplify(P, loop):
    """Douglas-Peucker in 3D with tolerance SIMPLIFY; a loop keeps its first point."""
    Q = np.vstack([P, P[:1]]) if loop else P
    keep = np.zeros(len(Q), bool)
    keep[[0, -1]] = True
    stack = [(0, len(Q) - 1)]
    while stack:
        i, j = stack.pop()
        if j - i < 2:
            continue
        d = Q[j] - Q[i]
        L = np.linalg.norm(d)
        r = Q[i + 1:j] - Q[i]
        dist = np.linalg.norm(np.cross(r, d / L), axis=1) if L > 1e-9 else np.linalg.norm(r, axis=1)
        k = int(np.argmax(dist))
        if dist[k] > SIMPLIFY:
            keep[i + 1 + k] = True
            stack += [(i, i + 1 + k), (i + 1 + k, j)]
    R = Q[keep]
    return R[:-1] if loop else R


def roof_chains(c, snap, sc):
    """Snapped candidate ledge chains as GTA polylines: list of (points (k, 3), looping, segment indices). A chain is
    cut where a segment has no edge under it."""
    shift, zs, ok = snap
    out = []
    ids = c["ledge_chain"]
    for cid in np.unique(ids):
        seg = np.nonzero(ids == cid)[0]
        gaps = np.nonzero(np.diff(seg) > 1)[0]
        if len(gaps):
            seg = np.r_[seg[gaps[0] + 1:], seg[:gaps[0] + 1]]   # a ring chain renumbered at its end: rotate
        whole = bool(ok[seg].all())
        if not whole:
            bad = np.nonzero(~ok[seg])[0]
            seg = np.roll(seg, -bad[0])                         # start at a missing segment: pieces never wrap
        pieces = [seg] if whole else [p[1:] if not ok[p[0]] else p for p in np.split(seg, np.nonzero(~ok[seg])[0]) if len(p)]
        for piece in pieces:
            if len(piece):
                out += chain_polyline(c, piece, shift, zs, whole, sc)
    return out


def chain_polyline(c, seg, shift, zs, may_close, sc):
    a, b = c["ledge_p0"][seg].astype(np.float64), c["ledge_p1"][seg].astype(np.float64)
    n = c["ledge_outward"][seg, :2].astype(np.float64)
    a2, b2 = a[:, :2] + shift[seg, None] * n, b[:, :2] + shift[seg, None] * n
    z = zs[seg] + DY
    closed = may_close and len(seg) > 2 and np.linalg.norm(a2[0] - b2[-1]) <= 2 * JOIN
    pts = []
    for k in range(len(seg)):
        if k == 0 and not closed:
            pts.append([*a2[0], z[0]])
        if k + 1 < len(seg) or closed:
            j = (k + 1) % len(seg)
            x = corner_point(a2[k], b2[k], a2[j], b2[j])
            pts.append([*x, (z[k] + z[j]) / 2])
    if not closed:
        pts.append([*b2[-1], z[-1]])
    P = np.array(pts)
    if closed:
        P = np.roll(P, 1, axis=0)                           # polyline segment i now follows candidate segment i
    N = np.hstack([n, np.zeros((len(n), 1))])
    out = []
    for Q, loop in refine(P, closed, N, sc):
        Q = Q[np.r_[True, np.linalg.norm(np.diff(Q, axis=0), axis=1) > 0.05]]
        if len(Q) >= 2:
            out.append((Q, loop and len(Q) > 2, seg))
    return out


def build(c, sc):
    paths = []
    snap = snap_segments(c, sc)
    for P, loop, seg in roof_chains(c, snap, sc):
        paths.append({"label": "roof_edge", "gta": P, "looping": loop, "drop": float(np.median(c["ledge_drop"][seg]))})
    shift, _, ok = snap
    snap_info = {"segments": int(len(ok)), "segments_without_edge_dropped": int((~ok).sum()),
                 "shift_m_p10_50_90": np.percentile(shift[ok], [10, 50, 90]).round(2).tolist()}
    for top, name in zip(c["pole_top"].astype(np.float64), c["pole_names"][c["pole_name"]]):
        label = "light_perch" if LIGHT_RX.search(str(name)) else "pole_perch"
        half = (LIGHT_LEN if label == "light_perch" else PERCH_LEN) / 2
        P = np.array([top + [-half, 0, DY], top + [half, 0, DY]])
        paths.append({"label": label, "gta": P, "looping": False, "drop": float("nan")})
    for i, p in enumerate(paths):
        p["msm2"] = to_msm2(p["gta"])
        p["actor_id"] = crc64_path(f"trevorswing/ls/ledgepath/{p['label']}/{i}")
        q = np.vstack([p["msm2"], p["msm2"][:1]]) if p["looping"] else p["msm2"]
        p["length"] = float(np.linalg.norm(np.diff(q, axis=0), axis=1).sum())
    return paths, snap_info


def records(paths):
    out = []
    for p in paths:
        k = KIND[p["label"]]
        P = p["msm2"]
        up = np.tile([0.0, 1.0, 0.0], (len(P), 1))
        out.append(lf.encode_entry(P[0], P - P[0], up, p["looping"], p["actor_id"], 0, k["flags"], k["material"],
                                   k["flags2"], k["perch"]))
    return out


def write_tslp(path, paths, dat1, cell=32.0):
    n = len(paths)
    arr = np.zeros(n, PATH_DTYPE)
    pts, first = [], 0
    for i, p in enumerate(paths):
        P = p["msm2"]
        k = KIND[p["label"]]
        lo, hi = P[:, [0, 2]].min(0), P[:, [0, 2]].max(0)
        cxz = (lo + hi) / 2
        arr[i] = (p["actor_id"], k["flags"], first, len(P), k["material"], k["flags2"], k["perch"], p["looping"],
                  LABELS.index(p["label"]), 0, (cxz[0], P[:, 1].mean(), cxz[1]),
                  float(np.linalg.norm(P[:, [0, 2]] - cxz, axis=1).max()), p["length"], 0)
        pts.append(np.hstack([P, np.tile([0.0, 1.0, 0.0], (len(P), 1))]))
        first += len(P)
    pts = np.concatenate(pts).astype(np.float32)
    C, R = arr["center"][:, [0, 2]].astype(np.float64), arr["radius"].astype(np.float64)
    ox, oz = np.floor((C - R[:, None]).min(0) / cell) * cell
    nx = int(np.ceil(((C + R[:, None]).max(0)[0] - ox) / cell))
    nz = int(np.ceil(((C + R[:, None]).max(0)[1] - oz) / cell))
    cells = [[] for _ in range(nx * nz)]
    for i in range(n):
        ix0, iz0 = np.floor((C[i] - R[i] - [ox, oz]) / cell).astype(int)
        ix1, iz1 = np.floor((C[i] + R[i] - [ox, oz]) / cell).astype(int)
        for iz in range(iz0, iz1 + 1):
            for ix in range(ix0, ix1 + 1):
                qx = np.clip(C[i, 0], ox + ix * cell, ox + (ix + 1) * cell)
                qz = np.clip(C[i, 1], oz + iz * cell, oz + (iz + 1) * cell)
                if (qx - C[i, 0]) ** 2 + (qz - C[i, 1]) ** 2 <= R[i] ** 2:
                    cells[iz * nx + ix].append(i)
    start = np.r_[0, np.cumsum([len(x) for x in cells])].astype(np.uint32)
    items = np.array([i for x in cells for i in x], np.uint32)
    o_paths = HEADER
    o_pts = o_paths + arr.nbytes
    o_start = o_pts + pts.nbytes
    o_items = o_start + start.nbytes
    o_dat1 = o_items + items.nbytes
    o_dat1 += -o_dat1 % 16
    hdr = struct.pack("<8s7I12f3f6I2I", MAGIC, 1, PATH_DTYPE.itemsize, n, len(pts), nx, nz, len(items),
                      *runtime.GTA_TO_MSM2.ravel(), ox, oz, cell, o_paths, o_pts, o_start, o_items, o_dat1, len(dat1), 0, 0)
    assert len(hdr) == HEADER
    body = hdr + arr.tobytes() + pts.tobytes() + start.tobytes() + items.tobytes()
    Path(path).write_bytes(body + bytes(o_dat1 - len(body)) + dat1)
    return {"paths": n, "points": int(len(pts)), "grid": [nx, nz], "cell": cell, "items": int(len(items)),
            "bytes": o_dat1 + len(dat1)}


def validate(tslp, paths):
    """Re-read the .tslp and decode its embedded DAT1 with the MSM2 decoder used on the game's own tiles."""
    import ledgepaths as lp
    buf = Path(tslp).read_bytes()
    h = struct.unpack_from("<8s7I12f3f6I2I", buf, 0)
    n, npts = h[3], h[4]
    o_paths, o_pts, o_dat1, dat1_size = h[23], h[24], h[27], h[28]
    arr = np.frombuffer(buf, PATH_DTYPE, n, o_paths)
    pts = np.frombuffer(buf, "<f4", 6 * npts, o_pts).reshape(-1, 6)
    dec = lp.decode(buf[o_dat1:o_dat1 + dat1_size])
    assert len(dec) == n
    worst = 0.0
    for p, a, e in zip(paths, arr, dec):
        P = pts[a["first_point"]:a["first_point"] + a["point_count"], :3]
        k = KIND[p["label"]]
        assert (e["flags"], e["perch"], e["flags2"], e["id"], e["looping"], e["ctype"]) == \
               (k["flags"], k["perch"], k["flags2"], p["actor_id"], int(p["looping"]), 2)
        assert (a["flags"], a["perch_type"], a["actor_id"]) == (e["flags"], e["perch"], e["id"])
        worst = max(worst, float(np.abs(e["pts"] - P).max()), float(np.abs(P - p["msm2"]).max()),
                    abs(e["length"] - p["length"]))
    return {"decoded_paths": len(dec), "max_abs_diff_m": worst}


def main():
    c = dict(np.load(F / "candidates.npz"))
    OUT.mkdir(parents=True, exist_ok=True)
    _, _, sc = tr.load_inputs()
    paths, snap_info = build(c, sc)
    recs = records(paths)
    dat1 = lf.dat1(recs)
    (OUT / "gta_ledgepaths.dat1").write_bytes(dat1)
    info = write_tslp(OUT / "gta_ledgepaths.tslp", paths, dat1)
    info["validate"] = validate(OUT / "gta_ledgepaths.tslp", paths)
    lab = np.array([LABELS.index(p["label"]) for p in paths], np.uint8)
    npts = np.array([len(p["msm2"]) for p in paths], np.int32)
    np.savez_compressed(OUT / "gta_ledgepaths.npz", label=lab, label_names=np.array(LABELS), npts=npts,
                        start=np.r_[0, np.cumsum(npts)[:-1]].astype(np.int64),
                        looping=np.array([p["looping"] for p in paths], np.uint8),
                        length=np.array([p["length"] for p in paths], np.float32),
                        drop=np.array([p["drop"] for p in paths], np.float32),
                        points_gta=np.concatenate([p["gta"] for p in paths]).astype(np.float32),
                        points_msm2=np.concatenate([p["msm2"] for p in paths]).astype(np.float32))
    verts = np.concatenate([p["gta"] for p in paths if p["label"] == "roof_edge"])
    from scipy.spatial import cKDTree
    d, _ = cKDTree(verts[:, :2]).query(c["corner_p"][:, :2].astype(np.float64))
    stats = {"paths": len(paths), "dat1_bytes": len(dat1), "snap": snap_info, "tslp": info}
    for name in LABELS:
        m = lab == LABELS.index(name)
        L = np.array([p["length"] for p in paths])[m]
        stats[name] = {"paths": int(m.sum()), "points": int(npts[m].sum()), "length_km": round(float(L.sum()) / 1000, 2),
                       "length_m_p25_50_75_95": np.percentile(L, [25, 50, 75, 95]).round(2).tolist(),
                       "npts_p50_90_99_max": np.percentile(npts[m], [50, 90, 99, 100]).tolist(),
                       "looping_frac": round(float(np.mean([p["looping"] for p, k in zip(paths, m) if k])), 3)}
    stats["corners_on_roof_edge_vertices"] = f"{int((d <= CORNER_ON_PATH).sum())} of {len(d)} within {CORNER_ON_PATH} m (XY)"
    (OUT / "gta_ledgepaths_stats.json").write_text(json.dumps(stats, indent=1))
    print(json.dumps(stats, indent=1))


if __name__ == "__main__":
    main()
