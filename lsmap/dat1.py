"""DAT1 containers (MSM2 / Insomniac 'i30'): parse and write.

Layout (msm2lib.core.read_dat1_sections): u32 'DAT1', u32 type, u32 size, u16 section count, u16 (kept as is), then
count x {u32 tag, u32 offset, u32 size} sorted by tag, then a string blob (offsets into it are absolute DAT1 offsets),
then the section bodies at 16-byte aligned offsets.
"""
import struct

DAT1_MAGIC = 0x44415431


class Dat1:
    def __init__(self, blob):
        magic, self.type, size, n, self.u14 = struct.unpack_from('<IIIHH', blob, 0)
        assert magic == DAT1_MAGIC, hex(magic)
        self.blob = bytes(blob[:size])
        self.table = [struct.unpack_from('<III', blob, 16 + 12 * i) for i in range(n)]
        self.order = [t for t, o, s in sorted(self.table, key=lambda e: e[1])]  # body order in the file
        self.sections = {t: bytes(blob[o:o + s]) for t, o, s in self.table}
        first = min(o for _, o, _ in self.table)
        self.head = bytes(blob[16 + 12 * n:first])  # string blob (and padding) before the first body

    def string(self, off):
        e = self.blob.index(b'\0', off)
        return self.blob[off:e].decode('utf-8')

    def save(self, extra_strings=b''):
        """Bodies keep their order; changed sections are written in place of the old ones (later bodies move).
        extra_strings are appended to the string blob; returns (bytes, offset of extra_strings)."""
        n = len(self.sections)
        head_start = 16 + 12 * n
        head = self.head.rstrip(b'\0') + b'\0' if extra_strings else self.head
        extra_off = head_start + len(head)
        head = head + extra_strings
        off = head_start + len(head)
        off = (off + 15) & ~15
        layout = {}
        body = bytearray()
        for t in self.order + [t for t in self.sections if t not in self.order]:
            pad = (-(off + len(body))) % 16
            body += b'\0' * pad
            layout[t] = (off + len(body), len(self.sections[t]))
            body += self.sections[t]
        total = off + len(body)
        out = bytearray(struct.pack('<IIIHH', DAT1_MAGIC, self.type, total, n, self.u14))
        for t in sorted(self.sections):
            out += struct.pack('<III', t, *layout[t])
        out += head
        out += b'\0' * (off - len(out))
        out += body
        return bytes(out), extra_off


class Asset:
    """An asset as the toc serves it: header {u32 type magic, u8 0, u8 part count, u16 extra size, parts
    (u32 size | flags, u32 x), extra} followed by the parts' bytes (part 0 is the DAT1)."""

    def __init__(self, blob):
        self.magic, z, n, extra = struct.unpack_from('<IBBH', blob, 0)
        self.parts_hdr = [struct.unpack_from('<II', blob, 8 + 8 * i) for i in range(n)]
        self.extra = bytes(blob[8 + 8 * n:8 + 8 * n + extra])
        p = 8 + 8 * n + extra
        self.parts = []
        for size_flags, x in self.parts_hdr:
            size = size_flags & 0x3FFFFFFF
            self.parts.append(bytes(blob[p:p + size]))
            p += size
        assert p == len(blob), (p, len(blob))

    def header(self):
        out = struct.pack('<IBBH', self.magic, 0, len(self.parts), len(self.extra))
        for (size_flags, x), part in zip(self.parts_hdr, self.parts):
            out += struct.pack('<II', (size_flags & 0xC0000000) | len(part), x)
        return out + self.extra

    def body(self):
        return b''.join(self.parts)


def save_stable(d, extra=b''):
    """Writes `d` keeping every unchanged-or-smaller section at its original offset (in-place, zero padded) and
    appending grown sections, then `extra` (e.g. new strings), at the end. Absolute offsets that other data holds
    into the DAT1 stay valid. Returns (bytes, offset of extra)."""
    out = bytearray(d.blob)
    table = {t: (o, s) for t, o, s in d.table}
    for t, body in d.sections.items():
        if t in table and len(body) <= table[t][1]:
            o, s = table[t]
            out[o:o + s] = body + b'\0' * (s - len(body))
            table[t] = (o, len(body))
        else:
            out += b'\0' * (-len(out) % 16)
            table[t] = (len(out), len(body))
            out += body
    out += b'\0' * (-len(out) % 16)
    extra_off = len(out)
    out += extra
    n = len(table)
    assert n == len(d.table), 'stable save cannot add sections (the table would move the string blob)'
    struct.pack_into('<IIIHH', out, 0, DAT1_MAGIC, d.type, len(out), n, d.u14)
    for i, t in enumerate(sorted(table)):
        struct.pack_into('<III', out, 16 + 12 * i, t, *table[t])
    return bytes(out), extra_off
