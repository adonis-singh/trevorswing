"""Root tracks of the clips in a hero's animsets, for the graph root velocity and root motion (MSM2 graph +0x54c and
0x28cbdd0; msm2::animgraph::Graph::RootVelocity / RootMotion, hosted by gta/plugin/src/msm2host/swing_anim_graph.cpp).

Usage: data/venv/bin/python anim/bake_root.py <peter|miles>

Every clip lookup entry (kind 0) of anim/graph_data.py's stack of the hero gets the clip's root motion relative to
its start, decoded from the animclip (msm2lib AnimClip.root_motion, 0x28b9150): hero space, x = hero row 0, y up,
z forward, one sample per root record (frame count, +1 for loop clips); in-place clips get identity per stream frame.

Writes data/anim/graph/<hero>_root.tsr: "TSROOT02", u32 clip count, then per clip u32 lookup key, u32 frames,
frames x 3 f32 translation, frames x 4 f32 rotation (xyzw).
"""
import os
import struct
import sys

import numpy as np

sys.path.insert(0, os.path.dirname(__file__))
from animset_nodes import Blobs  # noqa: E402
from graph_data import STACKS  # noqa: E402
from msm2lib.animclip import AnimClip  # noqa: E402
from msm2lib.core import crc64_path, dag, extract_by_name  # noqa: E402

REPO = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..")


def main():
    hero = sys.argv[1]
    d = dag()
    out = {}
    for animset in STACKS[hero]:
        paths = {crc64_path(d.names[j]): d.names[j] for j in d.dependencies(d.index_of(animset))}
        for key, e in Blobs(animset).set.lookup.items():
            if e[1] != 0 or key in out:
                continue
            c = AnimClip(extract_by_name(paths[e[3]]))
            motion = c.root_motion()
            if motion is None:
                out[key] = (np.zeros((c.stream_frames, 3)), np.tile([0.0, 0.0, 0.0, 1.0], (c.stream_frames, 1)))
            else:
                out[key] = (motion[1], motion[0])
    path = os.path.join(REPO, f"data/anim/graph/{hero}_root.tsr")
    with open(path, "wb") as f:
        f.write(b"TSROOT02" + struct.pack("<I", len(out)))
        for key, (t, q) in sorted(out.items()):
            f.write(struct.pack("<II", key, len(t)) + t.astype("<f4").tobytes() + q.astype("<f4").tobytes())
    print(f"{path}: {len(out)} clips")


if __name__ == "__main__":
    main()
