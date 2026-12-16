"""Readers for MSM2 (Insomniac engine 'i30') game files: toc, DSAR archives, dag/dagstr.

Formats follow Tkachov's ALERT and Overstrike (GPLv3), re-implemented with numpy for speed.
"""
import os
import struct
from functools import lru_cache

import lz4.block
import numpy as np

GAME_DIR = os.environ.get("MSM2_DIR", os.path.expanduser("~/Games/MSM2"))

DAT1_MAGIC = 0x44415431
DSAR_MAGIC = 0x52415344
TOC_MAGIC = 0x34E89035
DAG_MAGIC = 0xB8EF3955

# toc sections
S_ARCHIVES = 0x398ABFF0
S_ASSET_IDS = 0x506D7B8A
S_SIZES = 0x65BCF461
S_ASSET_HEADERS = 0x654BDED9
S_SPANS = 0xEDE8ADA9

# dag sections
S_DAG_TYPES = 0x7A0266BC
S_DAG_IDS = 0x933C0D32
S_DAG_DEPS = 0xBC91D1CC
S_DAG_NAMES = 0xD101A6CC
S_DAG_DEP_INDEX = 0xF958372E

DAG_TYPES = {
    0: "level", 1: "zone", 2: "actor", 3: "conduit", 4: "config",
    5: "cinematic2", 6: "model", 7: "animclip", 8: "animset", 9: "material",
    10: "materialgraph", 11: "texture", 12: "atmosphere", 13: "visualeffect", 14: "soundbank",
    15: "localization", 18: "zonelightbin", 19: "levellight", 20: "nodegraph",
    22: "wwiselookup",
}


def _crc64_table():
    poly = 0xC96C5795D7870F42
    t = []
    for i in range(256):
        c = i
        for _ in range(8):
            c = (c >> 1) ^ poly if c & 1 else c >> 1
        t.append(c)
    return t


_CRC64 = _crc64_table()


def normalize_path(p):
    p = p.lower().replace("\\", "/")
    while "//" in p:
        p = p.replace("//", "/")
    return p


def crc64_path(path):
    v = 0xC96C5795D7870F42
    for b in normalize_path(path).encode("utf-8"):
        v = (v >> 8) ^ _CRC64[(v ^ b) & 0xFF]
    return (v >> 2) | 0x8000000000000000


def _crc32_table():
    poly = 0xEDB88320
    t = []
    for i in range(256):
        c = i
        for _ in range(8):
            c = (c >> 1) ^ poly if c & 1 else c >> 1
        t.append(c)
    return t


_CRC32 = _crc32_table()


def crc32_name(s):
    """Insomniac's CRC32 for type/field names (init 0xEDB88320, no final xor)."""
    v = 0xEDB88320
    for b in s.encode("utf-8"):
        v = (v >> 8) ^ _CRC32[(v ^ b) & 0xFF]
    return v


def read_dat1_sections(buf, base=0):
    magic, unk, size, nsec, nunk = struct.unpack_from("<IIIHH", buf, base)
    assert magic == DAT1_MAGIC, hex(magic)
    secs = {}
    for i in range(nsec):
        tag, off, sz = struct.unpack_from("<III", buf, base + 16 + 12 * i)
        secs[tag] = (base + off, sz)
    return unk, secs


class Archive:
    def __init__(self, path):
        self.f = open(path, "rb")
        head = self.f.read(32)
        self.compressed = struct.unpack_from("<I", head)[0] == DSAR_MAGIC
        if self.compressed:
            nblocks, hdr_end = struct.unpack_from("<II", head, 8)
            self.f.seek(32)
            raw = self.f.read(hdr_end - 32)
            dt = np.dtype([("real_off", "<u8"), ("comp_off", "<u8"), ("real_size", "<u4"),
                           ("comp_size", "<u4"), ("type", "u1"), ("pad", "V7")])
            self.blocks = np.frombuffer(raw, dtype=dt)
            self._cache = {}

    def _block(self, i):
        if i in self._cache:
            return self._cache[i]
        b = self.blocks[i]
        self.f.seek(int(b["comp_off"]))
        comp = self.f.read(int(b["comp_size"]))
        assert b["type"] == 3, f"unsupported DSAR block type {b['type']}"
        data = lz4.block.decompress(comp, uncompressed_size=int(b["real_size"]))
        if len(self._cache) > 64:
            self._cache.clear()
        self._cache[i] = data
        return data

    def read(self, offset, size):
        if not self.compressed:
            self.f.seek(offset)
            return self.f.read(size)
        ro = self.blocks["real_off"]
        i = int(np.searchsorted(ro, offset, side="right")) - 1
        out = bytearray()
        end = offset + size
        while len(out) < size:
            start = int(ro[i])
            data = self._block(i)
            out += data[max(offset, start) - start: min(end, start + len(data)) - start]
            i += 1
        return bytes(out)


class TOC:
    def __init__(self, game_dir=GAME_DIR):
        self.game_dir = game_dir
        with open(os.path.join(game_dir, "toc"), "rb") as f:
            magic, size = struct.unpack("<II", f.read(8))
            assert magic == TOC_MAGIC
            self.buf = f.read()
        _, secs = read_dat1_sections(self.buf)
        off, sz = secs[S_ASSET_IDS]
        self.ids = np.frombuffer(self.buf, "<u8", sz // 8, off)
        off, sz = secs[S_SIZES]
        self.sizes = np.frombuffer(self.buf, np.dtype([("size", "<u4"), ("archive", "<u4"),
                                                       ("offset", "<u4"), ("header", "<i4")]), sz // 16, off)
        off, sz = secs[S_SPANS]
        self.spans = np.frombuffer(self.buf, np.dtype([("start", "<u4"), ("count", "<u4")]), sz // 8, off)
        off, sz = secs[S_ASSET_HEADERS]
        self.headers_off = off
        off, sz = secs[S_ARCHIVES]
        self.archive_names = []
        for i in range(sz // 66):
            e = self.buf[off + 66 * i: off + 66 * i + 66]
            self.archive_names.append(e[:40].split(b"\0")[0].decode("ascii").replace("\\", "/"))
        self._archives = {}

    def span_of(self, index):
        return int(np.searchsorted(self.spans["start"], index, side="right")) - 1

    def find(self, asset_id):
        """All toc indices holding this asset id (one per span it appears in)."""
        res = []
        for s, (start, count) in enumerate(self.spans):
            if count == 0:
                continue
            seg = self.ids[start:start + count]
            j = int(np.searchsorted(seg, asset_id))
            if j < count and seg[j] == asset_id:
                res.append(int(start) + j)
        return res

    def header(self, index):
        ho = int(self.sizes[index]["header"])
        if ho == -1:
            return b""
        p = self.headers_off + ho
        _, pairs, extra = struct.unpack_from("<BBH", self.buf, p + 4)
        return self.buf[p: p + 8 + pairs * 8 + extra]

    def archive(self, i):
        if i not in self._archives:
            self._archives[i] = Archive(os.path.join(self.game_dir, self.archive_names[i]))
        return self._archives[i]

    def extract(self, index):
        e = self.sizes[index]
        body = self.archive(int(e["archive"])).read(int(e["offset"]), int(e["size"]))
        return self.header(index) + body


class DAG:
    """Asset names and types from 'dag' + 'dagstr'."""

    def __init__(self, game_dir=GAME_DIR):
        with open(os.path.join(game_dir, "dag"), "rb") as f:
            f.read(12)
            dag = f.read()
        with open(os.path.join(game_dir, "dagstr"), "rb") as f:
            f.read(12)
            dstr = f.read()
        _, secs = read_dat1_sections(dag)
        off, sz = secs[S_DAG_IDS]
        self.ids = np.frombuffer(dag, "<u8", sz // 8, off)
        off, sz = secs[S_DAG_TYPES]
        self.types = np.frombuffer(dag, "u1", sz, off)
        off, sz = secs[S_DAG_DEP_INDEX]
        self.dep_index = np.frombuffer(dag, "<i4", sz // 4, off)
        off, sz = secs[S_DAG_DEPS]
        self.deps = np.frombuffer(dag, "<i4", sz // 4, off)
        _, ssecs = read_dat1_sections(dstr)
        off, sz = ssecs[S_DAG_NAMES]
        name_offs = np.frombuffer(dstr, "<u4", sz // 4, off)
        self.names = []
        for o in name_offs:
            e = dstr.index(b"\0", o)
            self.names.append(dstr[o:e].decode("utf-8"))
        self._by_name = None

    def type_name(self, i):
        return DAG_TYPES.get(int(self.types[i]), str(int(self.types[i])))

    def index_of(self, name):
        if self._by_name is None:
            self._by_name = {normalize_path(n): i for i, n in enumerate(self.names)}
        return self._by_name[normalize_path(name)]

    def dependencies(self, i):
        start = int(self.dep_index[i])
        if start < 0:
            return []
        out = []
        j = start
        while self.deps[j] != -1:
            out.append(int(self.deps[j]))
            j += 1
        return out


@lru_cache(None)
def toc():
    return TOC()


@lru_cache(None)
def dag():
    return DAG()


def extract_by_name(name):
    t = toc()
    idx = t.find(crc64_path(name))
    assert idx, f"not in toc: {name}"
    return t.extract(idx[0])
