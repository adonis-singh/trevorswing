"""List every named MSM2 asset (dag/dagstr) with its toc location; write data/msm2/asset_list.txt.

Usage:
  python assets/list_assets.py                 # write the full list
  python assets/list_assets.py REGEX [REGEX..] # search (case-insensitive, all regexes must match)
"""
import os
import re
import sys

import numpy as np

sys.path.insert(0, os.path.dirname(__file__))
from msm2lib.core import crc64_path, dag, toc

OUT = os.path.join(os.path.dirname(__file__), "..", "data", "msm2", "asset_list.txt")


def build():
    d, t = dag(), toc()
    ids = np.array([crc64_path(n) for n in d.names], dtype=np.uint64)
    order = np.argsort(t.ids, kind="stable")
    sorted_ids = t.ids[order]
    lines = []
    missing = 0
    for i, name in enumerate(d.names):
        lo = np.searchsorted(sorted_ids, ids[i], "left")
        hi = np.searchsorted(sorted_ids, ids[i], "right")
        locs = []
        for j in order[lo:hi]:
            e = t.sizes[j]
            locs.append(f"{t.archive_names[int(e['archive'])]}@{int(e['offset'])}+{int(e['size'])}")
        if not locs:
            missing += 1
        lines.append(f"{name}\t{d.type_name(i)}\t{int(ids[i]):016X}\t{' '.join(locs) or '-'}")
    os.makedirs(os.path.dirname(OUT), exist_ok=True)
    with open(OUT, "w") as f:
        f.write("# path\ttype\tasset_id\tarchive@offset+size (one per toc span)\n")
        f.write("\n".join(lines) + "\n")
    named = set(ids.tolist())
    unnamed = sum(1 for x in np.unique(t.ids).tolist() if x not in named)
    print(f"dag names: {len(d.names)}; not in toc: {missing}; toc entries: {len(t.ids)}; "
          f"unique toc ids without a dag name: {unnamed}")
    print(f"wrote {os.path.abspath(OUT)}")


def search(patterns):
    rx = [re.compile(p, re.I) for p in patterns]
    with open(OUT) as f:
        for line in f:
            if all(r.search(line) for r in rx):
                sys.stdout.write(line)


if __name__ == "__main__":
    if len(sys.argv) > 1:
        search(sys.argv[1:])
    else:
        build()
