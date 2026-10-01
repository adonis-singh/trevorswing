"""Root translation tracks of the clips in Peter's animsets, for the graph root velocity (MSM2 graph +0x54c,
msm2::animgraph::Graph::RootVelocity, hosted by gta/plugin/src/msm2host/swing_anim_graph.cpp).

Usage: data/venv/bin/python anim/bake_root.py

Every clip lookup entry (kind 0) of anim/graph_data.py's Peter stack whose clip is extracted (data/msm2/anim/peter)
gets the clip's root_trans: hero space, x = hero row 0, y up, z forward, one sample per clip frame.

Writes data/anim/graph/peter_root.tsr: "TSROOT01", u32 clip count, then per clip u32 lookup key, u32 frames,
frames x 3 f32.
"""
import glob
import os
import struct
import sys

import numpy as np

sys.path.insert(0, os.path.dirname(__file__))
import retarget  # noqa: E402
from animset_nodes import Blobs  # noqa: E402
from graph_data import STACKS  # noqa: E402

REPO = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..")


def main():
    npz = {os.path.basename(p)[:-4]: p for p in glob.glob(os.path.join(retarget.CLIPS, "*", "*.npz"))}
    out, missing = {}, 0
    for animset in STACKS["peter"]:
        bl = Blobs(animset)
        for key, e in bl.set.lookup.items():
            if e[1] != 0 or key in out:
                continue
            name = bl.clip_names.get(e[3], "").removesuffix(".animclip")
            if name not in npz:
                missing += 1
                continue
            out[key] = np.load(npz[name])["root_trans"]
    path = os.path.join(REPO, "data/anim/graph/peter_root.tsr")
    with open(path, "wb") as f:
        f.write(b"TSROOT01" + struct.pack("<I", len(out)))
        for key, t in sorted(out.items()):
            f.write(struct.pack("<II", key, len(t)) + t.astype("<f4").tobytes())
    print(f"{path}: {len(out)} clips, {missing} lookup clips not extracted")


if __name__ == "__main__":
    main()
