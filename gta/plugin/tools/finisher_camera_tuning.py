#!/usr/bin/env python3
"""The finisher camera clips of Peter's kill moves, from the install alone (msm2host/anim_camera.h).

  finisher_camera_tuning.py <out.tsv>        e.g. data/gta/tuning/finisher_cameras.tsv

Needs the install (assets/msm2lib via anim/graph_data.py) and data/msm2/asset_list.txt (the install's path list, tools/msm2). One line per
Kill_* graph class of Peter's animsets that has camera clips: <driver CRC32 hex> TAB <class name> TAB <camera clip path> ... The camera clips of a
move are the hero clip's neighbours in its folder: <hero clip stem with or without _spiderman>_cam*.animclip (docs/re/finisher-feel.md sections 9 and 12).
"""
import re
import struct
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[3]
sys.path.insert(0, str(ROOT / "assets"))
sys.path.insert(0, str(ROOT / "anim"))
import graph_data as gd  # noqa: E402
from animset_nodes import Blobs  # noqa: E402
from msm2lib.core import crc32_name  # noqa: E402


def main(out):
    ids = {}
    for line in open(ROOT / "data" / "msm2" / "asset_list.txt"):
        p = line.rstrip("\n").split("\t")
        if len(p) >= 3 and p[1] == "animclip":
            ids[int(p[2], 16)] = p[0].replace("\\", "/")
    paths = set(ids.values())
    stack = [Blobs(a) for a in gd.animsets("peter", gd.TocIndex())]

    def lookup(k):
        for bl in stack:
            e = bl.set.lookup.get(k)
            if e is not None:
                return bl, e
        return None, None

    rows = {}
    for bl in stack:
        for name, (b, _) in bl.by_name.items():
            if not re.match(r"(?i)kill_", name):
                continue
            _, blob = bl.blob(name)
            cams = []
            for o, typ in gd.node_types(blob, b[5]):
                if typ != 1:
                    continue
                k = struct.unpack_from("<I", blob, o + 0x2c)[0]
                bl2, e = lookup(k)
                if e is None:
                    continue
                keys = [k]
                if e[1] == 1:
                    keys = []
                    for _t, variants, _a, _b, _c in gd.group_record(bl2, k, e)[1]:
                        keys += variants
                for ck in keys:
                    m = re.match(r"(.*/[^/]*?)(_spiderman)?\.animclip$", ids.get(lookup(ck)[1][3], ""))
                    if m:  # the stem with and without `_spiderman` (kill_v23_spiderman_cam1 keeps it)
                        stems = (m.group(1) + "_cam", m.group(1) + (m.group(2) or "") + "_cam")
                        cams += sorted(p for p in paths if p.startswith(stems) and p.endswith(".animclip") and p not in cams)
            if cams:
                rows[name] = cams
    with open(out, "w") as f:
        for name in sorted(rows):
            f.write("\t".join(["%08x" % crc32_name(name), name] + rows[name]) + "\n")
    print(len(rows), "moves with camera clips ->", out)


if __name__ == "__main__":
    main(sys.argv[1])
