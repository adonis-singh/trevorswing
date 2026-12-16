#!/usr/bin/env python3
"""Dumps the node blobs of MSM2 animset driver classes (hex words with names resolved) to decode the node types.

Usage: python3 anim/animset_nodes.py <hero> <class> [...]            raw words
       python3 anim/animset_nodes.py <hero> --parse <class> [...]    node tree and variable bindings
       python3 anim/animset_nodes.py <hero> --group <group> [...]    clip group members
"""
import os
import struct
import sys

REPO = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..")
sys.path.insert(0, os.path.join(REPO, "assets"))
from extract_anims import HEROES  # noqa: E402
from msm2lib.animset import S_CLASS_BUILT, S_CLASS_DATA, S_CLASS_LOOKUP, AnimSet  # noqa: E402
from msm2lib.core import crc64_path, dag, extract_by_name, read_dat1_sections  # noqa: E402

_RE_DIR = os.environ.get("TS_RE_DATA") or os.path.join(REPO, "data/re")
HASHNAMES = {int(h, 16): n for h, _, n in (line.partition("\t") for line in open(
    os.path.join(_RE_DIR, "hashnames.tsv"), errors="replace").read().splitlines())}


class Blobs:
    def __init__(self, animset):
        d = dag()
        self.clip_names = {crc64_path(d.names[j]): d.names[j].split("\\")[-1]
                           for j in d.dependencies(d.index_of(animset))}
        asset = extract_by_name(animset)
        self.set = AnimSet(asset)
        _, _, pairs, extra = struct.unpack_from("<IBBH", asset, 0)
        self.d = asset[8 + pairs * 8 + extra:]
        _, secs = read_dat1_sections(self.d)
        self.secs = secs
        o, z = secs[S_CLASS_BUILT]
        self.built = [struct.unpack_from("<20I", self.d, o + i * 80) for i in range(z // 80)]
        o, z = secs[S_CLASS_LOOKUP]
        self.table = [struct.unpack_from("<4I", self.d, o + i * 16) for i in range(z // 16)]
        self.data_o = secs[S_CLASS_DATA][0]
        self.by_name = {}
        for b, t in zip(self.built, self.table):
            name = self.d[t[1]:self.d.index(b"\0", t[1])].decode()
            self.by_name[name] = (b, t)

    def blob(self, name):
        b, t = self.by_name[name]
        return b, self.d[self.data_o + t[0]:self.data_o + t[0] + b[3]]

    def group(self, name):
        """Clip group: the lookup entry's third field is an offset into section 0x9FD19C20 holding an inner DAT1
        ("Anim Clip Group Built File"). Section 0x5025990D: 16-byte header, then 16-byte records {u32 entry offset,
        u8, u8 tag count, ...}; section 0x51A11F85: entries of <count> {u32 tag key, u32 tag value} pairs, -1, -1,
        u32 clip key (the clip whose tags all match the game's tags, e.g. kFallMode)."""
        inv = {v: k for k, v in self.set.names.items()}
        e = self.set.lookup[inv[name]]
        base = self.secs[0x9FD19C20][0] + e[2]
        _, secs = read_dat1_sections(self.d[base:])
        ro, rz = secs[0x5025990D]
        eo, _ = secs[0x51A11F85]
        out = []
        for r in range(ro + 16, ro + rz, 16):
            off, _, n = struct.unpack_from("<IBB", self.d, base + r)
            words = struct.unpack_from(f"<{2 * n + 3}I", self.d, base + eo + off)
            tags = [(HASHNAMES.get(words[2 * i], hex(words[2 * i])), HASHNAMES.get(words[2 * i + 1], hex(words[2 * i + 1])))
                    for i in range(n)]
            out.append((tags, self.label(words[-1])))
        return out

    def label(self, w):
        e = self.set.lookup.get(w)
        if e is not None:
            return ("class " if e[1] == 1 else "clip ") + (
                self.set.names.get(w, "?") if e[1] == 1 else self.clip_names.get(e[3], hex(e[3])))
        if w in self.set.names:
            return "name " + self.set.names[w]
        return ""


NODE_SIZE = {1: 0x68, 2: 0x38, 5: 0x3c, 7: 0x38, 9: 0x34, 10: 0x2c}
MODES = {1: "lerp", 2: "additive", 3: "combine-additive", 4: "difference"}


def parse(bl, blob, count):
    """The class's count nodes (class record word 5) from offset 0. Node refs are u16 offsets / 4 into the blob.

    Type 5 (1-D blend): +0x28 u16 flags (bit 0 combine-additive), +0x2a u16 child count, +0x2c u16 child list,
    +0x2e u16 range list ({lo, hi} f32 per child, the triangle around the child's sample position), +0x30 f32
    input (written by a bound variable). Type 7 (random select, 0x28dd0a0): +0x2a u16 child count, +0x2c u16 child
    list. Type 9 (select by index, 0x28dd240): +0x28 u16 child count, +0x2a u16 child list, +0x2c i32 index (bound
    variable), clamped to the children."""
    out, o = {}, 0
    for _ in range(count):
        h, t, f5, i6 = struct.unpack_from("<IBBH", blob, o)
        size = NODE_SIZE[t]
        n = {"off": o, "type": t, "flags": f5, "idx": i6, "name": bl.label(h)}
        if t == 1:
            key, = struct.unpack_from("<I", blob, o + 0x2c)
            n["clip"] = bl.label(key)
        elif t == 2:
            a, b_, mode, sync, f2e, f2f, f30 = struct.unpack_from("<HHBBBBB", blob, o + 0x28)
            n.update(a=a, b=b_, mode=MODES.get(mode, mode), sync=sync, f=(f2e, f2f, f30),
                     w=struct.unpack_from("<f", blob, o + 0x34)[0])
        elif t == 5:
            fl, cnt, lst, rng = struct.unpack_from("<HHHH", blob, o + 0x28)
            kids = struct.unpack_from(f"<{cnt}H", blob, lst * 4)
            ranges = struct.unpack_from(f"<{2 * cnt}f", blob, rng * 4)
            n.update(combine_additive=bool(fl & 1), children=list(kids),
                     ranges=[ranges[i:i + 2] for i in range(0, 2 * cnt, 2)])
        elif t in (7, 9):
            cnt, lst = struct.unpack_from("<HH", blob, o + (0x2a if t == 7 else 0x28))
            n.update(children=list(struct.unpack_from(f"<{cnt}H", blob, lst * 4)))
        elif t == 10:
            n.update(child=struct.unpack_from("<H", blob, o + 0x28)[0],
                     params=struct.unpack_from("<4f", blob, o + 0x10))
        out[o // 4] = n
        o += size
    return out


def variables(blob, off, count):
    """Variable table: 12-byte {u32 hash, u16 slot, u16 target, u8 is_list, u8, u16}. A target is a field
    offset / 4 in the blob; with is_list it points to a 0-terminated u16 list of field offsets / 4."""
    out = []
    for i in range(count):
        h, slot, tgt, is_list = struct.unpack_from("<IHHB", blob, off + 12 * i)
        fields = []
        if is_list:
            j = tgt * 2
            while (f := struct.unpack_from("<H", blob, j * 2)[0]) != 0:
                fields.append(f)
                j += 1
        else:
            fields.append(tgt)
        out.append((h, slot, fields))
    return out


def main():
    hero = sys.argv[1]
    bl = Blobs(HEROES[hero][0])
    if sys.argv[2] == "--group":
        for name in sys.argv[3:]:
            print(f"== {name}")
            for tags, clip in bl.group(name):
                print(f"  {' '.join(f'{k}={v}' for k, v in tags)}: {clip}")
        return
    if sys.argv[2] == "--parse":
        for name in sys.argv[3:]:
            b, blob = bl.blob(name)
            print(f"== {name} nodes={b[5]} size={b[3]} vars@{b[7]:#x} x{b[6]} blend={[struct.unpack('<f', struct.pack('<I', x))[0] for x in b[14:18]]}")
            nodes = parse(bl, blob, b[5])
            for k, n in nodes.items():
                print(f"  [{k:#x}] {n}")
            starts = sorted(nodes)
            for h, slot, fields in variables(blob, b[7], b[6]):
                where = []
                for f in fields:
                    k = max(s for s in starts if s <= f)
                    where.append(f"{k:#x}+{(f - k) * 4:#x}")
                print(f"  var {bl.label(h) or hex(h)} slot={slot:#x} -> {where}")
        return
    for name in sys.argv[2:]:
        b, blob = bl.blob(name)
        print(f"== {name} nodes={b[5]} size={b[3]} built={[hex(x) for x in b]}")
        for i in range(0, len(blob), 4):
            w, = struct.unpack_from("<I", blob, i)
            f, = struct.unpack_from("<f", blob, i)
            lab = bl.label(w)
            fs = f"{f:.4g}" if 1e-6 < abs(f) < 1e6 else ""
            print(f"  +{i:04x} {w:08x} {fs:>10} {lab}")


if __name__ == "__main__":
    main()
