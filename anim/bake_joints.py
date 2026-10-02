"""Model-space positions of the joints the hosted states read from the graph pose, per frame of every clip in a
hero's animsets (msm2::animgraph::Graph::JointPosition, hosted by gta/plugin/src/msm2host/swing_anim_graph.cpp).

Usage: data/venv/bin/python anim/bake_joints.py <peter|miles>

Joints, by the hash the game queries:
  0x23d65072 chest: JointA 0x2b15dc0 (fn_2afcae0 joint lookup), the posed model matrix entity+0xd8[idx].
  0xe3a5e47f: JointB 0x2b15fe0 / JointAnim 0x28da620, a model locator (fn_2afcb10: sorted (hash, index) table in
             section 731cbc2e, 64-byte records in section 9f614fab, u32 parent joint at +0x8, 3x4 offset at +0x10);
             on Peter it is the aimTarget joint with an identity offset.
  0xbc899af4 sync: 0x28da300 (a clip's joint at a time), the hero origin in the wall crawl Corner setup.
  0x6fa4c3e9 cameraTarget: 0x28da300, the SprintMount camera target (OnEnter 0x1318650, camera motion 0x131c500).
  0x78d9813a aimTarget, 0x37519912 head: JointA 0x2b15dc0, the wall crawl Idle head share (0x1459690) and the
             AimAngleGenerator's look joint and look origin (0xf699f0).
  0x0b11bab9 a_body, 0x5cdc16fb / 0xc5acb805 wrists, 0x5b19cd33 / 0x22e68930 feet (and chest): JointA, the wall crawl
             camera fade (vf20 0x13dc060).
Positions are forward kinematics of the clip's local tracks over the skeleton (bind locals where a clip has no
track), row-vector, y up, z forward. Additive clips are not baked (the graph pose takes the base of additive blends).

Writes data/anim/graph/<hero>_joints.tsj: "TSJOINT1", u32 joint count J, J x u32 query hash, u32 clip count, then per
clip u32 lookup key, u32 frames, J x frames x 3 f32 position.
"""
import os
import struct
import sys

import numpy as np

REPO = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..")
sys.path.insert(0, os.path.dirname(__file__))
from animset_nodes import Blobs  # noqa: E402
from extract_anims import F_ADDITIVE, HEROES  # noqa: E402
from graph_data import STACKS  # noqa: E402
from msm2lib.animclip import AnimClip  # noqa: E402
from msm2lib.animset import KIND_CLASS  # noqa: E402
from msm2lib.core import crc64_path, dag, extract_by_name, read_dat1_sections  # noqa: E402
from msm2lib.model import Skeleton, quat_to_mat  # noqa: E402

CHEST = 0x23D65072
AIM_LOCATOR = 0xE3A5E47F
SYNC = 0xBC899AF4
CAMERA_TARGET = 0x6FA4C3E9
AIM_TARGET = 0x78D9813A
HEAD = 0x37519912
FADE_BONES = (0x0B11BAB9, 0x5CDC16FB, 0xC5ACB805, 0x5B19CD33, 0x22E68930)
S_LOCATOR_INDEX = 0x731CBC2E
S_LOCATORS = 0x9F614FAB


def locator_joint(model, h):
    """Parent joint of model locator h; its offset must be identity."""
    dat1 = model[8 + model[5] * 8 + struct.unpack_from("<H", model, 6)[0]:]
    _, secs = read_dat1_sections(dat1)
    o, sz = secs[S_LOCATOR_INDEX]
    table = dict(struct.iter_unpack("<II", dat1[o:o + sz]))
    rec = secs[S_LOCATORS][0] + 64 * table[h]
    parent = struct.unpack_from("<I", dat1, rec + 8)[0]
    offset = np.frombuffer(dat1, "<f4", 12, rec + 0x10).reshape(4, 3)
    assert np.allclose(offset, np.vstack([np.eye(3), np.zeros(3)]), atol=1e-6), (hex(h), offset)
    return parent


def positions(sk, clip, joint):
    """(frames, 3) model-space position of skeleton joint `joint` in the clip."""
    s, q, t = clip.local_transforms()
    col = {int(h): i for i, h in enumerate(clip.joint_hashes)}
    chain = []
    j = joint
    while j >= 0:
        chain.append(j)
        j = sk.parents[j]
    frames = s.shape[0]
    rot = np.tile(np.eye(3), (frames, 1, 1))
    pos = np.zeros((frames, 3))
    for j in reversed(chain):
        c = col.get(sk.hashes[j])
        if c is None:
            ls, lq, lt = (np.tile(x[j], (frames, 1)) for x in (sk.scale, sk.rot, sk.trans))
        else:
            ls, lq, lt = s[:, c], q[:, c], t[:, c]
        lr = np.stack([np.diag(ls[f]) @ quat_to_mat(lq[f]) for f in range(frames)])
        pos = np.einsum("fi,fij->fj", lt, rot) + pos
        rot = lr @ rot
    return pos


def main():
    hero = sys.argv[1]
    d = dag()
    model = extract_by_name(HEROES[hero][1])
    sk = Skeleton(model)
    joints = [(CHEST, sk.hashes.index(CHEST)), (AIM_LOCATOR, locator_joint(model, AIM_LOCATOR)),
              (SYNC, sk.hashes.index(SYNC)), (CAMERA_TARGET, sk.hashes.index(CAMERA_TARGET))]
    joints += [(h, sk.hashes.index(h)) for h in (AIM_TARGET, HEAD) + FADE_BONES]
    print("joints:", [(f"{h:#010x}", sk.names[j]) for h, j in joints])
    out = {}
    for animset in STACKS[hero]:
        paths = {crc64_path(d.names[j]): d.names[j] for j in d.dependencies(d.index_of(animset))}
        for key, e in Blobs(animset).set.lookup.items():
            if e[1] == KIND_CLASS or key in out:
                continue
            c = AnimClip(extract_by_name(paths[e[3]]))
            if c.flags & F_ADDITIVE:
                continue
            out[key] = np.stack([positions(sk, c, j) for _, j in joints])
    path = os.path.join(REPO, f"data/anim/graph/{hero}_joints.tsj")
    with open(path + ".tmp", "wb") as f:  # renamed into place: running hosts and tests read the file
        f.write(b"TSJOINT1" + struct.pack(f"<I{len(joints)}I", len(joints), *[h for h, _ in joints]))
        f.write(struct.pack("<I", len(out)))
        for key, p in sorted(out.items()):
            f.write(struct.pack("<II", key, p.shape[1]) + p.astype("<f4").tobytes())
    os.replace(path + ".tmp", path)
    print(f"{path}: {len(out)} clips")


if __name__ == "__main__":
    main()
