"""MSM2 .model (type magic 0x1B069A8A) skeleton reader.

Sections used:
  0x15DF9D3B joints: N x {i16 parent, u16 index, u16 descendant_count, u16 flags, u32 crc32(name),
             u32 name offset relative to the record start}, names stored inline after the records
  0xDCC88A19 local bind pose: N x {vec4 scale, quat xyzw, vec4 translation}
  0x2C2CA205 inverse bind matrices: N x 4x4 f32, row-vector convention (translation in the last row)
  0xC5354B60 mirror table: u32 per pair, joint A in bits 0-11, the mirror variant in bits 12-15, joint B in bits 16-31
             (the graph's mirror op 0x2924080 swaps A and B through the variant's shuffle and sign masks)
Y is up, units are meters.
"""
import struct

import numpy as np

from .core import crc32_name, read_dat1_sections

MODEL_MAGIC = 0x1B069A8A
S_JOINTS = 0x15DF9D3B
S_LOCAL_BIND = 0xDCC88A19
S_INV_BIND = 0x2C2CA205
S_MIRROR = 0xC5354B60


def quat_to_mat(q):
    x, y, z, w = q
    return np.array([
        [1 - 2 * (y * y + z * z), 2 * (x * y + z * w), 2 * (x * z - y * w)],
        [2 * (x * y - z * w), 1 - 2 * (x * x + z * z), 2 * (y * z + x * w)],
        [2 * (x * z + y * w), 2 * (y * z - x * w), 1 - 2 * (x * x + y * y)],
    ])


def local_matrix(s, q, t):
    """Row-vector 4x4: v' = v * M."""
    m = np.eye(4)
    m[:3, :3] = np.diag(s) @ quat_to_mat(q)
    m[3, :3] = t
    return m


class Skeleton:
    def __init__(self, asset):
        magic, _, pairs, extra = struct.unpack_from("<IBBH", asset, 0)
        assert magic == MODEL_MAGIC, hex(magic)
        dat1 = asset[8 + pairs * 8 + extra:]
        _, secs = read_dat1_sections(dat1)
        off, sz = secs[S_JOINTS]
        n = secs[S_LOCAL_BIND][1] // 48
        self.names, self.parents, self.hashes, self.flags, self.descendants = [], [], [], [], []
        for i in range(n):
            p = off + 16 * i
            parent, index, desc, flags, h, so = struct.unpack_from("<hHHHII", dat1, p)
            assert index == i
            e = dat1.index(b"\0", p + so)
            name = dat1[p + so:e].decode("utf-8")
            assert crc32_name(name) == h, name
            self.names.append(name)
            self.parents.append(parent)
            self.hashes.append(h)
            self.flags.append(flags)
            self.descendants.append(desc)
        off, _ = secs[S_LOCAL_BIND]
        lb = np.frombuffer(dat1, "<f4", n * 12, off).reshape(n, 3, 4)
        self.scale = lb[:, 0, :3].astype(np.float64)
        self.rot = lb[:, 1, :].astype(np.float64)
        self.trans = lb[:, 2, :3].astype(np.float64)
        off, _ = secs[S_INV_BIND]
        self.inv_bind = np.frombuffer(dat1, "<f4", n * 16, off).reshape(n, 4, 4).astype(np.float64)
        off, sz = secs[S_MIRROR]
        self.mirror = [(e & 0xFFF, (e >> 12) & 0xF, e >> 16) for e in struct.unpack_from(f"<{sz // 4}I", dat1, off)]

    def world(self, scale=None, rot=None, trans=None):
        scale = self.scale if scale is None else scale
        rot = self.rot if rot is None else rot
        trans = self.trans if trans is None else trans
        w = np.zeros((len(self.names), 4, 4))
        for i, p in enumerate(self.parents):
            m = local_matrix(scale[i], rot[i], trans[i])
            w[i] = m if p < 0 else m @ w[p]
        return w

    def to_json(self):
        w = self.world()
        return {
            "convention": "Y-up, meters; quaternions xyzw; local = parent-relative; world matrices row-vector",
            "joints": [{
                "index": i, "name": self.names[i], "parent": self.parents[i], "crc32": f"0x{self.hashes[i]:08X}",
                "flags": self.flags[i], "descendants": self.descendants[i],
                "local": {"scale": self.scale[i].tolist(), "rotation": self.rot[i].tolist(),
                          "translation": self.trans[i].tolist()},
                "world_position": w[i, 3, :3].tolist(),
                "inverse_bind": self.inv_bind[i].tolist(),
            } for i in range(len(self.names))],
            "mirror": [list(m) for m in self.mirror],
        }
