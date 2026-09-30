"""MSM2 open-world static geometry: zone model instances and inline model meshes (decoded from disk).

Uses the asset workstream's archive reader (assets/msm2lib, imported read-only).

Zone (DAT1 inside a .zone asset):
  0xC6A5905E  model table: N x u64 asset id, then N x u32
  0x06ABCAB2  instance records, variable size, walked by the size at +124 (low 24 bits; bit 31 = flag). Records of type 0, 4, 5
              start 8-byte aligned (relative to the section), types 1..3 are packed (type 1 has odd sizes):
                +0   f32[4][4] row-vector world matrix (rows 0..2 carry scale), Y up
                +92  u32: top byte = record type; type 5: low 16 bits = model table index
                +64  (type 0) f32 model AABB center[3], radius, half_extents[3] (equals the model's built AABB)
                +272 (type 0) u16 model table index
              types 0 and 5 are model instances; 1 = lights, 2 = decal/volume boxes, 3 = decals with material paths,
              4 = vehicles
Model (.model, DAT1):
  0x78D9CBDE  mesh entries, 128 bytes: +0 index count, +4 vertex count, +12 index byte offset in the mesh block,
              +24 f32 position scale, +84 global vertex base, +88 mesh block byte offset in 0xF4EA9E18,
              +92 block size, +100 LOD mask (0x10000 = LOD0)
  0xF4EA9E18  geometry: per mesh block, vertices (16 bytes: i16 x, y, z, w, u32 normal, i16 u, v), an optional
              4-byte-per-vertex stream, then u16 triangle-list indices relative to the block
  0x283D0383  model built info: +32 f32 center[3], radius, half_extents[3] (local AABB)
"""
import os
import struct
import sys
from functools import lru_cache

import numpy as np

sys.path.insert(0, os.path.join(os.path.dirname(__file__), "..", "..", "assets"))
from msm2lib.core import crc64_path, dag, read_dat1_sections, toc  # noqa: E402
from msm2lib.zone import zone_dat1  # noqa: E402

S_MODEL_TABLE = 0xC6A5905E
S_INSTANCES = 0x06ABCAB2
S_MESHES = 0x78D9CBDE
S_GEOMETRY = 0xF4EA9E18
S_BUILT = 0x283D0383
LOD0 = 0x10000
DECAL_MODELS = ("_gutter_patch.model", "_lane_lines.model")  # tile-wide road-marking decal meshes


def asset_dat1(asset):
    _, _, pairs, extra = struct.unpack_from("<IBBH", asset, 0)
    return asset[8 + pairs * 8 + extra:]


def tile_zone(tile):
    """Ground zone of a tile, or None for grid cells outside the shipped world."""
    name = rf"levels\i20_city\openarea\open_world\{tile}\{tile}_ground.zone"
    t = toc()
    idx = t.find(crc64_path(name))
    return zone_dat1(t.extract(idx[0])) if idx else None


def zone_instances(z):
    """(model_ids (M,), instances: list of (model index, 4x4 row-vector matrix, record type))."""
    _, secs = read_dat1_sections(z)
    if S_INSTANCES not in secs:
        return np.zeros(0, np.uint64), []
    model_ids = np.zeros(0, np.uint64)
    if S_MODEL_TABLE in secs:
        o, s = secs[S_MODEL_TABLE]
        model_ids = np.frombuffer(z, "<u8", s // 12, o).copy()
    o, s = secs[S_INSTANCES]
    p, out = o, []
    while p < o + s:
        size = struct.unpack_from("<I", z, p + 124)[0] & 0xFFFFFF
        ref = struct.unpack_from("<I", z, p + 92)[0]
        typ = ref >> 24
        assert size > 0 and struct.unpack_from("<f", z, p + 60)[0] == 1.0, (p - o, hex(size))
        if typ in (0, 5):
            m = np.frombuffer(z, "<f4", 16, p).reshape(4, 4).astype(np.float64)
            mi = struct.unpack_from("<H", z, p + 272)[0] if typ == 0 else ref & 0xFFFF
            assert mi < len(model_ids), (p - o, mi)
            out.append((mi, m, typ))
        p += size
        if p < o + s and (p - o) % 8 and not (p + 128 <= o + s and struct.unpack_from("<f", z, p + 60)[0] == 1.0
                                and struct.unpack_from("<I", z, p + 92)[0] >> 24 in (1, 2, 3)):
            p = o + ((p - o + 7) & ~7)
    assert p == o + s, (p - o, s)
    return model_ids, out


@lru_cache(maxsize=None)
def model_name(asset_id):
    d = dag()
    if not hasattr(model_name, "_ids"):
        model_name._ids = {crc64_path(n): n for n in d.names if n.endswith(".model")}
    return model_name._ids.get(asset_id, f"0x{asset_id:016x}")


@lru_cache(maxsize=None)
def model_aabb(asset_id):
    """Built local AABB of a model: (center (3,), half (3,))."""
    t = toc()
    dat = asset_dat1(t.extract(t.find(asset_id)[0]))
    _, secs = read_dat1_sections(dat)
    b = struct.unpack_from("<7f", dat, secs[S_BUILT][0] + 32)
    return np.array(b[:3]), np.array(b[4:7])


def tile_instance_boxes(tile):
    """World AABBs of a tile's shipped ground-zone model instances: (names, (n, 6) lo/hi)."""
    z = tile_zone(tile)
    mids, inst = zone_instances(z)
    t = toc()
    names, boxes = [], []
    corners = np.array([[sx, sy, sz] for sx in (-1, 1) for sy in (-1, 1) for sz in (-1, 1)], np.float64)
    for mi, m, _ in inst:
        aid = int(mids[mi])
        name = model_name(aid)
        if name.endswith(DECAL_MODELS) or not t.find(aid):
            continue
        c, h = model_aabb(aid)
        W = np.c_[c + corners * h, np.ones(8)] @ m
        names.append(name.split("\\")[-1])
        boxes.append(np.r_[W[:, :3].min(0), W[:, :3].max(0)])
    return names, np.array(boxes).reshape(-1, 6)


@lru_cache(maxsize=4096)
def model_mesh(asset_id):
    """LOD0 triangles of a model in its local space: (V (n,3) f64, T (m,3) i64), plus built AABB (center, half)."""
    t = toc()
    dat = asset_dat1(t.extract(t.find(asset_id)[0]))
    _, secs = read_dat1_sections(dat)
    bo, _ = secs[S_BUILT]
    b = struct.unpack_from("<7f", dat, bo + 32)
    center, half = np.array(b[:3]), np.array(b[4:7])
    if S_GEOMETRY not in secs:  # models with only physics/locator data
        return np.zeros((0, 3)), np.zeros((0, 3), np.int64), center, half
    go, gs = secs[S_GEOMETRY]
    mo, ms = secs[S_MESHES]
    Vs, Ts, nv = [], [], 0
    for r in range(ms // 128):
        e = mo + r * 128
        icount, vcount, _, ioff = struct.unpack_from("<4I", dat, e)
        scale = struct.unpack_from("<f", dat, e + 24)[0]
        block = struct.unpack_from("<I", dat, e + 88)[0]
        lod = struct.unpack_from("<I", dat, e + 100)[0]
        if not lod & LOD0 or vcount == 0 or icount == 0:
            continue
        raw = np.frombuffer(dat, np.uint8, vcount * 16, go + block).reshape(vcount, 16)
        pos = raw[:, :6].copy().view("<i2").astype(np.float64) * scale
        idx = np.frombuffer(dat, "<u2", icount, go + block + ioff).astype(np.int64).reshape(-1, 3)
        Vs.append(pos)
        Ts.append(idx + nv)
        nv += vcount
    V = np.concatenate(Vs) if Vs else np.zeros((0, 3))
    T = np.concatenate(Ts) if Ts else np.zeros((0, 3), np.int64)
    return V, T, center, half


def tile_geometry(tile):
    """World-space LOD0 triangles of all shipped model instances in a tile's ground zone: V, T, per-triangle instance id,
    and the instance list [(model name, matrix)]."""
    z = tile_zone(tile)
    mids, inst = zone_instances(z)
    Vs, Ts, Is, info, n = [], [], [], [], 0
    t = toc()
    for mi, m, typ in inst:
        name = model_name(int(mids[mi]))
        if name.endswith(DECAL_MODELS) or not t.find(int(mids[mi])):  # a few referenced models are not shipped
            continue
        V, T, _, _ = model_mesh(int(mids[mi]))
        W = np.c_[V, np.ones(len(V))] @ m
        Vs.append(W[:, :3])
        Ts.append(T + n)
        Is.append(np.full(len(T), len(info), np.int32))
        info.append((name, m))
        n += len(V)
    return np.concatenate(Vs), np.concatenate(Ts), np.concatenate(Is), info
