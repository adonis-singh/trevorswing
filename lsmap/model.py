"""MSM2 static .model writer (type 0x1B069A8A), built on a shipped kit model as the template for the fields whose
meaning is not needed here (copied as they are).

Asset = 2 parts: part 0 the DAT1 up to the geometry section, part 1 the geometry section 0xF4EA9E18 (64-aligned);
the DAT1 size field covers both. Sections (docs/msm2-world-format.md "Model"):
  0x283D0383 built info: +32 bounding centre xyz, +44 radius, +48 half extents, +60/+64 position scale, +68 vertex
             total, +72 mesh count << 16 | template flags
  0x707F1B58 {16, size, mesh count, 0x11} + 144 bytes per mesh (template's)
  0x06EB7EFC look table: 8 LOD slots x {u16 first mesh, u16 count} + 32 zero bytes
  0x811902D7 look built: 7 u64 offsets of the LOD mesh lists (LOD0, LOD1, then the end), u16 counts, look name crcs
             ("Default"), its string offset, the u16 lists
  0x3250BB80 materials: n x {u64 path offset, u64 name offset}, n x {u64 asset id, u32 crc32(lower name), u32 0}
  0x78D9CBDE meshes, 128 bytes each: +0 index count, +4 vertex count, +8 0, +12 index byte offset in the block,
             +22 u8 uv exponent (uv = i16 / 16384 * 2^e), +24 f32 position scale, +28 material index, +32 f32 surface
             area, +36 f32 uv area, +48 i32 x3 centre / (256 scale), +60 u8 x3 half extents / (256 scale), +84 first
             vertex, +88 block offset, +92 block size, +100 LOD mask; the rest as the template
  0xF4EA9E18 per mesh: vertices (vertex.VERTEX) then u16 indices, blocks 16-aligned
  0xDF9FDF12, 0x4CCEA4AD template's
"""
import math
import struct

import numpy as np

from msm2lib import core
from dat1 import Asset, Dat1, DAT1_MAGIC
import vertex

S_BUILT, S_MESHINFO, S_LOOK, S_LOOKBUILT, S_MATS, S_MESHES, S_GEO = (
    0x283D0383, 0x707F1B58, 0x06EB7EFC, 0x811902D7, 0x3250BB80, 0x78D9CBDE, 0xF4EA9E18)
TEMPLATE = 'environment\\building_kits\\oldbrick_building\\jp_oldbrick_wall_4x8\\jp_oldbrick_wall_4x8.model'
LOOK = 'Default'


class Mesh:
    def __init__(self, pos, nrm, tan, bsign, uv, idx, material):
        self.pos, self.nrm, self.tan, self.bsign, self.uv = pos, nrm, tan, bsign, uv
        self.idx = np.asarray(idx, np.int64).reshape(-1)
        self.material = material
        assert len(pos) <= 65535 and self.idx.max() < len(pos)


def _pow2_at_least(x):
    return 2.0 ** math.ceil(math.log2(max(x, 1e-9)))


def build(meshes, materials):
    """meshes: [Mesh] in model space (Y up, metres); materials: [(material asset path, name)]. Returns asset bytes."""
    tpl = Asset(core.extract_by_name(TEMPLATE))
    td = Dat1(b''.join(tpl.parts))
    allp = np.concatenate([m.pos for m in meshes])
    lo, hi = allp.min(0), allp.max(0)
    centre, half = (lo + hi) / 2, (hi - lo) / 2
    scale = _pow2_at_least(np.abs(allp).max() / 32000.0)

    # strings: the template's fixed head, then per material path and name
    strings = b'Model Built File\0Default\0Default\0'
    n_sec = 9
    str_base = 16 + 12 * n_sec
    look_name_off = str_base + len(b'Model Built File\0')
    mat_offs = []
    for path, name in materials:
        mat_offs.append((str_base + len(strings), str_base + len(strings) + len(path) + 1))
        strings += path.encode() + b'\0' + name.encode() + b'\0'

    geo = bytearray()
    entries = bytearray()
    vstart = 0
    tmesh = td.sections[S_MESHES][:128]
    for m in meshes:
        v = np.zeros(len(m.pos), vertex.VERTEX)
        v['p'] = np.clip(np.round(m.pos / scale), -32767, 32767).astype(np.int16)
        word, w = vertex.encode_normal_tangent(m.nrm, m.tan, m.bsign)
        v['n'], v['w'] = word, w
        uvmax = max(np.abs(m.uv).max(), 1e-6)
        uv_exp = max(0, math.ceil(math.log2(uvmax / 1.99)))
        v['uv'] = np.clip(np.round(m.uv * 16384.0 / 2 ** uv_exp), -32767, 32767).astype(np.int16)
        block = v.tobytes() + m.idx.astype('<u2').tobytes()
        while len(geo) % 16:
            geo.append(0)
        boff = len(geo)
        geo += block
        tri = m.pos[m.idx.reshape(-1, 3)]
        area = 0.5 * np.linalg.norm(np.cross(tri[:, 1] - tri[:, 0], tri[:, 2] - tri[:, 0]), axis=1).sum()
        tuv = m.uv[m.idx.reshape(-1, 3)]
        du, dv = tuv[:, 1] - tuv[:, 0], tuv[:, 2] - tuv[:, 0]
        uvarea = 0.5 * np.abs(du[:, 0] * dv[:, 1] - du[:, 1] * dv[:, 0]).sum()
        mlo, mhi = m.pos.min(0), m.pos.max(0)
        unit = 256 * scale
        e = bytearray(tmesh)
        struct.pack_into('<4I', e, 0, len(m.idx), len(m.pos), 0, len(m.pos) * 16)
        struct.pack_into('<fI', e, 24, scale, m.material)
        struct.pack_into('<2f', e, 32, area, max(uvarea, 1e-6))
        struct.pack_into('<3i', e, 48, *[int(round(c)) for c in ((mlo + mhi) / 2 / unit)])
        struct.pack_into('<B', e, 22, uv_exp)
        struct.pack_into('<3B', e, 60, *[min(255, int(math.ceil(h / unit))) for h in (mhi - mlo) / 2])
        struct.pack_into('<3I', e, 84, vstart, boff, len(block))
        entries += e
        vstart += len(m.pos)

    built = bytearray(td.sections[S_BUILT])
    struct.pack_into('<4f', built, 32, *centre, float(np.linalg.norm(half)))
    struct.pack_into('<3f', built, 48, *half)
    struct.pack_into('<2f', built, 60, scale, scale)
    struct.pack_into('<I', built, 68, vstart)
    flags = struct.unpack_from('<I', built, 72)[0] & 0xFFFF
    struct.pack_into('<I', built, 72, len(meshes) << 16 | flags)

    tinfo = td.sections[S_MESHINFO]
    meshinfo = struct.pack('<4I', 16, 16 + 144 * len(meshes), len(meshes), 0x11) + tinfo[16:160] * len(meshes)
    look = struct.pack('<HH', 0, len(meshes)) * 8 + b'\0' * 32
    n = len(meshes)
    lists = struct.pack(f'<{n}H', *range(n)) * 2
    offs = [0x50, 0x50 + 2 * n] + [0x50 + 4 * n] * 5
    lookbuilt = struct.pack('<7Q', *offs) + struct.pack('<HHI', n, n, 0) + struct.pack(
        '<IIII', 0, core.crc32_name(LOOK), core.crc32_name(LOOK.lower()), look_name_off) + lists + b'\0' * 8
    mats = b''.join(struct.pack('<QQ', *o) for o in mat_offs) + b''.join(
        struct.pack('<QII', core.crc64_path(p), core.crc32_name(nm.lower()), 0) for p, nm in materials)

    sections = {0xDF9FDF12: td.sections[0xDF9FDF12], S_BUILT: bytes(built), S_MESHINFO: meshinfo, S_LOOK: look,
                0x4CCEA4AD: td.sections[0x4CCEA4AD], S_LOOKBUILT: lookbuilt, S_MATS: mats, S_MESHES: bytes(entries),
                S_GEO: bytes(geo)}
    order = [0xDF9FDF12, S_BUILT, S_MESHINFO, S_LOOK, 0x4CCEA4AD, S_LOOKBUILT, S_MATS, S_MESHES, S_GEO]
    out = bytearray(struct.pack('<IIIHH', DAT1_MAGIC, td.type, 0, n_sec, td.u14))
    out += b'\0' * (12 * n_sec)
    out += strings
    layout = {}
    for t in order:
        align = 64 if t in (S_LOOK, S_MESHES, S_GEO) else 16  # as the shipped models lay them out
        out += b'\0' * (-len(out) % align)
        layout[t] = (len(out), len(sections[t]))
        out += sections[t]
    struct.pack_into('<I', out, 8, len(out))
    for i, t in enumerate(sorted(sections)):
        struct.pack_into('<III', out, 16 + 12 * i, t, *layout[t])
    split = layout[S_GEO][0]
    a = Asset.__new__(Asset)
    a.magic, a.parts_hdr, a.extra = tpl.magic, tpl.parts_hdr, tpl.extra
    a.parts = [bytes(out[:split]), bytes(out[split:])]
    return a.header() + a.body()


def read(blob):
    """(Dat1 over both parts, [(mesh entry bytes, vertices, indices)]) of a model asset."""
    a = Asset(blob)
    d = Dat1(b''.join(a.parts))
    geo, ms = d.sections[S_GEO], d.sections[S_MESHES]
    out = []
    for k in range(len(ms) // 128):
        e = ms[128 * k:128 * k + 128]
        ic, vc, v0, i0 = struct.unpack_from('<4I', e, 0)
        boff = struct.unpack_from('<I', e, 88)[0]
        out.append((e, np.frombuffer(geo, vertex.VERTEX, vc, boff + v0), np.frombuffer(geo, '<u2', ic, boff + i0)))
    return d, out
