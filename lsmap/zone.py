"""MSM2 open-world zone (.zone, type 0xA23BC2E8) editing: model instances, model table, inner assets, collision.

Asset parts: 0 the zone DAT1, 1 a DAT1 (same type) whose one section 0x9629C287 (+ 48 bytes in) is the static
collision as a Havok tagfile (hknpPhysicsSceneData), 2 an unidentified table, 3 empty.
Zone DAT1 sections used here (docs/msm2-world-format.md):
  0x06ABCAB2 records: a 128-byte common header {f32 world[4][4] (row vectors, scale included), f32 local sphere
             centre[3] + radius, f32 local half extents[3], u32 kind (top byte = class), f32 scale[3], u32 size |
             0x80000000} and a class body; class 0 = model instance (320/352/384 bytes)
  0x6987F172 u32 offsets (into 0x06ABCAB2) of the class-0 records = model instance index; collision instances carry
             that index as their hknpShapeInstance.shapeTag
  0xC6A5905E model table: n u64 asset ids, then n u32 path offsets (absolute, into the DAT1 string blob)
  0x4D7BC1C7 inner assets: {u32 kind, u32 size, DAT1} (SwingVolumes 0xBDC5D54A, LedgePaths 0x4F904192, ...)
"""
import struct

import numpy as np

from dat1 import Asset, Dat1, save_stable

S_RECORDS, S_INSTANCES, S_MODELS, S_INNER = 0x06ABCAB2, 0x6987F172, 0xC6A5905E, 0x4D7BC1C7
REC_MODEL_INDEX = 272  # class-0 record: u32 index into the model table (low 16 bits)


class Zone:
    def __init__(self, blob):
        self.asset = Asset(blob)
        self.d = Dat1(self.asset.parts[0])
        self.new_strings = b''
        self._new_string_models = []

    # --- model instances
    def instance_offsets(self):
        return list(np.frombuffer(self.d.sections[S_INSTANCES], '<u4'))

    def record(self, rec_off, size=None):
        s = self.d.sections[S_RECORDS]
        if size is None:
            size = struct.unpack_from('<I', s, rec_off + 124)[0] & 0xFFFFFF
        return s[rec_off:rec_off + size]

    def models(self):
        b = self.d.sections[S_MODELS]
        n = len(b) // 12
        ids = list(struct.unpack_from(f'<{n}Q', b, 0))
        offs = list(struct.unpack_from(f'<{n}I', b, 8 * n))
        return ids, offs

    def add_model(self, asset_id, path):
        """Appends a model to the table; returns its index. The path goes to the string blob."""
        ids, offs = self.models()
        if asset_id in ids:
            return ids.index(asset_id)
        ids.append(asset_id)
        offs.append(len(self.new_strings))  # relative for now, fixed in save()
        self.new_strings += path.encode() + b'\0'
        self._new_string_models.append(len(ids) - 1)
        self.d.sections[S_MODELS] = struct.pack(f'<{len(ids)}Q', *ids) + struct.pack(f'<{len(offs)}I', *offs)
        return len(ids) - 1

    def add_instance(self, record):
        """Appends a class-0 record (16-byte aligned) and its index entry; returns the instance index."""
        s = bytearray(self.d.sections[S_RECORDS])
        while len(s) % 16:
            s.append(0)
        off = len(s)
        s += record
        self.d.sections[S_RECORDS] = bytes(s)
        inst = self.instance_offsets() + [off]
        self.d.sections[S_INSTANCES] = np.array(inst, '<u4').tobytes()
        return len(inst) - 1

    # --- inner assets
    def inner(self):
        b = self.d.sections[S_INNER]
        p, out = 0, []
        while p < len(b):
            kind, size = struct.unpack_from('<II', b, p)
            out.append([kind, b[p + 8:p + 8 + size]])
            p += 8 + size
        return out

    def set_inner(self, items):
        self.d.sections[S_INNER] = b''.join(struct.pack('<II', k, len(v)) + v for k, v in items)

    # --- collision
    def havok_part(self):
        """(DAT1 of part 1, offset of the tagfile in its section, tagfile bytes)."""
        d = Dat1(self.asset.parts[1])
        (tag, body), = d.sections.items()
        p = body.index(b'TAG0') - 4
        size = struct.unpack('>I', body[p:p + 4])[0] & 0x3FFFFFFF
        return d, tag, p, body[p:p + size]

    def set_havok(self, tagfile):
        d, tag, p, old = self.havok_part()
        body = d.sections[tag]
        new = body[:p] + tagfile
        new += b'\0' * (-len(new) % 16)
        d.sections[tag] = new
        self.asset.parts[1], _ = save_stable(d)

    def save(self):
        # new model paths go after the bodies; their table offsets were relative to new_strings until now
        blob, extra_off = save_stable(self.d, self.new_strings)
        if self.new_strings:
            ids, offs = self.models()
            for i in self._new_string_models:
                offs[i] += extra_off
            self.d.sections[S_MODELS] = struct.pack(f'<{len(ids)}Q', *ids) + struct.pack(f'<{len(offs)}I', *offs)
            blob, extra_off2 = save_stable(self.d, self.new_strings)
            assert extra_off2 == extra_off
        self.asset.parts[0] = blob
        return self.asset.header() + self.asset.body()
