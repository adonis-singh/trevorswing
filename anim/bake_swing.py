"""Bake MSM2 swing driver classes (node trees from anim/animset_nodes.py) into GTA clips on variable grids.

Usage: data/venv/bin/python anim/bake_swing.py [dict ...] [--check]

The tree is evaluated the way the MSM2 graph does (docs/anim.md section 5, port/animgraph/graph.cpp): 1-D blends
lerp the first child whose [lo, hi) range holds the input with the next one when its range holds it too, lerp
BiBlends lerp, additive BiBlends apply b onto a as q = nlerp(qa, qb * qa, w), t = ta + w tb (combine-additive ones
with w = 1), mirror nodes swap
sides, random selects take their first child, clip groups pick the member whose tags match. Bound clips take their phase from the variable, unbound clips run
on the class's time (the duration source follows the BiBlend duration byte). Each grid point becomes one clip
over the duration source's frames, retargeted with anim/retarget.py.

Dictionaries (data/anim/ycd/<dict>.ycd):
  trevorswing@swingvar  Web_Swing_{RH,LH}_A Node 23 (no wiggle), Swing_Time = Swing_Angle2 = frame phase, Bend 0.5:
                        web_swing_{rh,lh}_t<Twist%>_l<Lean%>
  trevorswing@intro     Web_Swing_Intro_{2LH,2RH} per kFallMode, Twist 0.5:
                        web_swing_intro_{2lh,2rh}_<mode>_a<Swing_Angle%>_l<Lean%>
  trevorswing@flop      Web_Swing_Intro_Flop_{2LH,2RH}, Pitch_Offset 0.5:
                        web_swing_flop_{2lh,2rh}_f<Flop%>_l<Lean%> (f49 = the left side of the step at 0.5)

--check compares off-grid exact evaluations of Web_Swing_RH_A with the barycentric blend of the baked grid.
"""
import glob
import os
import sys

import numpy as np

sys.path.insert(0, os.path.dirname(__file__))
import retarget  # noqa: E402
from animset_nodes import HEROES, Blobs, parse, variables  # noqa: E402

LEANS = (0.0, 0.25, 0.5, 0.75, 1.0)
TWISTS = (0.0, 0.5, 1.0)
ANGLES = (0.0, 0.5, 1.0)
FLOPS = (0.0, 0.499, 0.5, 1.0)
FALL_MODES = {"airpose": "kFallModeAirPose", "skydive": "kFallModeSkydive", "fastfall": "kFallModeFastFall"}
SWING_ROOT = 0x3c2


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

    def __init__(self, q, t, additive):
        self.q, self.t, self.additive = q, t, additive


class Graph:
    def __init__(self, bl, cls, sk, tags=()):
        self.bl, self.sk, self.tags = bl, sk, set(tags)
        b, blob = bl.blob(cls)
        self.nodes = parse(bl, blob, b[5])
        starts = sorted(self.nodes)
        self.binding = {}
        for h, _, fields in variables(blob, b[7], b[6]):
            for f in fields:
                k = max(s for s in starts if s <= f)
                self.binding[(k, (f - k) * 4)] = bl.label(h).removeprefix("name ")
        self.root = b[4] // 4  # class record word 4: root node byte offset (some classes hold unreferenced nodes)
        assert self.root in self.nodes, (cls, b[4])
        self.clips = {}

    def members(self, group):
        return [clip for tags, clip in self.bl.group(group) if {f"{k}={v}" for k, v in tags} <= self.tags]

    def resolve(self, label):
        if label.startswith("class "):
            label, = self.members(label.removeprefix("class "))
        return label.removeprefix("clip ").removesuffix(".animclip")

    def clip(self, label):
        name = self.resolve(label)
        if name not in self.clips:
            paths = glob.glob(os.path.join(retarget.CLIPS, "*", name + ".npz"))
            assert len(paths) == 1, f"clip {name}: {len(paths)} exported (assets/extract_anims.py)"
            path, = paths
            with np.load(path) as f:  # read now: an open NpzFile holds a file descriptor until a GC cycle
                z = {k: f[k] for k in f.files}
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

    def duration_clip(self, k, var):
        """The clip whose timeline the node follows (BiBlend duration byte: 2 = branch A, 3 = branch B; a 1-D blend
        its heavier active child; a select its selected child)."""
        n = self.nodes[k]
        if n["type"] == 1:
            return self.clip(n["clip"])
        if n["type"] == 2:
            return self.duration_clip(n["a"] if n["sync"] == 2 else n["b"], var)
        if n["type"] == 5:
            return self.duration_clip(max(self.blend1d(k, var), key=lambda cw: cw[1])[0], var)
        if n["type"] == 7:
            return self.duration_clip(n["children"][0], var)
        if n["type"] == 9:
            return self.duration_clip(self.selected(k, var), var)
        return self.duration_clip(n["child"], var)

    def blend1d(self, k, var):
        """A 1-D blend's active children and weights: the first range holding its input (clamped to the ranges), and
        the next one if it overlaps there (0x28dc4e0)."""
        n = self.nodes[k]
        b = self.binding.get((k, 0x30))
        lo, hi = zip(*n["ranges"])
        x = min(hi[-1] - 1e-5, max(lo[0], var[b] if b else 0.0))
        i = next(j for j in range(len(lo)) if lo[j] <= x < hi[j])
        if i + 1 == len(lo) or not lo[i + 1] <= x < hi[i + 1]:
            return [(n["children"][i], 1.0)]
        u = (x - lo[i + 1]) / (hi[i] - lo[i + 1])
        return [(n["children"][i], 1 - u), (n["children"][i + 1], u)]

    def selected(self, k, var):
        """A select node's child: its bound index variable (0 when unbound) clamped to the children (0x28dd240)."""
        n = self.nodes[k]
        b = self.binding.get((k, 0x2c))
        return n["children"][min(max(int(var[b]) if b else 0, 0), len(n["children"]) - 1)]

    def sample(self, label, phase):
        q, t, z = self.clip(label)
        x = phase * (len(q) - 1)
        i = min(int(x), len(q) - 2)
        u = x - i
        return Pose(nlerp(q[i], q[i + 1], u), (1 - u) * t[i] + u * t[i + 1], bool(int(z["flags"]) & 0x40))

    def eval(self, k, var):
        n = self.nodes[k]
        if n["type"] == 1:
            b = self.binding.get((k, 8))
            return self.sample(n["clip"], var[b] if b else var["time"])
        if n["type"] == 2:
            a, b, w = self.eval(n["a"], var), self.eval(n["b"], var), n["w"]
            if n["mode"] == "lerp":
                return Pose(nlerp(a.q, b.q, w), (1 - w) * a.t + w * b.t, a.additive)
            if n["mode"] == "combine-additive":  # b at weight 1 whatever w (graph.cpp NodeEvents' op 3 weights)
                w = 1.0
            else:
                assert n["mode"] == "additive", n
            return Pose(nlerp(a.q, qmul(b.q, a.q), w), a.t + w * b.t, a.additive)
        if n["type"] == 5:
            kids = self.blend1d(k, var)
            if len(kids) == 1:
                return self.eval(kids[0][0], var)
            (ka, _), (kb, u) = kids
            a, b = self.eval(ka, var), self.eval(kb, var)
            return Pose(nlerp(a.q, b.q, u), (1 - u) * a.t + u * b.t, a.additive)
        if n["type"] == 9:
            return self.eval(self.selected(k, var), var)
        if n["type"] == 7:  # random select: the first child (the engine picks one per instance)
            return self.eval(n["children"][0], var)
        if n["type"] == 10:
            return mirror(self.sk, self.eval(n["child"], var))
        raise ValueError(n)


# The mirror op 0x2924080 (axis 0, every mirror node of the hero animsets): per variant of the model's mirror table,
# the quaternion's (x, y, z, w) components taken in this order with these signs, and the translation's signs
# (kMirrorMasks .data 0x149efcc70: a vpshufb shuffle, then xor sign masks on the rotation and translation). Its last
# argument picks the table half: rows 0..11 for a pose, rows 12..23 for an additive pose (identity deltas stay
# identity). Both checked against the port's native pose (Web_Swing_Release_High's mirror, Web_Swing_Kick_2RH_A's
# mirrored lean: every joint within 0.5 deg).
MIRROR_VARIANTS = (
    (((0, 1, 2, 3), (1, 1, 1, 1), (-1, -1, -1)),   # limbs: the same local rotation, translation negated
     ((3, 2, 1, 0), (1, 1, -1, -1), (-1, -1, -1)),
     ((3, 2, 1, 0), (1, -1, 1, -1), (-1, 1, 1)),   # upleg, clavicle: (w, -z, y, -x)
     ((0, 1, 2, 3), (-1, 1, 1, -1), (-1, 1, 1))),  # centre joints: reflected in the YZ plane
    (((0, 1, 2, 3), (1, 1, 1, 1), (-1, -1, -1)),
     ((0, 1, 2, 3), (-1, 1, 1, -1), (-1, 1, 1)),
     ((0, 1, 2, 3), (1, -1, -1, 1), (-1, 1, 1)),
     ((0, 1, 2, 3), (-1, 1, 1, -1), (-1, 1, 1))),
)


def mirror(sk, p):
    """A mirror node: each pair (A, variant, B) of the model's mirror table takes the other joint's transform through
    the variant (A == B: its own)."""
    q, t = p.q.copy(), p.t.copy()
    for a, v, b in sk.mirror:
        order, qs, ts = MIRROR_VARIANTS[p.additive][v]
        q[a], q[b] = p.q[b][list(order)] * qs, p.q[a][list(order)] * qs
        t[a], t[b] = p.t[b] * ts, p.t[a] * ts
    return Pose(q, t, p.additive)


def bake(g, node, var):
    """Evaluates node over the frames of its duration clip; phase-bound variables named 'phase' follow the frame."""
    _, _, src = g.duration_clip(node, {k: 0.0 if x == "phase" else x for k, x in var.items()})
    f = len(src["rot"])
    q = np.empty((f, len(g.sk.names), 4))
    t = np.empty((f, len(g.sk.names), 3))
    for i in range(f):
        p = i / (f - 1)
        v = {k: (p if x == "phase" else x) for k, x in var.items()}
        v["time"] = p
        pose = g.eval(node, v)
        q[i], t[i] = pose.q, pose.t
    return {"rot": q, "trans": t, "joint_names": np.array(g.sk.names), "fps": src["fps"],
            "root_rot": src["root_rot"], "root_trans": src["root_trans"]}


def pct(v):
    return f"{int(v * 100):d}"


def swing_var(twist, lean):
    return {"Swing_Time": "phase", "Swing_Angle2": "phase", "Twist": twist, "Bend": 0.5, "Lean": lean}


def dict_swingvar(bl, sk):
    out = []
    for hand, cls, mir in (("rh", "Web_Swing_RH_A", False), ("lh", "Web_Swing_LH_A", True)):
        g = Graph(bl, cls, sk)
        for tw in TWISTS:
            for le in LEANS:
                out.append((f"web_swing_{hand}_t{pct(tw)}_l{pct(le)}", bake(g, SWING_ROOT, swing_var(tw, le)),
                            f"{cls} Node 23 twist {tw} lean {le}", mir))
    return out


def dict_intro(bl, sk):
    out = []
    for hand in ("2lh", "2rh"):
        cls = f"Web_Swing_Intro_{hand.upper()}"
        for mode, tag in FALL_MODES.items():
            g = Graph(bl, cls, sk, {f"kFallMode={tag}"})
            for a in ANGLES:
                if a == 1.0 and not g.members(f"Web_Swing_Intro_Fwd_U090_{hand.upper()}_Group"):
                    print(f"skip {cls} {mode} angle 1: Web_Swing_Intro_Fwd_U090_{hand.upper()}_Group has no {tag} clip")
                    continue
                for le in LEANS:
                    var = {"Swing_Angle": a, "Twist": 0.5, "Lean": le}
                    out.append((f"web_swing_intro_{hand}_{mode}_a{pct(a)}_l{pct(le)}", bake(g, g.root, var),
                                f"{cls} {mode} angle {a} lean {le}", False))
    return out


def dict_flop(bl, sk):
    out = []
    for hand in ("2lh", "2rh"):
        cls = f"Web_Swing_Intro_Flop_{hand.upper()}"
        g = Graph(bl, cls, sk)
        for fl in FLOPS:
            for le in LEANS:
                var = {"Flop": fl, "Pitch_Offset": 0.5, "Lean": le}
                out.append((f"web_swing_flop_{hand}_f{pct(fl)}_l{pct(le)}", bake(g, g.root, var),
                            f"{cls} flop {fl} lean {le}", False))
    return out


DICTS = {"trevorswing@swingvar": dict_swingvar, "trevorswing@intro": dict_intro, "trevorswing@flop": dict_flop}


def check(g):
    """Largest local rotation difference (deg, over joints and frames) between the exact tree and the barycentric
    blend of the three grid variants around each off-grid (twist, lean) point."""
    grid = {(tw, le): bake(g, SWING_ROOT, swing_var(tw, le))["rot"] for tw in TWISTS for le in LEANS}
    for tw, le in ((0.25, 0.125), (0.3, 0.2), (0.4, 0.6), (0.1, 0.9), (0.75, 0.35)):
        exact = bake(g, SWING_ROOT, swing_var(tw, le))["rot"]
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


def main():
    rt = retarget.Retargeter()
    bl = Blobs(HEROES["peter"][0])
    if "--check" in sys.argv:
        check(Graph(bl, "Web_Swing_RH_A", rt.src))
        return
    g = Graph(bl, "Web_Swing_RH_A", rt.src)
    neutral = bake(g, SWING_ROOT, swing_var(0.5, 0.5))
    ref_q, _, _ = g.clip(g.nodes[0x9c]["clip"])
    d = np.degrees(2 * np.arccos(np.clip(np.abs((neutral["rot"] * ref_q).sum(-1)), 0, 1))).max()
    print(f"neutral swing variant (twist 0.5, lean 0.5) vs web_swing_rh_a: max {d:.4f} deg")
    for name in [a for a in sys.argv[1:] if not a.startswith("--")] or DICTS:
        retarget.build(rt, name, DICTS[name](bl, rt.src))


if __name__ == "__main__":
    main()
