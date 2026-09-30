"""Retarget MSM2 hero clips (peter_spiderman, Y up) onto the GTA V ped skeleton (player_two, Z up) as .ycd dictionaries.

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

REPO = os.path.abspath(os.path.join(os.path.dirname(__file__), ".."))
MSM2_SKEL = os.path.join(REPO, "data/msm2/skeleton/peter_spiderman.json")
GTA_SKEL = os.path.join(REPO, "data/anim/gta_skeleton_player_two.json")
CLIPS = os.path.join(REPO, "data/msm2/anim/peter")
BONEMAP = os.path.join(REPO, "anim/bonemap.tsv")
OUT = os.path.join(REPO, "data/anim")
YCDTOOL = ["dotnet", os.path.join(REPO, "data/gta/ycdtool/ycdtool.dll")]

# MSM2 character space (X left, Y up, Z forward) -> GTA ped space (X right, Y forward, Z up)
M = np.array([[-1.0, 0, 0], [0, 0, 1], [0, 1, 0]])
# MSM2 left/right mirror
S = np.diag([-1.0, 1, 1])

# dictionary -> [(clip name in GTA, MSM2 clip path under CLIPS without extension, mirrored)]
DICTS = {
    "trevorswing@swing": [
        ("web_swing_rh_a", "swing/web_swing_rh_a_spiderman", False),
        ("web_swing_lh_a", "swing/web_swing_rh_a_spiderman", True),
    ],
    "trevorswing@release": [
        ("web_swing_release_mid", "swing_release/web_swing_release_mid_spiderman", False),
        ("web_swing_jump_mid", "swing_jump/web_swing_jump_mid_spiderman", False),
    ],
    "trevorswing@kick": [
        ("web_swing_kick_rh", "swing_kick/web_swing_kick_rh_spiderman", False),
        ("web_swing_kick_lh", "swing_kick/web_swing_kick_rh_spiderman", True),
    ],
    "trevorswing@zip": [
        ("web_zip_fwd", "web_zip/web_zip_fwd_spiderman", False),
    ],
    "trevorswing@launch": [
        ("webzip_tohandplant_fwd_short", "point_launch/webzip_tohandplant_fwd_short_spiderman", False),
        ("handspring_fwd", "point_launch/handspring_fwd_spiderman", False),
    ],
    "trevorswing@land": [
        ("air_toland", "landing/air_toland_spiderman", False),
        ("land_tocrouch", "landing/land_tocrouch_spiderman", False),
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
    def __init__(self, names, parent, t0, q0):
        self.names = list(names)
        self.idx = {n: i for i, n in enumerate(self.names)}
        self.parent = np.array(parent)
        self.t0 = np.array(t0, dtype=np.float64)
        self.q0 = np.array(q0, dtype=np.float64)
        assert all(p < j for j, p in enumerate(self.parent))


def load_msm2():
    js = json.load(open(MSM2_SKEL))["joints"]
    return Skel([j["name"] for j in js], [j["parent"] for j in js],
                [j["local"]["translation"] for j in js], [j["local"]["rotation"] for j in js])


def load_gta():
    bs = json.load(open(GTA_SKEL))["bones"]
    sk = Skel([b["name"] for b in bs], [b["parent"] for b in bs], [b["t"] for b in bs], [b["r"] for b in bs])
    sk.tags = [b["tag"] for b in bs]
    sk.q0[sk.idx["SKEL_ROOT"]] = [0, 0, 0, 1]
    return sk


def load_map():
    rows = [r for r in csv.reader((l for l in open(BONEMAP) if not l.startswith("#")), delimiter="\t")]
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
    def __init__(self):
        self.src = load_msm2()
        self.tgt = load_gta()
        self.map = load_map()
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
        return self.clip_arrays(np.load(os.path.join(CLIPS, path + ".npz")), mirror)

    def clip_arrays(self, npz, mirror):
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
        rot = {}
        for j in self.by_tgt:
            p = tg.parent[j]
            local = wr[:, j] if p < 0 else np.swapaxes(wr[:, p], 1, 2) @ wr[:, j]
            rot[tg.tags[j]] = quats(local)
        body = sk.idx["a_body"]
        root_t = tg.t0[tg.idx["SKEL_ROOT"]] + self.scale * (sp[:, body] - sp0[0, body])
        rr = npz["root_rot"].astype(np.float64)
        rt = npz["root_trans"].astype(np.float64)
        rm = mats(rr)
        if mirror:
            rm = S @ rm @ S
            rt = rt @ S
        motion = {"fps": float(npz["fps"]), "frames": f, "scale": self.scale,
                  "trans": (rt @ M.T).round(5).tolist(), "rot_xyzw": quats(M @ rm @ M.T).round(6).tolist()}
        return {"fps": float(npz["fps"]), "rot": rot, "pos": {0: root_t}}, sp, motion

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
        data, sp, motion = rt.clip_arrays(npz, mirror)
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
