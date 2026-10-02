"""Python reader for engine cache files (.tsc); layouts mirror engine/include/tse/cache_format.h."""
import struct
import sys
from pathlib import Path

import numpy as np

CACHE = Path(__file__).resolve().parents[2] / "data" / "engine" / "cache"

u4, f4, i4, i2, i1, u1, u8 = "<u4", "<f4", "<i4", "<i2", "i1", "u1", "<u8"
DTYPES = {
    "ymaps": [("name", u4), ("hash", u4), ("parent", u4), ("flags", u4), ("group", u4), ("source", u4), ("entityStart", u4),
              ("entityCount", u4), ("tcmodStart", u4), ("tcmodCount", u4), ("entMin", f4, 3), ("entMax", f4, 3)],
    "archetypes": [("hash", u4), ("name", u4), ("kind", u4), ("drawable", u4), ("txdHash", u4), ("txd", u4), ("physDictHash", u4),
                   ("flags", u4), ("assetType", u4), ("timeFlags", u4), ("specialAttribute", u4), ("collision", u4), ("lodDist", f4),
                   ("hdTextureDist", f4), ("bbMin", f4, 3), ("bbMax", f4, 3), ("bsCentre", f4, 3), ("bsRadius", f4)],
    "entities": [("archetype", u4), ("ymap", u4), ("parent", i4), ("numChildren", u4), ("pos", f4, 3), ("rot", f4, 4), ("scaleXY", f4),
                 ("scaleZ", f4), ("lodDist", f4), ("childLodDist", f4), ("flags", u4), ("lodLevel", u4), ("priority", u4), ("ao", i4),
                 ("artificialAo", i4), ("tint", u4), ("guid", u4), ("flags2", u4)],
    "tcmods": [("name", u4), ("hash", u4), ("ymap", u4), ("min", f4, 3), ("max", f4, 3), ("percentage", f4), ("range", f4),
               ("startHour", u4), ("endHour", u4)],
    "drawables": [("hash", u4), ("name", u4), ("source", u4), ("kind", u4), ("lodDist", f4, 4), ("modelStart", u4, 4),
                  ("modelCount", u4, 4), ("materialStart", u4), ("materialCount", u4), ("bbMin", f4, 3), ("bbMax", f4, 3)],
    "models": [("xform", f4, 12), ("geomStart", u4), ("geomCount", u4), ("renderMask", u4), ("flags", u4)],
    "geoms": [("material", u4), ("vertexStart", u4), ("vertexCount", u4), ("indexStart", u4), ("indexCount", u4),
              ("srcVertexType", u4), ("bbMin", f4, 3), ("bbMax", f4, 3)],
    "materials": [("shaderHash", u4), ("shaderName", u4), ("fileHash", u4), ("fileName", u4), ("renderBucket", u4),
                  ("paramStart", u4), ("paramCount", u4), ("drawable", u4)],
    "params": [("hash", u4), ("name", u4), ("type", u4), ("texture", u4), ("texName", u4), ("valueStart", u4), ("valueCount", u4)],
    "values": [("v", f4, 4)],
    "vertices": [("pos", f4, 3), ("nrm", i2, 4), ("uv0", f4, 2), ("uv1", f4, 2), ("col0", u1, 4), ("col1", u1, 4), ("tan", i1, 4)],
    "indices": [("i", "<u2")],
    "textures": [("nameHash", u4), ("name", u4), ("txdHash", u4), ("txd", u4), ("vkFormat", u4), ("srcFormat", u4), ("swizzle", u4),
                 ("width", u4), ("height", u4), ("mips", u4), ("usage", u4), ("pad", u4), ("offset", u8), ("size", u8)],
    "bounds": [("hash", u4), ("name", u4), ("source", u4), ("kind", u4), ("layer", u4), ("flags", u4), ("group", u4),
               ("partStart", u4), ("partCount", u4), ("bbMin", f4, 3), ("bbMax", f4, 3)],
    "parts": [("xform", f4, 12), ("type", u4), ("typeFlags", u4), ("includeFlags", u4), ("material", u4), ("matFlags", u4), ("vertStart", u4),
              ("vertCount", u4), ("polyStart", u4), ("polyCount", u4), ("p", f4, 8)],
    "polys": [("type", u4), ("material", u4), ("matFlags", u4), ("v", u4, 4), ("radius", f4)],
    "verts": [("p", f4, 3)],
    "ybnresources": [("bound", u4), ("systemFlags", u4), ("graphicsFlags", u4), ("pad", u4), ("offset", u8), ("size", u8)],
    "boundslots": [("hash", u4), ("resource", u4)],
    "materialnames": [("name", u4)],
    "collisionmaterials": [("name", u4), ("filter", u4), ("fxGroup", u4), ("flags", u4)],
    "samples": [("name", u4), ("hour", f4), ("duration", f4), ("uwTcMod", u4)],
    "regions": [("name", u4)], "tcvars": [("name", u4)],
    "weathers": [("name", u4), ("hash", u4), ("file", u4), ("fieldStart", u4), ("fieldCount", u4), ("valueStart", u4)],
    "weatherfields": [("name", u4), ("value", f4)], "tcvalues": [("v", f4)],
    "mods": [("name", u4), ("hash", u4), ("numMods", u4), ("userFlags", u4), ("valueStart", u4), ("valueCount", u4)],
    "modvalues": [("var", u4), ("v1", f4), ("v2", f4)],
    "visual": [("key", u4), ("valueStart", u4), ("valueCount", u4)], "visualvalues": [("v", f4)],
    "lensartefacts": [("buffer", u4), ("scale", f4, 2), ("offset", f4, 2), ("argb", u4), ("intensity", f4), ("fadeAxis", u4),
                      ("fadeStart", f4), ("fadeEnd", f4), ("streak", u4), ("enabled", u4)],
    "xmlkv": [("key", u4), ("value", u4)],
    "skyverts": [("pos", f4, 3), ("uv0", f4, 2), ("uv1", f4, 2)], "skyindices": [("i", u4)],
}


class Cache:
    def __init__(self, path):
        self.path = Path(path)
        self.mm = np.memmap(self.path, dtype=np.uint8, mode="r")
        magic, version, n = struct.unpack_from("<8sII", self.mm, 0)
        assert magic == b"TSECACHE" and version == 1, (magic, version)
        self.sections = {}
        for i in range(n):
            name, off, size, count, es = struct.unpack_from("<24sQQQQ", self.mm, 16 + 56 * i)
            self.sections[name.rstrip(b"\0").decode()] = (off, size, count, es)
        off, size, _, _ = self.sections["strings"]
        self.strings = bytes(self.mm[off:off + size])

    def __getitem__(self, name):
        off, size, count, es = self.sections[name]
        if es == 1 or name == "texdata":
            return self.mm[off:off + size]
        dt = np.dtype(DTYPES[name])
        assert dt.itemsize == es, (name, dt.itemsize, es)
        return np.frombuffer(self.mm, dtype=dt, count=count, offset=off)

    def s(self, off):
        off = int(off)
        return self.strings[off:self.strings.index(b"\0", off)].decode()


def load(name):
    return Cache(CACHE / f"{name}.tsc")


if __name__ == "__main__":
    c = Cache(sys.argv[1])
    for k, (off, size, count, es) in c.sections.items():
        print(f"{k:16s} count {count:>12,d}  elem {es:>4d}  bytes {size:>14,d}")
