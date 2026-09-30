"""Bake the pose-layer variants of the MSM2 swing driver classes into GTA clips.

Usage: data/venv/bin/python anim/bake_swing.py [--check]

Evaluates the Web_Swing_RH_A / Web_Swing_LH_A node trees (anim/animset_nodes.py) the way the MSM2 graph does
(docs/anim.md section 5): 1-D blends nlerp their two active children, additive BiBlends apply b onto a as
q = nlerp(qa, qb * qa, w), t = ta + w tb, mirror nodes swap sides. Node 23 (main clip + ((bend + twist) + lean))
is baked over the main clip's frames with Swing_Time = Swing_Angle2 = frame / (frames - 1), on a Twist x Lean
grid at Bend = 0.5; the wiggle layer (Node 55, time-looped) is left out. LH variants are the mirror of the LH
class's Node 23. Output: data/anim/ycd/trevorswing@swingvar.ycd, clips web_swing_{rh,lh}_t<twist>_l<lean>.

--check compares off-grid exact evaluations with the barycentric blend of the baked grid (MSM2 local rotations).
"""
import glob
import os
import sys

import numpy as np

sys.path.insert(0, os.path.dirname(__file__))
import retarget  # noqa: E402
from animset_nodes import Blobs, parse, variables  # noqa: E402

TWISTS = (0.0, 0.5, 1.0)
LEANS = (0.0, 0.25, 0.5, 0.75, 1.0)
BEND = 0.5
BAKE_NODE = 0x3c2
DICT = "trevorswing@swingvar"


def qmul(a, b):
    ax, ay, az, aw = np.moveaxis(a, -1, 0)
    bx, by, bz, bw = np.moveaxis(b, -1, 0)
    return np.stack([aw * bx + ax * bw + ay * bz - az * by, aw * by - ax * bz + ay * bw + az * bx,
                     aw * bz + ax * by - ay * bx + az * bw, aw * bw - ax * bx - ay * by - az * bz], -1)


def nlerp(a, b, u):
    b = np.where(((a * b).sum(-1) < 0)[..., None], -b, b)
    q = (1 - u) * a + u * b
    return q / np.linalg.norm(q, axis=-1, keepdims=True)


class Pose:
    """Local transforms for every MSM2 skeleton joint; additive poses hold deltas (identity where untouched)."""

    def __init__(self, q, t):
        self.q, self.t = q, t


class Graph:
    def __init__(self, bl, cls, sk):
        self.sk = sk
        b, blob = bl.blob(cls)
        self.nodes = parse(bl, blob, b[7])
        starts = sorted(self.nodes)
        self.binding = {}
        for h, _, fields in variables(blob, b[7], b[6]):
            for f in fields:
                k = max(s for s in starts if s <= f)
                self.binding[(k, (f - k) * 4)] = bl.label(h).removeprefix("name ")
        self.clips = {}

    def clip(self, label):
        name = label.removeprefix("clip ").removesuffix(".animclip")
        if name not in self.clips:
            path, = glob.glob(os.path.join(retarget.CLIPS, "*", name + ".npz"))
            z = np.load(path)
            additive = bool(int(z["flags"]) & 0x40)
            f, j = len(z["rot"]), len(self.sk.names)
            q = np.tile([0.0, 0, 0, 1], (f, j, 1)) if additive else np.repeat(self.sk.q0[None], f, 0)
            t = np.zeros((f, j, 3)) if additive else np.repeat(self.sk.t0[None], f, 0)
            for k, n in enumerate(z["joint_names"]):
                if n in self.sk.idx:
                    q[:, self.sk.idx[n]] = z["rot"][:, k]
                    t[:, self.sk.idx[n]] = z["trans"][:, k]
            self.clips[name] = (q, t, z)
        return self.clips[name]

    def sample(self, label, phase):
        q, t, _ = self.clip(label)
        x = phase * (len(q) - 1)
        i = min(int(x), len(q) - 2)
        u = x - i
        return Pose(nlerp(q[i], q[i + 1], u), (1 - u) * t[i] + u * t[i + 1])

    def eval(self, k, var):
        n = self.nodes[k]
        if n["type"] == 1:
            return self.sample(n["clip"], var[self.binding.get((k, 8), "Swing_Time")])
        if n["type"] == 2:
            assert n["mode"] == "additive", n
            a, b, w = self.eval(n["a"], var), self.eval(n["b"], var), n["w"]
            return Pose(nlerp(a.q, qmul(b.q, a.q), w), a.t + w * b.t)
        if n["type"] == 5:
            x = var[self.binding[(k, 0x30)]]
            r = n["ranges"]
            pos = [r[0][0]] + [hi for _, hi in r[:-1]]
            i = max(j for j in range(len(pos) - 1) if pos[j] < pos[j + 1] and (pos[j] <= x or j == 0))
            u = min(max((x - pos[i]) / (pos[i + 1] - pos[i]), 0.0), 1.0)
            a, b = self.eval(n["children"][i], var), self.eval(n["children"][i + 1], var)
            return Pose(nlerp(a.q, b.q, u), (1 - u) * a.t + u * b.t)
        if n["type"] == 10:
            return mirror(self.sk, self.eval(n["child"], var))
        raise ValueError(n)


def mirror(sk, p):
    mi = retarget.mirror_index(sk)
    q = p.q[mi] * [1, -1, -1, 1]
    t = p.t[mi] * [-1, 1, 1]
    return Pose(q, t)


def bake(g, twist, lean):
    _, _, main = g.clip(g.nodes[0x9c]["clip"])
    f = len(main["rot"])
    q = np.empty((f, len(g.sk.names), 4))
    t = np.empty((f, len(g.sk.names), 3))
    for i in range(f):
        p = i / (f - 1)
        pose = g.eval(BAKE_NODE, {"Swing_Time": p, "Swing_Angle2": p, "Twist": twist, "Bend": BEND, "Lean": lean})
        q[i], t[i] = pose.q, pose.t
    return {"rot": q, "trans": t, "joint_names": np.array(g.sk.names), "fps": main["fps"],
            "root_rot": main["root_rot"], "root_trans": main["root_trans"]}


def tag(v):
    return f"{round(v * 100):d}"


def check(g):
    """Largest local rotation difference (deg, over joints and frames) between the exact tree and the barycentric
    blend of the three grid variants around each off-grid (twist, lean) point."""
    grid = {(tw, le): bake(g, tw, le)["rot"] for tw in TWISTS for le in LEANS}
    worst = 0.0
    for tw, le in ((0.25, 0.125), (0.3, 0.2), (0.4, 0.6), (0.1, 0.9), (0.75, 0.35)):
        exact = bake(g, tw, le)["rot"]
        i = min(int(tw * (len(TWISTS) - 1)), len(TWISTS) - 2)
        j = min(int(le * (len(LEANS) - 1)), len(LEANS) - 2)
        u = tw * (len(TWISTS) - 1) - i
        v = le * (len(LEANS) - 1) - j
        corners = [(TWISTS[i], LEANS[j]), (TWISTS[i + 1], LEANS[j]), (TWISTS[i], LEANS[j + 1]),
                   (TWISTS[i + 1], LEANS[j + 1])]
        if u + v <= 1:
            tri, w = corners[:3], (1 - u - v, u, v)
        else:
            tri, w = corners[1:], (1 - v, 1 - u, u + v - 1)
        ref = grid[tri[0]]
        acc = np.zeros_like(ref)
        for c, wc in zip(tri, w):
            qc = grid[c]
            acc += wc * np.where(((qc * ref).sum(-1) < 0)[..., None], -qc, qc)
        acc /= np.linalg.norm(acc, axis=-1, keepdims=True)
        d = np.degrees(2 * np.arccos(np.clip(np.abs((acc * exact).sum(-1)), 0, 1))).max()
        print(f"twist {tw} lean {le}: barycentric blend vs exact max {d:.2f} deg")
        worst = max(worst, d)
    return worst


def main():
    rt = retarget.Retargeter()
    bl = Blobs("peter")
    rh, lh = Graph(bl, "Web_Swing_RH_A", rt.src), Graph(bl, "Web_Swing_LH_A", rt.src)
    if "--check" in sys.argv:
        check(rh)
        return
    neutral = bake(rh, 0.5, 0.5)
    ref_q, _, _ = rh.clip(rh.nodes[0x9c]["clip"])
    d = np.degrees(2 * np.arccos(np.clip(np.abs((neutral["rot"] * ref_q).sum(-1)), 0, 1))).max()
    print(f"neutral variant (twist 0.5, lean 0.5) vs web_swing_rh_a: max {d:.4f} deg")
    clips = []
    for tw in TWISTS:
        for le in LEANS:
            for hand, g, mir in (("rh", rh, False), ("lh", lh, True)):
                name = f"web_swing_{hand}_t{tag(tw)}_l{tag(le)}"
                clips.append((name, bake(g, tw, le), f"{hand}_a twist {tw} lean {le}", mir))
    retarget.build(rt, DICT, clips)


if __name__ == "__main__":
    main()
