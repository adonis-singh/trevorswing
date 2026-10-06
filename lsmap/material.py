"""MSM2 .material writer (type 0x3B180DB4): an instance of required\\materials\\basic_normal_gloss.materialgraph with
its three textures, built on a shipped instance of that graph (materials\\cc_dark_metal\\cc_dark_metal.material) for the
sections not changed here (0xE1275683 header, 0x77D77983).

0xF5260180 parameters: u32 size, u32 float-param count, u32 float-param offset, u32 0, u32 texture table offset, u32
texture count, u32 (= texture table offset), u32 string offset, 8 zero bytes, then {u32 string offset (from the
string start), u32 crc32 of the slot name} per texture, then the paths ('/' separators), padded to 16.
"""
import struct

from msm2lib import core
from dat1 import Asset, Dat1

TEMPLATE = 'materials\\cc_dark_metal\\cc_dark_metal.material'
S_PARAMS = 0xF5260180
# basic_normal_gloss slots as cc_dark_metal lists them: gloss, normal, colour
SLOTS = (('gloss', 0x1576D848), ('normal', 0x7AE34E7A), ('colour', 0xABDAD780))


def build(textures):
    """textures: {'gloss': path, 'normal': path, 'colour': path}. Returns asset bytes."""
    tpl = Asset(core.extract_by_name(TEMPLATE))
    td = Dat1(tpl.parts[0])
    paths = [textures[k].replace('\\', '/').encode() + b'\0' for k, _ in SLOTS]
    table_off = 0x28
    str_off = table_off + 8 * len(SLOTS)
    entries = b''
    p = 0
    for (k, crc), s in zip(SLOTS, paths):
        entries += struct.pack('<II', p, crc)
        p += len(s)
    body = entries + b''.join(paths)
    size = (str_off + len(b''.join(paths)) + 15) & ~15
    params = struct.pack('<8I', size, 0, table_off, 0, table_off, len(SLOTS), table_off, str_off) + b'\0' * 8 + body
    params += b'\0' * (size - len(params))
    td.sections[S_PARAMS] = params
    blob, _ = td.save()
    a = Asset.__new__(Asset)
    a.magic, a.parts_hdr, a.extra = tpl.magic, tpl.parts_hdr, tpl.extra
    a.parts = [blob]
    return a.header() + a.body()
