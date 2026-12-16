"""Export every hero animclip (sorted into CATEGORIES by name) to glTF (.glb), npz, JSON (key clips) and pose renders.

Usage: data/venv/bin/python assets/extract_anims.py [hero ...]    (default: every hero)
Outputs (gitignored):
  data/msm2/anim/<hero>/<category>/<clip>.glb   skeleton + skin + animation at the clip's native fps; node
                                               "root_motion" (parent of the skeleton) carries root motion
  data/msm2/anim/<hero>/<category>/<clip>.npz   scale (F,J,3), rot xyzw (F,J,4), trans (F,J,3), joint_hashes,
                                               joint_names, fps, flags, root_rot (F,4), root_trans (F,3)
  data/msm2/anim/<hero>/key/<clip>.json         per-bone local transforms per frame for KEY clips
  data/msm2/anim/<hero>/index.tsv               clip, category, frames, fps, joints, mapped, additive, root end
  data/msm2/renders/anim_<hero>_<clip>.png      filmstrip of skeleton-space joint positions + root path for KEY clips
Local transforms are parent-relative (Y-up, meters, quaternion xyzw). Root motion is the entity transform
relative to the clip start (+Z forward); in-place clips get identity. Clips with flag 0x40 are additive
(delta rotations/translations on top of another pose); they are exported raw with extras.additive = true.
"""
import json
import os
import re
import sys

import numpy as np

sys.path.insert(0, os.path.dirname(__file__))
from msm2lib.animclip import AnimClip
from msm2lib.core import dag, extract_by_name
from msm2lib.gltf import write_glb
from msm2lib.model import Skeleton, local_matrix

ROOT = os.path.join(os.environ.get("TS_DATA_DIR") or os.path.join(os.path.dirname(__file__), "..", "data"), "msm2")
HEROES = {
    "peter": (r"characters\hero\hma_master\spiderman_traversal.animset",
              r"characters\hero\hero_spiderman\hero_spiderman_body.model"),
    "miles": (r"characters\hero\hero_spiderman_milesmorales\miles_spiderman_traversal.animset",
              r"characters\hero\hero_spiderman_milesmorales\hero_spiderman_milesmorales.model"),
    # The GTA peds' MSM2 enemy: the unarmed Kraven hunter's actor animsets (anim/graph_data.py hunter) on its rig.
    "hunter": (r"characters\enemy\enm_kraven_unarmed\enm_Kraven_unarmed.animset",
               r"characters\enemy\enm_kraven_machete_male\export\tor_04.model"),
}
# Further animsets of the hero's graph stack (anim/graph_data.py STACKS) whose clips are exported too.
EXTRA_ANIMSETS = {"peter": [r"characters\hero\hma_master\spiderman_base.animset",
                            r"characters\hero\hma_master\spiderman_combat.animset",
                            r"characters\hero\hma_master\miles_spiderman_combat.animset",
                            r"characters\hero\hero_spiderman\spiderman_swim.animset",
                            r"characters\hero\hero_spiderman\spiderman_vehicle.animset"], "miles": [],
                  "hunter": [r"characters\enemy\enm_thug_street\enm_thug.animset"]}
CATEGORIES = [
    ("fall", r"^(air_\d_|fall_cycle_|skydive_|fastfall_|air_tofastfall_|skydive_tofastfall_|stand_jump_)"),
    ("swing_release", r"^web_swing_release"),
    ("swing_jump", r"^web_?swing_jump"),
    ("swing_kick", r"^web_swing_kick"),
    ("swing_intro", r"^web_swing_intro"),
    ("swing", r"^web_swing_"),
    ("reswing", r"^web_reswing_"),
    ("corner_swing", r"^corner_swing"),
    ("point_launch", r"^(webzip_(tohandplant|twist_tohandplant|auto_ledge_launch)|handplant_|handspring_|web_tunnel)"),
    ("web_zip", r"^(web_?zip|stand_webzip|auto_webzip|reversefall_webzip)"),
    ("sling", r"_sling_"),
    ("landing", r"(toland|to_land|^land_)"),
    ("wall_run_toswing", r"^wall_run_jump_spin_.*toswing"),
    ("trick", r"^(trick_|air_to_trick_)"),
    ("wall_crawl", r"crawl"),
    ("other", r""),
]
KEY = {
    "peter": ["web_swing_fwd_spiderman", "web_swing_rh_a_spiderman", "web_swing_release_mid_spiderman",
              "web_swing_jump_mid_spiderman", "web_swing_kick_rh_spiderman", "web_zip_fwd_spiderman",
              "webzip_tohandplant_fwd_short_spiderman", "handplant_kong_tocrouch_fwd_1m_land_spiderman",
              "air_toland_spiderman"],
    "miles": ["web_swing_rh_a_spiderman_miles", "web_swing_release_mid_spiderman_miles", "web_zip_fwd_spiderman_miles"],
    "hunter": [],
}
F_ADDITIVE = 0x40


def category(base):
    return next(cat for cat, rx in CATEGORIES if re.search(rx, base))


def world_positions(sk, joint_map, s, q, t, f):
    sc, rt, tr = sk.scale.copy(), sk.rot.copy(), sk.trans.copy()
    ok = joint_map >= 0
    sc[joint_map[ok]] = s[f, ok]
    rt[joint_map[ok]] = q[f, ok]
    tr[joint_map[ok]] = t[f, ok]
    w = np.zeros((len(sk.names), 4, 4))
    for i, p in enumerate(sk.parents):
        m = local_matrix(sc[i], rt[i], tr[i])
        w[i] = m if p < 0 else m @ w[p]
    return w[:, 3, :3]


CHAINS = [("k", ["pelvis", "spine", "spine_B", "chest", "neck", "head", "head_end"]),
          ("r", ["chest", "RT_clavicle", "RT_uparm", "RT_loarm", "RT_wrist", "RT_wrist_end"]),
          ("b", ["chest", "LF_clavicle", "LF_uparm", "LF_loarm", "LF_wrist", "LF_wrist_end"]),
          ("r", ["pelvis", "RT_upleg", "RT_loleg", "RT_foot", "RT_ball", "RT_ball_end"]),
          ("b", ["pelvis", "LF_upleg", "LF_loleg", "LF_foot", "LF_ball", "LF_ball_end"])]


def render(sk, joint_map, s, q, t, root_trans, fps, title, path):
    import matplotlib

    matplotlib.use("Agg")
    import matplotlib.pyplot as plt

    frames = np.linspace(0, s.shape[0] - 1, 6).round().astype(int)
    idx = {n: i for i, n in enumerate(sk.names)}
    pelvis = idx["pelvis"]
    fig = plt.figure(figsize=(3 * len(frames), 10))
    gs = fig.add_gridspec(3, len(frames))
    ax = fig.add_subplot(gs[2, :])
    ax.plot(root_trans[:, 2], root_trans[:, 1], "g-")
    ax.plot(root_trans[frames, 2], root_trans[frames, 1], "ko")
    ax.set_aspect("equal")
    ax.set_xlabel("root motion z (m, forward)")
    ax.set_ylabel("y (m)")
    ax.set_title("root motion (side view), dots = frames above", fontsize=8)
    for col, f in enumerate(frames):
        pos = world_positions(sk, joint_map, s, q, t, f)
        for row, (a, b, lab) in enumerate(((0, 1, "front x/y"), (2, 1, "side z/y"))):
            ax = fig.add_subplot(gs[row, col])
            for color, chain in CHAINS:
                ch = [idx[n] for n in chain]
                ax.plot(pos[ch, a], pos[ch, b], color + "-o", lw=1.5, ms=2)
            ax.set_aspect("equal")
            ax.set_xlim(pos[pelvis, a] - 1.2, pos[pelvis, a] + 1.2)
            ax.set_ylim(pos[pelvis, b] - 1.2, pos[pelvis, b] + 1.2)
            ax.set_title(f"frame {f} ({f / fps:.2f}s) {lab}", fontsize=8)
            ax.tick_params(labelsize=6)
    fig.suptitle(title)
    fig.savefig(path, dpi=80, bbox_inches="tight")
    plt.close(fig)


def main():
    npz_only = "--npz-only" in sys.argv[1:]
    heroes = [a for a in sys.argv[1:] if a != "--npz-only"] or list(HEROES)
    d = dag()
    if not npz_only:
        os.makedirs(os.path.join(ROOT, "renders"), exist_ok=True)
    for hero in heroes:
        animset, model = HEROES[hero]
        sk = Skeleton(extract_by_name(model))
        hi = {int(h): i for i, h in enumerate(sk.hashes)}
        out = os.path.join(ROOT, "anim", hero)
        index, skipped = [], []
        clips = sorted({d.names[j] for a in [animset] + EXTRA_ANIMSETS[hero] for j in d.dependencies(d.index_of(a))
                        if d.names[j].endswith(".animclip")})
        for name in clips:
            base = name.split("\\")[-1][:-len(".animclip")]
            cat = category(base)
            try:
                c = AnimClip(extract_by_name(name))
            except AssertionError as e:  # codec features msm2lib.animclip does not port (frame remap, second pass)
                skipped.append((name, str(e)))
                continue
            jm = np.array([hi.get(int(h), -1) for h in c.joint_hashes], np.int64)
            if not (jm >= 0).any():
                continue
            s, q, t = c.local_transforms()
            additive = bool(c.flags & F_ADDITIVE)
            names = [sk.names[j] if j >= 0 else f"0x{int(h):08X}" for j, h in zip(jm, c.joint_hashes)]
            motion = c.root_motion()
            if motion is None:
                rr, rt = np.tile([0.0, 0.0, 0.0, 1.0], (s.shape[0], 1)), np.zeros((s.shape[0], 3))
            else:
                rr, rt = motion[0], motion[1]
                assert len(rt) == s.shape[0], (name, len(rt), s.shape[0])
            os.makedirs(os.path.join(out, cat), exist_ok=True)
            if not npz_only:
                extras = {"source": name, "fps": c.fps, "frames": int(s.shape[0]), "flags": f"{c.flags:#x}",
                          "additive": additive, "root_motion": motion is not None}
                write_glb(os.path.join(out, cat, base + ".glb"), sk, base, c.fps, s, q, t, jm, rr, rt, extras)
            np.savez_compressed(os.path.join(out, cat, base + ".npz"), scale=s.astype(np.float32),
                                rot=q.astype(np.float32), trans=t.astype(np.float32), joint_hashes=c.joint_hashes,
                                joint_names=np.array(names), fps=c.fps, flags=c.flags,
                                root_rot=rr.astype(np.float32), root_trans=rt.astype(np.float32))
            index.append((base, cat, s.shape[0], c.fps, c.joint_count, int((jm >= 0).sum()), additive,
                          *np.round(rt[-1], 3)))
            if not npz_only and base in KEY[hero]:
                os.makedirs(os.path.join(out, "key"), exist_ok=True)
                with open(os.path.join(out, "key", base + ".json"), "w") as f:
                    json.dump({"clip": name, "fps": c.fps, "frame_count": int(s.shape[0]), "flags": f"{c.flags:#x}",
                               "additive": additive,
                               "convention": "local parent-relative; Y-up meters; rotation quaternion xyzw; "
                                             "frame k at time k/fps; root_motion is the entity transform "
                                             "relative to the clip start (+Z forward), parent of the skeleton",
                               "root_motion": {"rotation": rr.round(6).tolist(), "translation": rt.round(4).tolist()},
                               "joints": [{"name": nm, "crc32": f"0x{int(h):08X}",
                                           "skeleton_index": int(j),
                                           "parent": (sk.names[sk.parents[j]] if j >= 0 and sk.parents[j] >= 0 else None),
                                           "scale": s[:, ci].round(6).tolist(), "rotation": q[:, ci].round(6).tolist(),
                                           "translation": t[:, ci].round(6).tolist()}
                                          for ci, (nm, h, j) in enumerate(zip(names, c.joint_hashes, jm))]}, f)
                render(sk, jm, s, q, t, rt, c.fps, f"{hero}: {base} ({s.shape[0]} frames @ {c.fps:g} fps)",
                       os.path.join(ROOT, "renders", f"anim_{hero}_{base}.png"))
        with open(os.path.join(out, "index.tsv"), "w") as f:
            f.write("clip\tcategory\tframes\tfps\tjoints\tmapped\tadditive\troot_dx\troot_dy\troot_dz\n")
            for r in index:
                f.write("\t".join(str(x) for x in r) + "\n")
        cats = {}
        for r in index:
            cats[r[1]] = cats.get(r[1], 0) + 1
        missing = [k for k in KEY[hero] if k not in {r[0] for r in index}]
        print(f"{hero}: exported {len(index)} clips {cats}; key clips missing: {missing}")
        print(f"{hero}: {len(skipped)} clips not exported (unported codec feature)")
        for name, why in skipped:
            print(f"  {name}: {why}")


if __name__ == "__main__":
    main()
