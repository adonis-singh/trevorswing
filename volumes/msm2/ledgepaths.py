"""Decode MSM2's baked LedgePaths (zone inner asset kLedgePaths 0x4F904192) from every open-world tile ground zone.

Layout (volumes/MSM2_LEDGEPATHS.md, read from the loader LedgePathPoolSystem 0x1463740 / 0x14623f0 / 0x1463a20, the
component setup 0xf9c2a0 and the curve init 0x29e7c90 in Spider-Man2.exe):

  DAT1 type 0xD8CC8FD1, section 0x752C4A43 u32 count, section 0x5804E6D5 entries back to back.
  entry E (variable size):
    +0x00 f32[4][4] world matrix (row-vector, rows = local X, Y, Z axes, row 3 = position)
    +0x40 u64 actor id
    +0x48 u64 link id (0 = none; nonzero is handed to 0xf9b470)
    +0x50 u64 flags        -> LedgePath component +0x78 (bits in FLAG_BITS); bit 24/25 = extra blocks below
    +0x58 u16 material     -> component +0x82
    +0x5a u8  flags2       -> component +0x86 (| 0x80): bit2 DynamicConnectionsFront, bit3 DynamicConnectionsBack,
                              bit6 NoConnections or no beam walk
    +0x5b u8  perch type   -> component +0x87
    +0x60 curve S (size = u32 S+0x7c & 0x7fffffff):
      S+0x00 f32[4][4] matrix (copy of E+0x00), S+0x5c u32, S+0x70 f32[3] scale, S+0x7c u32 size
      S+0x80 f32[3] AABB min (local), f32 radius, S+0x90 f32[3] AABB max, S+0x9c u16 point count
      S+0x9e u16 off points (vec3), S+0xa0 u16 off up vectors (vec3, 0xffff = none),
      S+0xa2 u16 off cubic coefficients (4 vec3 a, b, c, d per point: p(t) = a + b t + c t^2 + d t^3),
      S+0xa4 u16 off segment lengths (f32), S+0xa6 u16 off arc-length samples (f32),
      S+0xa8 u16 sample count, S+0xaa u16 coefficient count, S+0xac u16 segment-length count,
      S+0xae u8 looping, S+0xaf i8 curve type
    then 0x78 bytes CustomPointLaunch data if flags bit 25, then 4 bytes targeting-helper flags if flags bit 24.

Output data/msm2/ledgepaths/ledgepaths.npz (MSM2 world space, Y up) and summary.json.
Usage: volumes/.venv/bin/python volumes/msm2/ledgepaths.py
"""
import json
import os
import re
import struct
import sys
import time
from pathlib import Path

import numpy as np

REPO = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(REPO / "assets"))
from msm2lib.core import crc64_path, dag, read_dat1_sections, toc  # noqa: E402
from msm2lib.zone import INNER_LEDGE_PATHS, inner_assets, zone_dat1  # noqa: E402

OUT = REPO / "data" / "msm2" / "ledgepaths"
TILE_RX = re.compile(r"^levels\\i20_city\\openarea\\open_world\\(tile_[a-z]+\d+)\\\1_ground\.zone$")
S_COUNT = 0x752C4A43
S_ENTRIES = 0x5804E6D5

# component +0x78 bits, from the LedgePathPrius packer 0x42edd50 (InteractType sets the low group)
FLAG_BITS = {0: "ledge (InteractType 1-4)", 2: "DoubleSided", 3: "BackSideTargetable",
             4: "InteractType 2", 5: "InteractType 1/3", 6: "has PerchType", 7: "beam walk (PerchType 2/3)",
             8: "DisableBeamWalkOff", 9: "InteractType 4", 10: "WallRunPriorityGrab", 11: "PrimaryParkour",
             12: "DisableParkour / InteractType 3", 13: "ParkourAtPointZero", 14: "NoParkourBackBlock",
             15: "DisablePointLaunch", 16: "ForcePointLaunch", 17: "DetachSurfaceOnLaunch", 18: "AllowUnderLaunch",
             19: "ForceOverValid", 20: "PriorityLedge", 24: "baked: targeting-helper block",
             25: "baked: CustomPointLaunch block", 26: "UseForLoading", 27: "DisableRoofLaunch",
             28: "InteractType 5", 29: "InteractType 6", 30: "UseVehiclePrompt", 31: "UseAttachPrompt",
             32: "ForceTutorialPrompt"}


def interact_type(flags):
    if flags & (1 << 28):
        return 5
    if flags & (1 << 29):
        return 6
    if flags & (1 << 9):
        return 4
    if flags & (1 << 4):
        return 2
    if flags & (1 << 5):
        return 3 if flags & (1 << 12) else 1
    return 0


def decode(body):
    _, secs = read_dat1_sections(body)
    n = struct.unpack_from("<I", body, secs[S_COUNT][0])[0]
    if n == 0:
        return []
    off, size = secs[S_ENTRIES]
    p, out = off, []
    for _ in range(n):
        M = np.frombuffer(body, "<f4", 16, p).reshape(4, 4).astype(np.float64)
        aid, link, flags = struct.unpack_from("<QQQ", body, p + 0x40)
        material, flags2, perch = struct.unpack_from("<HBB", body, p + 0x58)
        s = p + 0x60
        ssize = struct.unpack_from("<I", body, s + 0x7c)[0] & 0x7FFFFFFF
        scale = struct.unpack_from("<3f", body, s + 0x70)
        u5c = struct.unpack_from("<I", body, s + 0x5c)[0]
        bmin = struct.unpack_from("<3f", body, s + 0x80)
        bmax = struct.unpack_from("<3f", body, s + 0x90)
        npts, o_pts, o_up, o_coef, o_len, o_smp, nsmp, ncoef, nlen = struct.unpack_from("<9H", body, s + 0x9c)
        looping, ctype = struct.unpack_from("<Bb", body, s + 0xae)
        pts = (np.frombuffer(body, "<f4", 3 * npts, s + o_pts).reshape(-1, 3).astype(np.float64)
               if npts else np.zeros((0, 3)))
        up = (np.frombuffer(body, "<f4", 3 * npts, s + o_up).reshape(-1, 3).astype(np.float64)
              if npts and o_up != 0xFFFF else np.full((npts, 3), np.nan))
        seg = np.frombuffer(body, "<f4", nlen, s + o_len).astype(np.float64) if nlen else np.zeros(0)
        q = s + ssize
        custom = body[q:q + 0x78] if flags & (1 << 25) else b""
        q += 0x78 if flags & (1 << 25) else 0
        helper = body[q:q + 4] if flags & (1 << 24) else b""
        q += 4 if flags & (1 << 24) else 0
        out.append({"M": M, "id": aid, "link": link, "flags": flags, "material": material, "flags2": flags2,
                    "perch": perch, "scale": scale, "u5c": u5c, "bmin": bmin, "bmax": bmax, "looping": looping,
                    "ctype": ctype, "npts": npts, "nsmp": nsmp, "ncoef": ncoef, "pts_local": pts, "up_local": up,
                    "pts": pts @ M[:3, :3] + M[3, :3], "up": up @ M[:3, :3], "length": float(seg.sum()),
                    "custom": custom, "helper": helper})
        p = q
    assert p == off + size, (p, off + size)
    return out


def main():
    d, t = dag(), toc()
    tiles = sorted((TILE_RX.match(n).group(1), n) for n in d.names if TILE_RX.match(n))
    OUT.mkdir(parents=True, exist_ok=True)
    rows, pts, ups, npoints, t0 = [], [], [], 0, time.time()
    tile_names = [x[0] for x in tiles]
    for ti, (tile, name) in enumerate(tiles):
        for kind, body in inner_assets(zone_dat1(t.extract(t.find(crc64_path(name))[0]))):
            if kind != INNER_LEDGE_PATHS:
                continue
            for e in decode(body):
                e["tile"] = ti
                e["start"] = npoints
                npoints += len(e["pts"])
                pts.append(e["pts"])
                ups.append(e["up"])
                rows.append(e)
        if ti % 200 == 0:
            print(f"{ti}/{len(tiles)} {tile} paths so far {len(rows)} ({time.time() - t0:.0f}s)", flush=True)
    P = np.concatenate(pts)
    U = np.concatenate(ups)
    f = lambda k, dt: np.array([r[k] for r in rows], dt)
    np.savez_compressed(
        OUT / "ledgepaths.npz", tile_names=np.array(tile_names), tile=f("tile", np.int32), matrix=f("M", np.float32),
        id=f("id", np.uint64), link=f("link", np.uint64), flags=f("flags", np.uint64), material=f("material", np.uint16),
        flags2=f("flags2", np.uint8), perch=f("perch", np.uint8), scale=f("scale", np.float32), u5c=f("u5c", np.uint32),
        bmin=f("bmin", np.float32), bmax=f("bmax", np.float32), looping=f("looping", np.uint8), ctype=f("ctype", np.int8),
        npts=f("npts", np.int32), nsamples=f("nsmp", np.int32), ncoef=f("ncoef", np.int32), start=f("start", np.int64),
        length=f("length", np.float32), interact=np.array([interact_type(r["flags"]) for r in rows], np.uint8),
        has_custom=np.array([len(r["custom"]) > 0 for r in rows]), has_helper=np.array([len(r["helper"]) > 0 for r in rows]),
        points=P.astype(np.float32), up=U.astype(np.float32))
    print(f"{len(rows)} paths, {len(P)} points, {len(tiles)} tiles, {time.time() - t0:.0f}s")


if __name__ == "__main__":
    main()
