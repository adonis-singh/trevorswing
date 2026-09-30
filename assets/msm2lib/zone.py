"""MSM2 .zone (type magic 0xA23BC2E8) inner assets and baked swing volumes.

A zone's section 0x4D7BC1C7 is a list of {u32 kind, u32 size, DAT1 bytes}. In open-world
`tile_*_ground.zone` one of them is kind 0xBDC5D54A, named "SwingVolumes" (DAT1 type 0x08BEED8C):
  section 0xC7F59BB2: u32 count
  section 0x6A2F8294: count x 116-byte records (see SWING_VOLUME_DTYPE)
"""
import struct

import numpy as np

from .core import read_dat1_sections

ZONE_MAGIC = 0xA23BC2E8
S_INNER_ASSETS = 0x4D7BC1C7
INNER_SWING_VOLUMES = 0xBDC5D54A
INNER_LEDGE_PATHS = 0x4F904192
S_SV_COUNT = 0xC7F59BB2
S_SV_RECORDS = 0x6A2F8294

SWING_VOLUME_DTYPE = np.dtype([
    ("transform", "<f4", (4, 4)),   # row-vector world matrix, rows 0..2 = local X, Y, Z axes, row 3 = center
    ("half_extents", "<f4", 3),     # box half sizes along local X, Y, Z
    ("center", "<f4", 3),           # equal to transform[3, :3]
    ("radius", "<f4"),              # |half_extents|, bounding sphere
    ("u0", "<u4"),                  # always 1 so far
    ("u1", "<u4", 4),               # always 0 so far
    ("kind", "<u4"),                # SwingHintVolumePrius bool flags, see HINT_FLAGS
])
assert SWING_VOLUME_DTYPE.itemsize == 116

# Bit order inferred from the declaration order of the SwingHintVolumePrius property-name table in
# Spider-Man2.exe (.rdata 0x86a80a0); bits 2 and 3 never occur in built data. Not yet confirmed in code.
HINT_FLAGS = {0x01: "AttachToBottom", 0x02: "AttachToInterior", 0x04: "ZFaceAttachOnly",
              0x08: "DynamicMotion", 0x10: "CustomLineAttach"}


def flag_names(kind):
    return [n for b, n in HINT_FLAGS.items() if kind & b]


def zone_dat1(asset):
    magic, _, pairs, extra = struct.unpack_from("<IBBH", asset, 0)
    assert magic == ZONE_MAGIC, hex(magic)
    return asset[8 + pairs * 8 + extra:]


def inner_assets(dat1):
    _, secs = read_dat1_sections(dat1)
    if S_INNER_ASSETS not in secs:
        return []
    off, sz = secs[S_INNER_ASSETS]
    p, out = off, []
    while p < off + sz:
        kind, size = struct.unpack_from("<II", dat1, p)
        out.append((kind, dat1[p + 8:p + 8 + size]))
        p += 8 + size
    return out


def swing_volumes(dat1):
    for kind, body in inner_assets(dat1):
        if kind != INNER_SWING_VOLUMES:
            continue
        _, secs = read_dat1_sections(body)
        off, _ = secs[S_SV_COUNT]
        n = struct.unpack_from("<I", body, off)[0]
        if n == 0:
            return np.zeros(0, SWING_VOLUME_DTYPE)
        off, sz = secs[S_SV_RECORDS]
        assert sz == n * 116, (sz, n)
        return np.frombuffer(body, SWING_VOLUME_DTYPE, n, off).copy()
    return None
