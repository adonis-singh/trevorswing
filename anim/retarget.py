"""Retarget MSM2 hero clips (peter_spiderman, Y up; or the GTA peds' enemy's, SOURCES) onto the GTA V ped skeleton (player_two, Z up) as .ycd dictionaries.

Usage: data/venv/bin/python anim/retarget.py [dict ...]      (default: every dictionary in DICTS)

Method (per mapped bone, see anim/bonemap.tsv and docs/anim.md):
  1. Source FK: clip local transforms (bind for joints the clip lacks) -> world rotations/positions in MSM2 character
     space, converted to GTA ped space with M. LH clips mirror the RH source (swap LF_/RT_, conjugate by S).
  2. Target rest: player_two bind with SKEL_ROOT rotation set to identity (the ped faces +Y, as stock clips pose it).
  3. Rest alignment: Q rotates each target rest bone so it points like its source rest bone (aim, optional side
     vector); bones without an aim inherit the parent's Q.
  4. Transfer: target world rotation = source world rotation * (source rest)^-1 * Q * target rest; locals follow.
  5. SKEL_ROOT translation = bind + leg-length-scaled a_body offset from its rest; the entity trajectory (root motion)
     is not put in the clip but written to data/anim/rootmotion/<clip>.json.
  6. Hand contact: where Peter's wrists touch (both hands on the web), a two-bone arm IK gives Trevor's wrists
     Peter's wrist-to-wrist offset (leg-scaled); step 4 alone leaves them apart by the shoulder-width difference.
  7. Perch grip: in the ledge perch clips (PERCH_GRIP), while Peter's wrists are down at his feet, the same IK gives
     Trevor's wrists Peter's wrist-to-ankle offset (leg-scaled): with step 4 alone Trevor's longer torso puts his hands
     0.14-0.17 m further ahead of the perch than Peter's (docs/log/claude-perchik.md "Retarget and the hands").
Outputs: data/anim/ycd/<dict>.ycd(.xml); data/anim/retarget/<clip>.npz (source and round-tripped target joint
positions for renders, per-bone direction errors); data/anim/rootmotion/<clip>.json.
Every dictionary is round-tripped (XML -> ycdtool import -> ycdtool xml -> read) and the target pose is rebuilt from
the round-tripped data.
"""
import csv
import json
import os
import subprocess
import sys

import numpy as np
from scipy.spatial.transform import Rotation

sys.path.insert(0, os.path.dirname(__file__))
import ycdxml

import shutil

REPO = os.path.abspath(os.path.join(os.path.dirname(__file__), ".."))
_DATA = os.environ.get("TS_DATA_DIR") or os.path.join(REPO, "data")
GTA_SKEL = os.path.join(_DATA, "anim/gta_skeleton_player_two.json")
# GTA's helper bones the clips hold at rest (clip_arrays): leg / arm IK targets and prop points.
HELPERS = ("IK_L_Foot", "PH_L_Foot", "IK_R_Foot", "PH_R_Foot", "IK_L_Hand", "PH_L_Hand", "IK_R_Hand", "PH_R_Hand")
CLIPS = os.path.join(_DATA, "msm2/anim/peter")
# Source actor -> (MSM2 skeleton, exported clips, bone map): Peter, and the GTA peds' enemy (anim/graph_data.py hunter).
SOURCES = {
    "peter": (os.path.join(_DATA, "msm2/skeleton/peter_spiderman.json"), CLIPS, os.path.join(REPO, "anim/bonemap.tsv")),
    "hunter": (os.path.join(_DATA, "msm2/skeleton/hunter.json"), os.path.join(_DATA, "msm2/anim/hunter"),
               os.path.join(REPO, "anim/bonemap_hunter.tsv")),
}
OUT = os.path.join(_DATA, "anim")
_DOTNET = os.environ.get("DOTNET") or (
    os.path.join(REPO, "data/tools/dotnet10/dotnet")
    if os.path.exists(os.path.join(REPO, "data/tools/dotnet10/dotnet"))
    else (shutil.which("dotnet") or "dotnet")
)
YCDTOOL = [_DOTNET, os.environ.get("YCDTOOL_DLL") or os.path.join(REPO, "data/gta/ycdtool/ycdtool.dll")]

# MSM2 character space (X left, Y up, Z forward) -> GTA ped space (X right, Y forward, Z up)
M = np.array([[-1.0, 0, 0], [0, 0, 1], [0, 1, 0]])
# MSM2 left/right mirror
S = np.diag([-1.0, 1, 1])
# Peter's wrists closer than this (m) hold one thing (the web in the 2-handed swing clips: 0.09 m); the contact
# weight fades to 0 at CONTACT_NONE.
CONTACT_FULL, CONTACT_NONE = 0.12, 0.2
# The ledge perch clips (GTA clip names): LedgePerch_* and Ledge_Perch_* classes, the ledge grips Peter crouches in on a
# perch point. A wrist this far (m) above Peter's ankles is on the perch; the rule fades out by PERCH_NONE (the leaps).
PERCH_GRIP = ("ledgeperch_", "ledge_perch_")
PERCH_FULL, PERCH_NONE = 0.35, 0.6

# dictionary -> [(clip name in GTA, MSM2 clip path under CLIPS without extension, mirrored)]
DICTS = {
    "trevorswing@zip": [
        ("web_zip_fwd", "web_zip/web_zip_fwd_spiderman", False),
    ],
}


def mats(q):
    return Rotation.from_quat(q.reshape(-1, 4)).as_matrix().reshape(q.shape[:-1] + (3, 3))


def quats(m):
    return Rotation.from_matrix(m.reshape(-1, 3, 3)).as_quat().reshape(m.shape[:-2] + (4,))


def fk(parent, rot, trans):
    """rot (F,J,3,3), trans (F,J,3) local -> world rotations and positions; parents precede children."""
    wr = np.empty_like(rot)
    wp = np.empty_like(trans)
    for j, p in enumerate(parent):
        if p < 0:
            wr[:, j] = rot[:, j]
            wp[:, j] = trans[:, j]
        else:
            wr[:, j] = wr[:, p] @ rot[:, j]
            wp[:, j] = wp[:, p] + np.einsum("fij,fj->fi", wr[:, p], trans[:, j])
    return wr, wp


class Skel:
    def __init__(self, names, parent, t0, q0, mirror=()):
        self.names = list(names)
        self.mirror = list(mirror)  # MSM2: [(joint A, variant, joint B)] of the model's mirror table
        self.idx = {n: i for i, n in enumerate(self.names)}
        self.parent = np.array(parent)
        self.t0 = np.array(t0, dtype=np.float64)
        self.q0 = np.array(q0, dtype=np.float64)
        assert all(p < j for j, p in enumerate(self.parent))


def load_msm2(path):
    sk = json.load(open(path))
    js = sk["joints"]
    return Skel([j["name"] for j in js], [j["parent"] for j in js],
                [j["local"]["translation"] for j in js], [j["local"]["rotation"] for j in js], sk["mirror"])


def load_gta():
    bs = json.load(open(GTA_SKEL))["bones"]
    sk = Skel([b["name"] for b in bs], [b["parent"] for b in bs], [b["t"] for b in bs], [b["r"] for b in bs])
    sk.tags = [b["tag"] for b in bs]
    sk.q0[sk.idx["SKEL_ROOT"]] = [0, 0, 0, 1]
    return sk


def load_map(path):
    rows = [r for r in csv.reader((l for l in open(path) if not l.startswith("#")), delimiter="\t")]
    head = rows[0]
    return [dict(zip(head, r)) for r in rows[1:]]


def mirror_index(sk):
    def swap(n):
        if n.startswith("RT_"):
            return "LF_" + n[3:]
        if n.startswith("LF_"):
            return "RT_" + n[3:]
        return n
    return np.array([sk.idx.get(swap(n), i) for i, n in enumerate(sk.names)])


def source_fk(sk, q, t, mirror):
    """MSM2 local quats/translations (F,J,.) -> world rotations/positions in GTA ped space."""
    wr, wp = fk(sk.parent, mats(q), t)
    if mirror:
        mi = mirror_index(sk)
        wr = S @ wr[:, mi] @ S
        wp = wp[:, mi] @ S
    return M @ wr @ M.T, wp @ M.T


def source_clip(sk, npz):
    f = len(npz["rot"])
    q = np.repeat(sk.q0[None], f, 0)
    t = np.repeat(sk.t0[None], f, 0)
    for k, n in enumerate(npz["joint_names"]):
        if n in sk.idx:
            q[:, sk.idx[n]] = npz["rot"][:, k]
            t[:, sk.idx[n]] = npz["trans"][:, k]
    return q, t


def minimal_rotation(a, b):
    """Shortest-arc rotations taking a to b; (..., 3) -> (..., 3, 3)."""
    a = a / np.linalg.norm(a, axis=-1, keepdims=True)
    b = b / np.linalg.norm(b, axis=-1, keepdims=True)
    v = np.cross(a, b)
    c = (a * b).sum(-1)[..., None, None]
    z = np.zeros(v.shape[:-1])
    vx = np.stack([np.stack([z, -v[..., 2], v[..., 1]], -1), np.stack([v[..., 2], z, -v[..., 0]], -1),
                   np.stack([-v[..., 1], v[..., 0], z], -1)], -2)
    return np.eye(3) + vx + vx @ vx / (1 + c)


def frame(d, e):
    x = d / np.linalg.norm(d)
    z = np.cross(x, e)
    z /= np.linalg.norm(z)
    return np.stack([x, np.cross(z, x), z], axis=1)


class Retargeter:
    def __init__(self, actor="peter"):
        skel, self.clips, bonemap = SOURCES[actor]
        self.src = load_msm2(skel)
        self.src.clips = self.clips  # the source's exported clips (anim/bake_swing.py Graph.clip reads them there)
        self.tgt = load_gta()
        self.map = load_map(bonemap)
        self.by_tgt = {self.tgt.idx[r["gta"]]: r for r in self.map}
        self.tr0, self.tp0 = (a[0] for a in fk(self.tgt.parent, mats(self.tgt.q0[None]), self.tgt.t0[None]))
        sp0 = source_fk(self.src, self.src.q0[None], self.src.t0[None], False)[1]
        self.q = self.alignment(sp0[0])
        leg = lambda sk, p, a, b, c: sum(np.linalg.norm(p[sk.idx[x]] - p[sk.idx[y]]) for x, y in ((a, b), (b, c)))
        self.scale = np.mean([leg(self.tgt, self.tp0, f"SKEL_{x}_Thigh", f"SKEL_{x}_Calf", f"SKEL_{x}_Foot")
                              / leg(self.src, sp0[0], f"{y}_upleg", f"{y}_loleg", f"{y}_foot")
                              for x, y in (("L", "LF"), ("R", "RT"))])
        # ped-space height of the ground under the rest pose (MSM2 rest stands on y = 0)
        self.ground = float(self.tp0[self.tgt.idx["SKEL_L_Foot"], 2] - self.scale * sp0[0, self.src.idx["LF_foot"], 2])

    def alignment(self, sp0):
        s, t = self.src.idx, self.tgt.idx
        q = {}
        for j, p in enumerate(self.tgt.parent):
            r = self.by_tgt.get(j)
            if r is None or r["gta_aim"] == "-":
                q[j] = q[p] if p >= 0 else np.eye(3)
                continue
            dt = self.tp0[t[r["gta_aim"]]] - self.tp0[j]
            ds = sp0[s[r["msm2_aim"]]] - sp0[s[r["msm2"]]]
            if r["gta_side"] == "-":
                q[j] = minimal_rotation(dt, ds)
            else:
                ga, gb = r["gta_side"].split(":")
                ma, mb = r["msm2_side"].split(":")
                q[j] = frame(ds, sp0[s[mb]] - sp0[s[ma]]) @ frame(dt, self.tp0[t[gb]] - self.tp0[t[ga]]).T
        return q

    def clip(self, path, mirror):
        return self.clip_arrays(np.load(os.path.join(self.clips, path + ".npz")), mirror)

    def clip_arrays(self, npz, mirror, perch=False):
        tg, sk = self.tgt, self.src
        sr, sp = source_fk(sk, *source_clip(sk, npz), mirror)
        sr0, sp0 = source_fk(sk, sk.q0[None], sk.t0[None], mirror)
        f = len(sr)
        wr = np.empty((f, len(tg.names), 3, 3))
        rest_local = mats(tg.q0)
        for j, p in enumerate(tg.parent):
            r = self.by_tgt.get(j)
            if r is None:
                wr[:, j] = (wr[:, p] if p >= 0 else np.eye(3)) @ rest_local[j]
            else:
                si = sk.idx[r["msm2"]]
                wr[:, j] = sr[:, si] @ (sr0[0, si].T @ self.q[j] @ self.tr0[j])
                if r["gta_aim"] != "-":
                    aim = self.tr0[j].T @ (self.tp0[tg.idx[r["gta_aim"]]] - self.tp0[j])
                    want = sp[:, sk.idx[r["msm2_aim"]]] - sp[:, si]
                    wr[:, j] = minimal_rotation(wr[:, j] @ aim, want) @ wr[:, j]
        body = sk.idx["a_body"]
        root_t = tg.t0[tg.idx["SKEL_ROOT"]] + self.scale * (sp[:, body] - sp0[0, body])
        self.hand_contact(wr, root_t, sp)
        if perch:
            self.perch_grip(wr, root_t, sp)
        rot = {}
        for j in self.by_tgt:
            p = tg.parent[j]
            local = wr[:, j] if p < 0 else np.swapaxes(wr[:, p], 1, 2) @ wr[:, j]
            rot[tg.tags[j]] = quats(local)
        # GTA's IK targets and prop points of the hands and feet have no MSM2 joint. Without tracks they took GTA's own
        # motion task under the clip: IK_L_Foot / IK_R_Foot 0.413 m off the foot while GTA's run lasted, then 0.120 m
        # (rest) when it settled, a 0.3 m jump in hosted runs (claude-swap). They hold their rest locals.
        pos = {0: root_t}
        for name in HELPERS:
            j = tg.idx[name]
            rot[tg.tags[j]] = np.repeat(np.asarray(tg.q0[j], dtype=np.float64)[None], f, 0)
            pos[tg.tags[j]] = np.repeat(np.asarray(tg.t0[j], dtype=np.float64)[None], f, 0)
        rr = npz["root_rot"].astype(np.float64)
        rt = npz["root_trans"].astype(np.float64)
        rm = mats(rr)
        if mirror:
            rm = S @ rm @ S
            rt = rt @ S
        motion = {"fps": float(npz["fps"]), "frames": f, "scale": self.scale,
                  "trans": (rt @ M.T).round(5).tolist(), "rot_xyzw": quats(M @ rm @ M.T).round(6).tolist()}
        return {"fps": float(npz["fps"]), "rot": rot, "pos": pos}, sp, motion

    def positions(self, wr, root_t):
        """World positions from world rotations; translations are the rest locals except SKEL_ROOT's."""
        tg = self.tgt
        wp = np.empty(wr.shape[:2] + (3,))
        for j, p in enumerate(tg.parent):
            wp[:, j] = root_t if p < 0 else wp[:, p] + np.einsum("fij,j->fi", wr[:, p], tg.t0[j])
        return wp

    def hand_contact(self, wr, root_t, sp):
        """Where Peter's wrists touch (closer than CONTACT_FULL, fading out by CONTACT_NONE), Trevor's wrists are
        moved to Peter's wrist-to-wrist offset times the leg scale, each half way about their midpoint, by a two-bone
        IK on upper arm and forearm (elbow kept on its side of the shoulder-wrist line). The hands keep their world
        rotation; bones without a map entry follow their parents."""
        tg, s = self.tgt, self.src.idx
        d = np.linalg.norm(sp[:, s["LF_wrist"]] - sp[:, s["RT_wrist"]], axis=1)
        w = np.clip((CONTACT_NONE - d) / (CONTACT_NONE - CONTACT_FULL), 0, 1)
        if not w.any():
            return
        wp = self.positions(wr, root_t)
        hand = {x: tg.idx[f"SKEL_{x}_Hand"] for x in "LR"}
        # A straight inactive arm has no elbow plane and needs no contact correction. Leave those frames
        # untouched (Web_Reswing_FromMidJump_2LH, neutral grid) while keeping every nonsingular solve identical.
        usable = np.ones(len(w), dtype=bool)
        for x in "LR":
            shoulder, elbow = wp[:, tg.idx[f"SKEL_{x}_UpperArm"]], wp[:, tg.idx[f"SKEL_{x}_Forearm"]]
            direction = wp[:, hand[x]] - shoulder
            direction /= np.linalg.norm(direction, axis=1)[:, None]
            side = elbow - shoulder
            side -= (side * direction).sum(1)[:, None] * direction
            usable &= (w > 0) | (np.linalg.norm(side, axis=1) > 0)
        if not usable.all():
            solved = wr[usable].copy()
            self.hand_contact(solved, root_t[usable], sp[usable])
            wr[usable] = solved
            return
        off = self.scale * (sp[:, s["LF_wrist"]] - sp[:, s["RT_wrist"]])
        mid = (wp[:, hand["L"]] + wp[:, hand["R"]]) / 2
        self.arm_ik(wr, wp, {"L": mid + off / 2, "R": mid - off / 2}, {"L": w, "R": w})

    def perch_grip(self, wr, root_t, sp):
        """Step 7: each of Trevor's wrists moved towards his ankle midpoint plus Peter's wrist-to-ankle-midpoint offset
        times the leg scale, at full weight while Peter's wrist is within PERCH_FULL above his ankle midpoint, fading out
        by PERCH_NONE."""
        tg, s = self.tgt, self.src.idx
        feet = (sp[:, s["LF_foot"]] + sp[:, s["RT_foot"]]) / 2
        wp = self.positions(wr, root_t)
        tfeet = (wp[:, tg.idx["SKEL_L_Foot"]] + wp[:, tg.idx["SKEL_R_Foot"]]) / 2
        goals, weights = {}, {}
        for x, y in (("L", "LF"), ("R", "RT")):
            rel = sp[:, s[f"{y}_wrist"]] - feet
            goals[x] = tfeet + self.scale * rel
            weights[x] = np.clip((PERCH_NONE - rel[:, 2]) / (PERCH_NONE - PERCH_FULL), 0, 1)
        on = weights["L"] + weights["R"] > 0
        if not on.any():
            return
        held = wr[on].copy()
        self.arm_ik(held, wp[on], {x: g[on] for x, g in goals.items()}, {x: w[on] for x, w in weights.items()})
        assert np.isfinite(held).all(), "perch grip IK: degenerate arm"
        wr[on] = held

    def arm_ik(self, wr, wp, goals, weights):
        """Two-bone IK on upper arm and forearm moving each wrist x of goals towards goals[x] by weights[x] (elbow kept on
        its side of the shoulder-wrist line); the hands keep their world rotation, unmapped bones follow their parents."""
        tg = self.tgt
        for x in goals:
            up, fore, h = tg.idx[f"SKEL_{x}_UpperArm"], tg.idx[f"SKEL_{x}_Forearm"], tg.idx[f"SKEL_{x}_Hand"]
            S, E, W = wp[:, up], wp[:, fore], wp[:, h]
            T = W + weights[x][:, None] * (goals[x] - W)
            a, b = np.linalg.norm(E - S, axis=1), np.linalg.norm(W - E, axis=1)
            st = T - S
            dist = np.clip(np.linalg.norm(st, axis=1), np.abs(a - b) + 1e-4, a + b - 1e-4)
            u = st / np.linalg.norm(st, axis=1)[:, None]
            side = (E - S) - ((E - S) * u).sum(1)[:, None] * u
            side /= np.linalg.norm(side, axis=1)[:, None]
            ca = np.clip((a * a + dist * dist - b * b) / (2 * a * dist), -1, 1)
            E2 = S + a[:, None] * (ca[:, None] * u + np.sqrt(1 - ca * ca)[:, None] * side)
            r_up = minimal_rotation(E - S, E2 - S)
            W1 = E2 + np.einsum("fij,fj->fi", r_up, W - E)
            r_fore = minimal_rotation(W1 - E2, S + dist[:, None] * u - E2) @ r_up
            keep = wr[:, h].copy()
            wr[:, up] = r_up @ wr[:, up]
            wr[:, fore] = r_fore @ wr[:, fore]
            wr[:, h] = keep
        rest_local = mats(tg.q0)
        for j, p in enumerate(tg.parent):
            if j not in self.by_tgt and p >= 0:
                wr[:, j] = wr[:, p] @ rest_local[j]

    def pose(self, tracks, f):
        """Target world positions from (bone_id, track) arrays; bones without tracks keep their rest local."""
        tg = self.tgt
        q = np.repeat(tg.q0[None], f, 0)
        t = np.repeat(tg.t0[None], f, 0)
        for j, tag in enumerate(tg.tags):
            if (tag, 1) in tracks:
                q[:, j] = tracks[(tag, 1)]
            if (tag, 0) in tracks:
                t[:, j] = tracks[(tag, 0)]
        return fk(tg.parent, mats(q), t)[1]

    def direction_errors(self, tp, sp):
        """Max angle (degrees) over frames between each aimed target bone and its source bone."""
        s, t = self.src.idx, self.tgt.idx
        out = {}
        for r in self.map:
            if r["gta_aim"] == "-":
                continue
            a = tp[:, t[r["gta_aim"]]] - tp[:, t[r["gta"]]]
            b = sp[:, s[r["msm2_aim"]]] - sp[:, s[r["msm2"]]]
            c = (a * b).sum(1) / np.linalg.norm(a, axis=1) / np.linalg.norm(b, axis=1)
            out[r["gta"]] = float(np.degrees(np.arccos(np.clip(c, -1, 1))).max())
        return out


def build(rt, name, sources):
    """sources: [(clip name in GTA, MSM2 clip arrays (npz fields), label, mirrored)]."""
    os.makedirs(os.path.join(OUT, "ycd"), exist_ok=True)
    os.makedirs(os.path.join(OUT, "retarget"), exist_ok=True)
    os.makedirs(os.path.join(OUT, "rootmotion"), exist_ok=True)
    clips, extra = [], {}
    for clip, npz, path, mirror in sources:
        try:
            data, sp, motion = rt.clip_arrays(npz, mirror, clip.startswith(PERCH_GRIP))
        except (ValueError, np.linalg.LinAlgError) as e:
            raise ValueError(f"{name}/{clip}: retargeting {path}") from e
        clips.append((clip, data))
        extra[clip] = (sp, path, mirror)
        json.dump(motion, open(os.path.join(OUT, "rootmotion", clip + ".json"), "w"))
    xml = os.path.join(OUT, "ycd", name + ".ycd.xml")
    ycd = os.path.join(OUT, "ycd", name + ".ycd")
    back = os.path.join(OUT, "ycd", name + ".roundtrip.xml")
    ycdxml.write(xml, clips)
    subprocess.run(YCDTOOL + ["import", xml, ycd], check=True, capture_output=True)
    subprocess.run(YCDTOOL + ["xml", ycd, back], check=True, capture_output=True)
    anims = ycdxml.read(back)
    for clip, data in clips:
        a = ycdxml.lookup(anims, clip + "_anim")
        roundtrip = max(float(np.degrees(np.arccos(np.clip(np.abs((a["tracks"][(b, 1)] * q).sum(1)), 0, 1))).max())
                        for b, q in data["rot"].items())
        tp = rt.pose(a["tracks"], a["frames"])
        sp, path, mirror = extra[clip]
        err = rt.direction_errors(tp, sp)
        worst = max(err, key=err.get)
        np.savez_compressed(os.path.join(OUT, "retarget", clip + ".npz"), src_pos=sp, src_parent=rt.src.parent,
                            src_names=rt.src.names, tgt_pos=tp, tgt_parent=rt.tgt.parent, tgt_names=rt.tgt.names,
                            fps=data["fps"], scale=rt.scale, dir_err_names=list(err), dir_err=list(err.values()),
                            tgt_ground=rt.ground, map_gta=[r["gta"] for r in rt.map], map_msm2=[r["msm2"] for r in rt.map])
        print(f"{name}/{clip}: {a['frames']} frames from {path}{' (mirrored)' if mirror else ''}; "
              f"roundtrip max {roundtrip:.4f} deg; direction max {err[worst]:.3f} deg ({worst})")
    print(f"wrote {ycd} ({os.path.getsize(ycd)} bytes)")


def main():
    rt = Retargeter()
    print(f"leg scale GTA/MSM2 = {rt.scale:.4f}")
    for name in sys.argv[1:] or DICTS:
        build(rt, name, [(clip, np.load(os.path.join(CLIPS, path + ".npz")), path, mirror) for clip, path, mirror in DICTS[name]])


if __name__ == "__main__":
    main()
