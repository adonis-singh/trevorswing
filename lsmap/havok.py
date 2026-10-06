"""Havok tagfile (TAG0, SDK 20200200 as MSM2 ships it): read, inspect and append objects.

Layout as port/cloth/tagfile.cpp reads it: TAG0 {SDKV, DATA, TYPE {TPTR, TST1, TNA1, FST1, TBDY, THSH, TPAD},
INDX {ITEM, PTCH}}; chunk header u32 big-endian size | flags << 30, then the 4-char tag. DATA holds the objects in
their x64 memory layout; ITEM lists (type, flags, offset, count) per object (flags 0x10) or array (0x20); PTCH lists,
per type, the DATA offsets of pointer slots, which hold item indices.
"""
import struct


def _be32(b, o):
    return struct.unpack_from(">I", b, o)[0]


class _Packed:
    def __init__(self, b):
        self.b, self.p = b, 0

    def next(self):
        f = self.b[self.p]
        if not f & 0x80:
            n, mask = 1, 0x7F
        elif f >> 3 <= 0x17:
            n, mask = 2, 0x3FFF
        elif f >> 3 <= 0x1B:
            n, mask = 3, 0x1FFFFF
        elif f >> 3 == 0x1C:
            n, mask = 4, 0x7FFFFFF
        elif f >> 3 == 0x1D:
            n, mask = 5, 0x7FFFFFFFF
        elif f >> 3 == 0x1E:
            n, mask = 8, 0x7FFFFFFFFFFFFFF
        else:
            raise ValueError(f"packed int prefix {f:#x}")
        v = int.from_bytes(self.b[self.p:self.p + n], "big")
        self.p += n
        return v & mask

    def done(self):
        return self.p >= len(self.b)


def _chunks(b, o, end, out):
    while o < end:
        size = _be32(b, o) & 0x3FFFFFFF
        flags = _be32(b, o) >> 30
        tag = b[o + 4:o + 8].decode()
        out.append((tag, o, size, flags))
        if tag in ("TAG0", "TYPE", "INDX"):
            _chunks(b, o + 8, o + size, out)
        o += size


class Field:
    def __init__(self, name, flags, offset, type):
        self.name, self.flags, self.offset, self.type = name, flags, offset, type


class Type:
    def __init__(self):
        self.name, self.templ, self.parent = "", [], 0
        self.format = self.subtype = self.version = self.size = self.align = self.flags = 0
        self.fields = []


class Item:
    def __init__(self, type, flags, offset, count):
        self.type, self.flags, self.offset, self.count = type, flags, offset, count


class Tagfile:
    def __init__(self, blob):
        self.blob = bytes(blob)
        ch = []
        _chunks(self.blob, 0, len(self.blob), ch)
        self.chunks = {t: (o, s, f) for t, o, s, f in ch}
        assert self.chunk("SDKV") == b"20200200", self.chunk("SDKV")
        self.data = bytearray(self.chunk("DATA"))
        names = self.chunk("TST1").split(b"\0")[:-1]
        fnames = self.chunk("FST1").split(b"\0")[:-1]
        self.type_names = [n.decode("latin1") for n in names]
        self.field_names = [n.decode("latin1") for n in fnames]
        r = _Packed(self.chunk("TNA1"))
        self.types = [Type() for _ in range(r.next())]
        for t in self.types[1:]:
            t.name = self.type_names[r.next()]
            for _ in range(r.next()):
                tn = self.type_names[r.next()]
                t.templ.append((tn, r.next()))
        r = _Packed(self.chunk("TBDY"))
        while not r.done():
            ti = r.next()
            if not ti:
                continue
            t = self.types[ti]
            t.parent = r.next()
            opt = r.next()
            if opt & 1:
                t.format = r.next()
            if opt & 2:
                t.subtype = r.next()
            if opt & 4:
                t.version = r.next()
            if opt & 8:
                t.size, t.align = r.next(), r.next()
            if opt & 0x10:
                t.flags = r.next()
            if opt & 0x20:
                for _ in range(r.next() & 0xFFFF):
                    name = self.field_names[r.next()]
                    fl = r.next()
                    if fl & 0x80:
                        r.next()
                    t.fields.append(Field(name, fl, r.next(), r.next()))
            if opt & 0x40:
                for _ in range(r.next()):
                    r.next(), r.next()
            if opt & 0x80:
                r.next()
        ib = self.chunk("ITEM")
        self.items = []
        for o in range(0, len(ib) - len(ib) % 12, 12):
            ft, off, cnt = struct.unpack_from("<III", ib, o)
            self.items.append(Item(ft & 0xFFFFFF, ft >> 24, off, cnt))
        pb = self.chunk("PTCH")
        self.patches = {}  # type index -> list of DATA offsets
        o = 0
        while o + 8 <= len(pb):
            pt, n = struct.unpack_from("<II", pb, o)
            self.patches[pt] = list(struct.unpack_from(f"<{n}I", pb, o + 8))
            o += 8 + 4 * n

    def chunk(self, tag):
        o, s, _ = self.chunks[tag]
        return self.blob[o + 8:o + s]

    # --- types
    def type_index(self, name, templ_first=None):
        for i, t in enumerate(self.types):
            if t.name == name and (templ_first is None or (t.templ and self.full_name(t.templ[0][1]) == templ_first)):
                return i
        raise KeyError(name)

    def full_name(self, ti):
        if not ti:
            return "-"
        t = self.types[ti]
        if not t.templ:
            return t.name
        return t.name + "<" + ",".join(self.full_name(v) if n[0] == "t" else str(v) for n, v in t.templ) + ">"

    def derives(self, ti, base):
        while ti:
            if self.types[ti].name == base:
                return True
            ti = self.types[ti].parent
        return False

    def all_fields(self, ti):
        """(name, absolute offset, type index) of a record type and its parents, parents first."""
        chain = []
        while ti:
            chain.append(ti)
            ti = self.types[ti].parent
        out = []
        for t in reversed(chain):
            for f in self.types[t].fields:
                out.append((f.name, f.offset, f.type))
        return out

    def field(self, ti, name):
        for n, o, t in self.all_fields(ti):
            if n == name:
                return o, t
        raise KeyError(f"{self.full_name(ti)}.{name}")

    def size_of(self, ti):
        while ti and not self.types[ti].size:
            ti = self.types[ti].parent
        return self.types[ti].size

    # --- objects
    def objects(self, type_name):
        return [i for i, it in enumerate(self.items) if it.flags & 0x10 and self.types[it.type].name == type_name]

    def ptr(self, at):
        """Item index stored in a pointer slot at DATA offset `at` (0 = null)."""
        return struct.unpack_from("<Q", self.data, at)[0]

    def array(self, at):
        """(item index, item) of an hkArray at DATA offset `at`."""
        i = self.ptr(at)
        return i, (self.items[i] if i else None)

    def u32(self, at):
        return struct.unpack_from("<I", self.data, at)[0]

    def f32(self, at, n=1):
        v = struct.unpack_from(f"<{n}f", self.data, at)
        return v[0] if n == 1 else v

    # --- writing
    def add_item(self, type_index, flags, payload, count, align=16):
        """Append payload bytes to DATA as a new item; returns its item index."""
        while len(self.data) % align:
            self.data.append(0)
        off = len(self.data)
        self.data += payload
        self.items.append(Item(type_index, flags, off, count))
        return len(self.items) - 1

    def add_patch(self, type_index, at):
        self.patches.setdefault(type_index, []).append(at)

    def save(self):
        def chunk(tag, body, flags=1):
            return struct.pack(">I", (8 + len(body)) | flags << 30) + tag.encode() + body
        while len(self.data) % 16:
            self.data.append(0)
        item = b"".join(struct.pack("<III", it.type | it.flags << 24, it.offset, it.count) for it in self.items)
        ptch = b""
        for t in sorted(self.patches):
            offs = sorted(self.patches[t])
            ptch += struct.pack(f"<II{len(offs)}I", t, len(offs), *offs)
        o, s, f = self.chunks["TYPE"]
        type_chunk = self.blob[o:o + s]
        body = chunk("SDKV", self.chunk("SDKV")) + chunk("DATA", bytes(self.data)) + type_chunk + \
            chunk("INDX", chunk("ITEM", item) + chunk("PTCH", ptch), 0)
        return chunk("TAG0", body, 0)
