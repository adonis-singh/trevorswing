#!/usr/bin/env python3
"""Extracts a hero's animation graph data from the player's MSM2 install for port/animgraph (msm2/animgraph.h).

usage: data/venv/bin/python anim/graph_data.py <peter|miles> [out]     default out: data/anim/graph/<hero>.tsag

File (little-endian), format "TSAG0001":
  u32 class count, per class: u32 words[20] (the animset's class record, section 0x66CA6C6F), u32 blob size,
      blob bytes (node blob from section 0x73CEE17F)
  u32 clip count, per clip-lookup key referenced by a clip node: u32 key, u32 kind (0 clip, 1 group), then
      clip:  u32 flags, f32 fps, f32 duration, u32 segments (built header 0x9DF23F77 words 2, 3, 4, byte 0x14)
      group: u32 default entry (0xffff none), u32 entry count, per entry u32 tag count, tag count x
             {u32 key, u32 value} (sorted by key, value 0xfe3ea8d6 matches any), u32 variant count, variant
             count x u32 clip lookup key
Group members are written as clips too. Every class's clip nodes (type 1, key at +0x2c) that name neither a clip
nor a group are written with no payload: kind 2 a sub-class, kind 3 a key missing from the clip lookup (the engine
gives such a clip node no clip and a 1/30 s duration, 0x28dc900).
"""
import os
import struct
import sys

import numpy as np

REPO = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..")
sys.path.insert(0, os.path.join(REPO, "assets"))
sys.path.insert(0, os.path.join(REPO, "anim"))
from animset_nodes import Blobs  # noqa: E402
from msm2lib import animclip  # noqa: E402
from msm2lib.core import read_dat1_sections, toc  # noqa: E402


# Node byte size by type (table at 0x9efc4c0, read by AnimInstance_Init 0x28d8ef0).
NODE_SIZE = [0, 104, 56, 56, 0, 60, 80, 56, 76, 52, 44, 44, 68]


def node_types(blob, count):
    o = 0
    for _ in range(count):
        _, t = struct.unpack_from("<IB", blob, o)
        assert NODE_SIZE[t], f"node type {t} at {o:#x}"
        yield o, t
        o += NODE_SIZE[t]


class TocIndex:
    def __init__(self):
        self.t = toc()
        self.order = np.argsort(self.t.ids, kind="stable")
        self.sorted = self.t.ids[self.order]

    def extract(self, asset_id):
        j = int(np.searchsorted(self.sorted, np.uint64(asset_id)))
        assert j < len(self.sorted) and self.sorted[j] == asset_id, f"asset {asset_id:#x} not in toc"
        return self.t.extract(int(self.order[j]))


def clip_header(t, asset_id):
    asset = t.extract(asset_id)
    _, _, pairs, extra = struct.unpack_from("<IBBH", asset, 0)
    body = asset[8 + pairs * 8 + extra:]
    d = body[:struct.unpack_from("<I", body, 8)[0]]
    _, secs = read_dat1_sections(d)
    o, _ = secs[animclip.S_BUILT]
    flags, fps, dur = struct.unpack_from("<Iff", d, o + 8)
    return flags, fps, dur, d[o + 0x14]


def main():
    hero = sys.argv[1]
    out = sys.argv[2] if len(sys.argv) > 2 else os.path.join(REPO, "data/anim/graph", f"{hero}.tsag")
    bl = Blobs(hero)
    t = TocIndex()
    classes = []
    keys = set()
    for name, (b, _) in bl.by_name.items():
        _, blob = bl.blob(name)
        classes.append((b, blob))
        for o, typ in node_types(blob, b[5]):
            if typ == 1:
                keys.add(struct.unpack_from("<I", blob, o + 0x2c)[0])
    class_hashes = {b[0] for b, _ in classes}
    clips, groups, subclasses, missing = {}, {}, set(), set()
    for k in sorted(keys):
        e = bl.set.lookup.get(k)
        if e is None:
            missing.add(k)
            continue
        if e[1] == 1:
            if k in class_hashes:
                subclasses.add(k)
                continue
            groups[k] = None
        else:
            clips[k] = e[3]
    # Groups: re-read raw (tag hashes, clip key) records.
    for k in list(groups):
        e = bl.set.lookup[k]
        base = bl.secs[0x9FD19C20][0] + e[2]
        _, secs = read_dat1_sections(bl.d[base:])
        ro, rz = secs[0x5025990D]
        default, = struct.unpack_from("<H", bl.d, base + ro + 8)
        ents = []
        if 0x51A11F85 not in secs:
            assert rz == 16, f"group {k:#x}: records without an entry section"
            groups[k] = (default, ents)
            continue
        eo, _ = secs[0x51A11F85]
        for r in range(ro + 16, ro + rz, 16):
            off, _, n, _, nv = struct.unpack_from("<IBBHB", bl.d, base + r)
            words = struct.unpack_from(f"<{2 * n + 2 + nv}I", bl.d, base + eo + off)
            assert words[2 * n] == 0xffffffff and words[2 * n + 1] == 0xffffffff
            variants = words[2 * n + 2:]
            ents.append(([(words[2 * i], words[2 * i + 1]) for i in range(n)], variants))
            for ck in variants:
                ce = bl.set.lookup[ck]
                assert ce[1] != 1, f"group {k:#x} member {ck:#x} is not a clip"
                clips[ck] = ce[3]
        groups[k] = (default, ents)
    headers = {k: clip_header(t, aid) for k, aid in sorted(clips.items())}

    os.makedirs(os.path.dirname(out), exist_ok=True)
    with open(out, "wb") as f:
        f.write(b"TSAG0001")
        f.write(struct.pack("<I", len(classes)))
        for b, blob in classes:
            f.write(struct.pack("<20I", *b))
            f.write(struct.pack("<I", len(blob)))
            f.write(blob)
        f.write(struct.pack("<I", len(headers) + len(groups) + len(subclasses) + len(missing)))
        for k, (flags, fps, dur, segs) in headers.items():
            f.write(struct.pack("<IIIffI", k, 0, flags, fps, dur, segs))
        for k, (default, ents) in groups.items():
            f.write(struct.pack("<IIII", k, 1, default, len(ents)))
            for tags, variants in ents:
                f.write(struct.pack("<I", len(tags)))
                for tk, tv in tags:
                    f.write(struct.pack("<II", tk, tv))
                f.write(struct.pack(f"<I{len(variants)}I", len(variants), *variants))
        for k in sorted(subclasses):
            f.write(struct.pack("<II", k, 2))
        for k in sorted(missing):
            f.write(struct.pack("<II", k, 3))
    print(f"{out}: {len(classes)} classes, {len(headers)} clips, {len(groups)} groups, {len(subclasses)} sub-classes, {len(missing)} missing")


if __name__ == "__main__":
    main()
