"""Root tracks of the clips in a hero's animsets, for the graph root velocity and root motion (MSM2 graph +0x54c and
0x28cbdd0; msm2::animgraph::Graph::RootVelocity / RootMotion, hosted by gta/plugin/src/msm2host/swing_anim_graph.cpp).

Usage: data/venv/bin/python anim/bake_root.py <peter|miles>

Every clip lookup entry (kind 0) of anim/graph_data.py's stack of the hero whose clip is extracted
(data/msm2/anim/<hero>) gets the clip's root motion relative to its start (assets/extract_anims.py root_trans,
root_rot): hero space, x = hero row 0, y up, z forward, one sample per clip frame.

Writes data/anim/graph/<hero>_root.tsr: "TSROOT02", u32 clip count, then per clip u32 lookup key, u32 frames,
frames x 3 f32 translation, frames x 4 f32 rotation (xyzw).
"""
import glob
import os
import struct
import sys

import numpy as np

sys.path.insert(0, os.path.dirname(__file__))
from animset_nodes import Blobs  # noqa: E402
from graph_data import STACKS  # noqa: E402

REPO = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..")


def main():
    hero = sys.argv[1]
    npz = {os.path.basename(p)[:-4]: p for p in glob.glob(os.path.join(REPO, "data/msm2/anim", hero, "*", "*.npz"))}
    out, missing = {}, 0
    for animset in STACKS[hero]:
        bl = Blobs(animset)
        for key, e in bl.set.lookup.items():
            if e[1] != 0 or key in out:
                continue
            name = bl.clip_names.get(e[3], "").removesuffix(".animclip")
            if name not in npz:
                missing += 1
                continue
            z = np.load(npz[name])
            out[key] = (z["root_trans"], z["root_rot"])
    path = os.path.join(REPO, f"data/anim/graph/{hero}_root.tsr")
    with open(path, "wb") as f:
        f.write(b"TSROOT02" + struct.pack("<I", len(out)))
        for key, (t, q) in sorted(out.items()):
            assert len(t) == len(q), f"clip {key:08x}: {len(t)} translations, {len(q)} rotations"
            f.write(struct.pack("<II", key, len(t)) + t.astype("<f4").tobytes() + q.astype("<f4").tobytes())
    print(f"{path}: {len(out)} clips, {missing} lookup clips not extracted")


if __name__ == "__main__":
    main()
