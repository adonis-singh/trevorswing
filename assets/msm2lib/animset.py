"""MSM2 .animset: driver classes (named blend graphs) and the clips / sub-classes each one references.

Sections (offsets are DAT1-relative):
  0xB79CF1D7 clip lookup: 24-byte {u32 key, u32 kind, i32 -1, u64 asset id, u32 0}, sorted by key.
             kind 0 / 0x8000 = animclip (asset id = CRC64 path of a dependency), kind 1 = driver class
             or group (key = CRC32 of a name in the string table, asset id 0).
  0x66CA6C6F driver class built: 80-byte records, u32[0] = CRC32(name), u32[1] = node count,
             u32[3] = byte size of the class blob in 0x73CEE17F (blobs tile the section; Miles has one
             208-byte unowned gap).
  0xA40B51D2 driver class lookup: 16-byte {u32 blob offset in 0x73CEE17F, u32 name string offset, 0, 0},
             same order as 0x66CA6C6F; empty classes have size 0 (offset 0xFFFFFFFF or a valid offset).
  0x73CEE17F driver class data: per-class node blobs. Nodes start with {u32 name hash, u16 type,
             u16 index*2, ...}; type 1 = clip node (104 bytes, lookup key at +44). Other node types
             (blend/select/layer) are not decoded; references are found by scanning the blob for lookup keys.
  0xDF74DA06 driver variable info, 0x212BD372 names/hashes, 0x9FD19C20 clip data (inner DAT1),
  0x42F16D0C bone info, 0x6C69A660 built header, 0xD614B18B unknown.
"""
import re
import struct

import numpy as np

from .core import crc32_name, read_dat1_sections

S_CLIP_LOOKUP = 0xB79CF1D7
S_CLASS_BUILT = 0x66CA6C6F
S_CLASS_LOOKUP = 0xA40B51D2
S_CLASS_DATA = 0x73CEE17F
KIND_CLASS = 1


class AnimSet:
    def __init__(self, asset):
        _, _, pairs, extra = struct.unpack_from("<IBBH", asset, 0)
        d = asset[8 + pairs * 8 + extra:]
        _, secs = read_dat1_sections(d)
        first = min(o for o, _ in secs.values())
        self.names = {crc32_name(m.group().decode()): m.group().decode()
                      for m in re.finditer(rb"[\x20-\x7e]+(?=\0)", d[:first])}
        o, z = secs[S_CLIP_LOOKUP]
        self.lookup = {e[0]: e for e in (struct.unpack_from("<IIiQI", d, o + i * 24) for i in range(z // 24))}
        o, z = secs[S_CLASS_BUILT]
        built = [struct.unpack_from("<20I", d, o + i * 80) for i in range(z // 80)]
        o, z = secs[S_CLASS_LOOKUP]
        table = [struct.unpack_from("<4I", d, o + i * 16) for i in range(z // 16)]
        assert len(table) == len(built)
        data_o, data_z = secs[S_CLASS_DATA]
        self.classes = {}
        for b, (blob, name_off, _, _) in zip(built, table):
            name = d[name_off:d.index(b"\0", name_off)].decode()
            assert b[3] == 0 or blob + b[3] <= data_z, (name, blob, b[3])
            words = np.frombuffer(d, "<u4", b[3] // 4, data_o + blob) if b[3] else np.zeros(0, np.uint32)
            refs = [self.lookup[int(w)] for w in words if int(w) in self.lookup]
            self.classes[name] = {
                "hash": b[0], "nodes": b[1],
                "clip_ids": [e[3] for e in refs if e[1] != KIND_CLASS],
                "class_hashes": [e[0] for e in refs if e[1] == KIND_CLASS],
            }
