"""MSM2 .texture writer (type 0x3E7886C8) for block-compressed data, every mip in the asset itself (no streamed part).

Asset parts: 0 a DAT1 ("Texture Built File") with section 0x4EDE3593 (32 bytes), 1 the mips, largest first.
  0x4EDE3593: u32 bytes in part 1, u32 streamed bytes (0 here), u16 width, u16 height, u16 1, u16 1, u8 1, u8 0,
              u8 kind (0x91 colour, 0x12 normal map, 0x93 gloss, as shipped), u8 0, u32 0, u16 DXGI format, u8 mips in
              part 1, u8 streamed mips, u8 1 x4
The toc carries a 72-byte meta per texture (u32 x18): 3, 0, 0, 0, width, 0, height, 1, mip count, DXGI format, 1, 0, 0,
0x4000, total bytes, streamed bytes, mips in part 1 << 8 | streamed mips, 0.
"""
import struct

from dat1 import Asset, DAT1_MAGIC

MAGIC = 0x3E7886C8
S_HEADER = 0x4EDE3593
KIND = {'colour': (0x91, 0), 'normal': (0x12, 0), 'gloss': (0x93, 2)}
PART_X = 0x10002920  # the second header word of the shipped asset this layout was read from


def build(width, height, dxgi, mips, data, kind):
    """data: the mips concatenated, largest first. Returns (asset bytes, toc meta)."""
    k0, k1 = KIND[kind]
    sec = struct.pack('<IIHHHHBBBBIHBB4B', len(data), 0, width, height, 1, 1, 1, 0, k0, k1, 0, dxgi, mips, 0, 1, 1, 1, 1)
    strings = b'Texture Built File\0'
    off = 16 + 12
    body_off = (off + len(strings) + 15) & ~15
    dat = bytearray(struct.pack('<IIIHH', DAT1_MAGIC, MAGIC, body_off + len(sec), 1, 0))
    dat += struct.pack('<III', S_HEADER, body_off, len(sec))
    dat += strings
    dat += b'\0' * (body_off - len(dat))
    dat += sec
    a = Asset.__new__(Asset)
    a.magic, a.extra = MAGIC, b''
    a.parts_hdr = [(0, PART_X), (0, PART_X)]
    a.parts = [bytes(dat), bytes(data)]
    meta = struct.pack('<18I', 3, 0, 0, 0, width, 0, height, 1, mips, dxgi, 1, 0, 0, 0x4000, len(data), 0, mips << 8, 0)
    return a.header() + a.body(), meta


def solid_bc1(rgb565):
    """4x4 BC1 block of one colour (the only mip of a 4x4 texture)."""
    return struct.pack('<HHI', rgb565, rgb565, 0)


def solid_bc5(r, g):
    """4x4 BC5 block: two BC4 blocks of constant red and green."""
    return struct.pack('<BB6x', r, r) + struct.pack('<BB6x', g, g)
