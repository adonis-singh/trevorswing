"""MSM2 .config (type magic 0x35F7AFA5) -> JSON with field types.

Serialized object layout (from Overstrike SerializedSection_I30):
  u32 0, u32 0x03150044, u32 child_count, u32 data_len
  child_count x {u32 name_crc32, u16 flags (bit0 = array, count = flags >> 4), u8 unk, u8 node_type}
  child_count x u32 name string offset (into the DAT1 string block)
  align 4 (relative to section start), then child values in order.
"""
import struct

import numpy as np

from .core import read_dat1_sections

CONFIG_MAGIC = 0x35F7AFA5
S_CONFIG_TYPE = 0x4A128222
S_CONFIG_BUILT = 0xE501186F
S_CONFIG_REFS = 0x58B8558A

T_U8, T_U16, T_U32, T_U64 = 0x00, 0x01, 0x02, 0x03
T_I8, T_I16, T_I32, T_I64 = 0x04, 0x05, 0x06, 0x07
T_FLOAT, T_DOUBLE, T_STRING, T_OBJECT, T_BOOL, T_INSTANCE_ID, T_NULL = 0x08, 0x09, 0x0A, 0x0D, 0x0F, 0x11, 0x13

TYPE_NAMES = {T_U8: "u8", T_U16: "u16", T_U32: "u32", T_U64: "u64", T_I8: "i8", T_I16: "i16",
              T_I32: "i32", T_I64: "i64", T_FLOAT: "f32", T_DOUBLE: "f64", T_STRING: "string",
              T_OBJECT: "object", T_BOOL: "bool", T_INSTANCE_ID: "u64id", T_NULL: "null"}

SCALARS = {T_U8: "<B", T_U16: "<H", T_U32: "<I", T_U64: "<Q", T_I8: "<b", T_I16: "<h", T_I32: "<i",
           T_I64: "<q", T_FLOAT: "<f", T_DOUBLE: "<d", T_BOOL: "<?", T_INSTANCE_ID: "<Q"}


class F32(float):
    """float32 printed as its shortest round-trip decimal; .bits keeps the exact encoding."""

    def __new__(cls, buf, p):
        f = np.frombuffer(buf, "<f4", 1, p)[0]
        o = super().__new__(cls, np.format_float_positional(f, unique=True, trim="-"))
        o.bits = f"0x{struct.unpack_from('<I', buf, p)[0]:08X}"
        return o


class Reader:
    def __init__(self, dat1, sec_start, typed):
        self.b = dat1
        self.base = sec_start
        self.typed = typed

    def string_at(self, off):
        e = self.b.index(b"\0", off)
        return self.b[off:e].decode("utf-8")

    def obj(self, p):
        zero, marker, n, dlen = struct.unpack_from("<IIII", self.b, p)
        assert zero == 0 and marker == 0x03150044, (hex(p), zero, hex(marker))
        p += 16
        start = p
        heads = [struct.unpack_from("<IHBB", self.b, p + 8 * i) for i in range(n)]
        p += 8 * n
        names = [self.string_at(struct.unpack_from("<I", self.b, p + 4 * i)[0]) for i in range(n)]
        p += 4 * n
        if n:
            p = self.align(p)
        out = {}
        for (h, flags, unk, nt), name in zip(heads, names):
            if flags & 1:
                cnt = flags >> 4
                if cnt == 0:
                    p += 1
                    val = []
                else:
                    val = []
                    for _ in range(cnt):
                        v, p = self.node(p, nt)
                        val.append(v)
            else:
                val, p = self.node(p, nt)
            if self.typed:
                t = TYPE_NAMES[nt] + ("[]" if flags & 1 else "")
                if nt == T_FLOAT:
                    bits = [x.bits for x in val] if flags & 1 else val.bits
                    val = [float(x) for x in val] if flags & 1 else float(val)
                    out[name] = {"type": t, "value": val, "bits": bits}
                else:
                    out[name] = {"type": t, "value": val}
            else:
                out[name] = [float(x) for x in val] if nt == T_FLOAT and flags & 1 else (
                    float(val) if nt == T_FLOAT else val)
        assert p - start <= dlen, (p - start, dlen)
        return out, start + dlen

    def align(self, p):
        r = (p - self.base) % 4
        return p + (4 - r if r else 0)

    def node(self, p, nt):
        if nt == T_FLOAT:
            return F32(self.b, p), p + 4
        if nt in SCALARS:
            fmt = SCALARS[nt]
            v = struct.unpack_from(fmt, self.b, p)[0]
            if nt == T_INSTANCE_ID:
                v = f"0x{v:016X}"
            return v, p + struct.calcsize(fmt)
        if nt == T_STRING:
            ln, crc32, crc64 = struct.unpack_from("<IIQ", self.b, p)
            p += 16
            s = self.b[p:p + ln].decode("utf-8")
            extra = 1
            r = (ln + extra) % 4
            if r:
                extra += 4 - r
            return s, p + ln + extra
        if nt == T_OBJECT:
            return self.obj(p)
        if nt == T_NULL:
            return None, p + 1
        raise ValueError(f"unknown node type 0x{nt:02X} at {p:#x}")


def parse_config(asset, typed=True):
    """asset = full bytes as returned by toc.extract (16-byte toc header + DAT1)."""
    magic, _, pairs, extra = struct.unpack_from("<IBBH", asset, 0)
    assert magic == CONFIG_MAGIC, hex(magic)
    base = 8 + pairs * 8 + extra
    dat1 = asset[base:]
    _, secs = read_dat1_sections(dat1)
    res = {}
    off, _ = secs[S_CONFIG_TYPE]
    res["Type"] = Reader(dat1, off, False).obj(off)[0]["Type"]
    off, _ = secs[S_CONFIG_BUILT]
    res["Content"] = Reader(dat1, off, typed).obj(off)[0]
    if S_CONFIG_REFS in secs:
        off, sz = secs[S_CONFIG_REFS]
        refs = []
        for i in range(sz // 16):
            aid, soff, ext = struct.unpack_from("<QII", dat1, off + 16 * i)
            e = dat1.index(b"\0", soff)
            refs.append(dat1[soff:e].decode("utf-8"))
        res["References"] = refs
    return res


def parse_actor_component(asset, name, typed=True):
    """Actor135832c8 records: name+8, serialized property DAT1 offset+14/size+18;6d4301ef alignment base."""
    magic, _, pairs, extra = struct.unpack_from("<IBBH", asset, 0)
    assert magic == 0x521BEEB8, hex(magic)
    dat1 = asset[8 + pairs * 8 + extra:]
    _, secs = read_dat1_sections(dat1)
    off, size = secs[0x135832C8]
    base, length = secs[0x6D4301EF]
    assert size % 32 == 0
    reader = Reader(dat1, base, typed)
    for p in range(off, off + size, 32):
        if reader.string_at(struct.unpack_from("<I", dat1, p + 8)[0]) != name:
            continue
        q, count = struct.unpack_from("<II", dat1, p + 0x14)
        assert base <= q <= q + count <= base + length
        obj, end = reader.obj(q)
        assert end == q + count
        return obj
    raise ValueError(f"actor component {name} absent")
