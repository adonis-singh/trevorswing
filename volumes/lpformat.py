"""MSM2 LedgePaths record encoder (layout in volumes/MSM2_LEDGEPATHS.md) and a DAT1 writer for the asset body.

Only linear curves (curve type 2) are encoded: points, up vectors, one coefficient block per point (a = point,
b = step to the next point, c = d = 0; the last open point has b = 0), segment lengths and the cumulative arc
length at each knot. That is the form of 82% of MSM2's baked paths.

`python volumes/lpformat.py check [tile ...]` re-encodes every linear MSM2 path of the given tiles from its decoded
fields and compares the bytes with the baked record.
"""
import struct
import sys

import numpy as np

DAT1_MAGIC = 0x44415431
LEDGEPATHS_TYPE = 0xD8CC8FD1
S_COUNT = 0x752C4A43
S_ENTRIES = 0x5804E6D5
S_MAGIC_5C = 0x04000010
CURVE_HEADER = 0xB4
BIT_TARGETING = 1 << 24
BIT_CUSTOM = 1 << 25


def encode_curve(translation, pts, up, looping):
    """Curve sub-object S for local points pts (n, 3) and up vectors (n, 3), float32."""
    pts = np.asarray(pts, np.float32)
    up = np.asarray(up, np.float32)
    n = len(pts)
    nxt = np.roll(pts, -1, axis=0)
    step = nxt - pts
    if not looping:
        step[-1] = 0
    seg = np.linalg.norm(step.astype(np.float64), axis=1).astype(np.float32)
    seg = seg if looping else seg[:-1]
    smp = np.r_[0, np.cumsum(seg.astype(np.float64))].astype(np.float32)
    coef = np.zeros((n, 4, 3), np.float32)
    coef[:, 0] = pts
    coef[:, 1] = step
    o_pts = CURVE_HEADER
    o_up = o_pts + 12 * n
    o_coef = o_up + 12 * n
    o_len = o_coef + 48 * n
    o_smp = o_len + 4 * len(seg)
    size = o_smp + 4 * len(smp)
    size += -size % 8
    lo, hi = pts.min(0), pts.max(0)
    c, h = (lo + hi) / 2, (hi - lo) / 2
    b = bytearray(size)
    M = np.eye(4, dtype=np.float32)
    M[3, :3] = translation
    b[0:64] = M.tobytes()
    struct.pack_into("<I", b, 0x5C, S_MAGIC_5C)
    struct.pack_into("<3fI", b, 0x70, 1.0, 1.0, 1.0, size)
    struct.pack_into("<3ff3f", b, 0x80, *c, float(np.linalg.norm(h.astype(np.float32))), *h)
    struct.pack_into("<9HBb", b, 0x9C, n, o_pts, o_up, o_coef, o_len, o_smp, len(smp), n, len(seg), int(looping), 2)
    b[o_pts:o_up] = pts.tobytes()
    b[o_up:o_coef] = up.tobytes()
    b[o_coef:o_len] = coef.tobytes()
    b[o_len:o_smp] = seg.tobytes()
    b[o_smp:o_smp + 4 * len(smp)] = smp.tobytes()
    return bytes(b)


def encode_entry(translation, pts_local, up, looping, actor_id, link, flags, material, flags2, perch,
                 custom=b"", helper=b""):
    assert bool(custom) == bool(flags & BIT_CUSTOM) and bool(helper) == bool(flags & BIT_TARGETING)
    M = np.eye(4, dtype=np.float32)
    M[3, :3] = translation
    head = M.tobytes() + struct.pack("<QQQHBB4x", actor_id, link, flags, material, flags2, perch)
    return head + encode_curve(translation, pts_local, up, looping) + custom + helper


def dat1(entries):
    """LedgePaths asset body (the DAT1 inside the zone inner-asset record) holding the given entry records."""
    blob = b"".join(entries)
    size = 0x50 + len(blob)
    head = struct.pack("<IIIHH", DAT1_MAGIC, LEDGEPATHS_TYPE, size, 2, 0)
    head += struct.pack("<III", S_ENTRIES, 0x50, len(blob)) + struct.pack("<III", S_COUNT, 0x40, 4)
    head += b"LedgePaths".ljust(0x40 - len(head), b"\0")
    return head + struct.pack("<I12x", len(entries)) + blob


def check(tiles):
    sys.path.insert(0, str(__import__("pathlib").Path(__file__).resolve().parent / "msm2"))
    import ledgepaths as lp
    from msm2lib.core import crc64_path, read_dat1_sections, toc
    from msm2lib.zone import INNER_LEDGE_PATHS, inner_assets, zone_dat1
    t = toc()
    exact = close = total = 0
    for tile in tiles:
        name = rf"levels\i20_city\openarea\open_world\{tile}\{tile}_ground.zone"
        for kind, body in inner_assets(zone_dat1(t.extract(t.find(crc64_path(name))[0]))):
            if kind != INNER_LEDGE_PATHS:
                continue
            _, secs = read_dat1_sections(body)
            off, _ = secs[S_ENTRIES]
            p = off
            for e in lp.decode(body):
                ssize = struct.unpack_from("<I", body, p + 0x60 + 0x7C)[0] & 0x7FFFFFFF
                n = 0x60 + ssize + len(e["custom"]) + len(e["helper"])
                raw = body[p:p + 0x5C] + bytes(4) + body[p + 0x60:p + n]  # E+0x5c: per-tile uninitialised padding
                p += n
                if e["ctype"] != 2 or e["npts"] == 0:
                    continue
                total += 1
                enc = encode_entry(e["M"][3, :3], e["pts_local"], e["up_local"], e["looping"], e["id"], e["link"],
                                   e["flags"], e["material"], e["flags2"], e["perch"], e["custom"], e["helper"])
                if enc == raw:
                    exact += 1
                elif len(enc) == len(raw):
                    a = np.frombuffer(enc[:len(enc) // 4 * 4], "<u4")
                    r = np.frombuffer(raw[:len(raw) // 4 * 4], "<u4")
                    fa, fr = a.view("<f4"), r.view("<f4")
                    diff = a != r
                    if np.all(np.abs(fa[diff] - fr[diff]) <= 2e-6 * np.maximum(1, np.abs(fr[diff]))):
                        close += 1
                    elif total - exact - close <= 3:
                        w = np.nonzero(diff)[0]
                        print(f"  {tile} mismatch at words {w[:8] * 4} enc {fa[w[:4]]} raw {fr[w[:4]]}")
                elif total - exact - close <= 3:
                    print(f"  {tile} size {len(enc)} vs {len(raw)}")
    print(f"linear paths {total}: byte-identical {exact}, within 2e-6 relative {close}, other {total - exact - close}")


if __name__ == "__main__":
    sys.path.insert(0, str(__import__("pathlib").Path(__file__).resolve().parents[1] / "assets"))
    check(sys.argv[2:] or ["tile_l24", "tile_i22", "tile_i31", "tile_h20"])
