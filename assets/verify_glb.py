"""Check exported .glb clips against the decoder: import them in headless Blender and compare evaluated
world-space bone heads with numpy forward kinematics (plus root motion) of the same clip frames.

Usage: python assets/verify_glb.py <hero> <clip.glb> [...]
Blender converts glTF Y-up to Z-up: blender (x, y, z) = glTF (x, -z, y).
"""
import json
import os
import subprocess
import sys

import numpy as np

sys.path.insert(0, os.path.dirname(__file__))
from extract_anims import HEROES, world_positions
from msm2lib.core import extract_by_name
from msm2lib.model import Skeleton, quat_to_mat

hero, clips = sys.argv[1], sys.argv[2:]
sk = Skeleton(extract_by_name(HEROES[hero][1]))
hi = {int(h): i for i, h in enumerate(sk.hashes)}
out = os.path.join(os.path.dirname(__file__), "..", "data", "msm2", "anim", "blender_check.json")
fps = {float(np.load(p[:-4] + ".npz")["fps"]) for p in clips}
assert len(fps) == 1, fps
subprocess.run(["blender", "-b", "--factory-startup", "--python",
                os.path.join(os.path.dirname(__file__), "blender_check.py"), "--", out, str(int(fps.pop())), *clips],
               check=True, capture_output=True)
res = json.load(open(out))
for path in clips:
    r = res[path]
    z = np.load(path[:-4] + ".npz")
    jm = np.array([hi.get(int(h), -1) for h in z["joint_hashes"]])
    frames = z["scale"].shape[0]
    errs = []
    for f, heads in r["samples"].items():
        f = int(f)
        pos = world_positions(sk, jm, z["scale"], z["rot"], z["trans"], f)
        pos = pos @ quat_to_mat(z["root_rot"][f]) + z["root_trans"][f]
        b = np.array([heads[n] for n in sk.names])
        errs.append(np.abs(np.stack([b[:, 0], b[:, 2], -b[:, 1]], 1) - pos).max())
    print(f"{os.path.basename(path)}: bones={r['bones']}/{len(sk.names)} blender frames={r['frame_range']} "
          f"clip frames={frames} root end={z['root_trans'][-1].round(2)} max_head_err={max(errs):.2e} m "
          f"over {len(errs)} frames; objects {r['objects']}")
