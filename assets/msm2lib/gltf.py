"""Minimal glTF 2.0 binary (.glb) writer: skeleton nodes + skin + one animation, no meshes.

MSM2 and glTF are both Y-up meters; MSM2 quaternions are standard xyzw (model.quat_to_mat is the transpose
of the column-vector matrix because MSM2 matrices are row-vector). A row-vector matrix stored row-major is
the column-major storage of the column-vector matrix, so inverse binds are written as-is.
"""
import json
import struct

import numpy as np

FLOAT, ARRAY_BUFFER = 5126, 34962


class _Bin:
    def __init__(self):
        self.blob = bytearray()
        self.views, self.accessors = [], []

    def add(self, arr, type_, minmax=False):
        arr = np.ascontiguousarray(arr, np.float32)
        while len(self.blob) % 4:
            self.blob.append(0)
        self.views.append({"buffer": 0, "byteOffset": len(self.blob), "byteLength": arr.nbytes})
        self.blob += arr.tobytes()
        acc = {"bufferView": len(self.views) - 1, "componentType": FLOAT, "count": int(arr.shape[0]), "type": type_}
        if minmax:
            flat = arr.reshape(arr.shape[0], -1)
            acc["min"] = flat.min(0).tolist()
            acc["max"] = flat.max(0).tolist()
        self.accessors.append(acc)
        return len(self.accessors) - 1


def write_glb(path, skeleton, clip_name, fps, scale, rot, trans, joint_map, root_rot, root_trans, extras):
    """skeleton: model.Skeleton; scale/rot/trans: (F, Jc, 3|4) clip-local transforms; joint_map[c] = skeleton
    index for clip joint c or -1 (unmapped joints are skipped); root_rot/root_trans: (F, 4|3) root motion,
    animated on node "root_motion" (the last node), the parent of the skeleton roots."""
    b = _Bin()
    n = len(skeleton.names)
    nodes = []
    for i in range(n):
        nodes.append({"name": skeleton.names[i], "translation": skeleton.trans[i].tolist(),
                      "rotation": skeleton.rot[i].tolist(), "scale": skeleton.scale[i].tolist()})
    for i, p in enumerate(skeleton.parents):
        if p >= 0:
            nodes[p].setdefault("children", []).append(i)
    roots = [i for i, p in enumerate(skeleton.parents) if p < 0]
    nodes.append({"name": "root_motion", "children": roots})
    ibm = b.add(skeleton.inv_bind.reshape(n, 16), "MAT4")
    frames = scale.shape[0]
    times = b.add(np.arange(frames, dtype=np.float32) / fps, "SCALAR", minmax=True)
    samplers, channels = [], []
    for path_, data, t in (("translation", root_trans, "VEC3"), ("rotation", root_rot, "VEC4")):
        samplers.append({"input": times, "output": b.add(data, t), "interpolation": "LINEAR"})
        channels.append({"sampler": len(samplers) - 1, "target": {"node": n, "path": path_}})
    for c, j in enumerate(joint_map):
        if j < 0:
            continue
        for path_, data, t in (("translation", trans[:, c], "VEC3"), ("rotation", rot[:, c], "VEC4"),
                               ("scale", scale[:, c], "VEC3")):
            samplers.append({"input": times, "output": b.add(data, t), "interpolation": "LINEAR"})
            channels.append({"sampler": len(samplers) - 1, "target": {"node": int(j), "path": path_}})
    while len(b.blob) % 4:
        b.blob.append(0)
    doc = {
        "asset": {"version": "2.0", "generator": "trevorswing assets/msm2lib/gltf.py"},
        "scene": 0, "scenes": [{"nodes": [n]}], "nodes": nodes,
        "skins": [{"joints": list(range(n)), "inverseBindMatrices": ibm, "skeleton": roots[0]}],
        "animations": [{"name": clip_name, "samplers": samplers, "channels": channels, "extras": extras}],
        "buffers": [{"byteLength": len(b.blob)}], "bufferViews": b.views, "accessors": b.accessors,
    }
    js = json.dumps(doc, separators=(",", ":")).encode()
    js += b" " * (-len(js) % 4)
    with open(path, "wb") as f:
        f.write(struct.pack("<III", 0x46546C67, 2, 12 + 8 + len(js) + 8 + len(b.blob)))
        f.write(struct.pack("<II", len(js), 0x4E4F534A) + js)
        f.write(struct.pack("<II", len(b.blob), 0x004E4942) + bytes(b.blob))
