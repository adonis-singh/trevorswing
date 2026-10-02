"""Trevor's IK rig: Peter's model section 0x9a434b29 (docs/re/ik.md) rebuilt on player_two for msm2::ik::SolveActor.

Usage: data/venv/bin/python anim/ik_rig.py

Peter's 4 chains (legs 0x6c8e2082 / 0x96811de1, arms 0xbb15a07f / 0xa8a6e397; root, middle, end joint) map to Trevor's
bones through anim/bonemap.tsv. The fields the solver reads are rebuilt:
  - joint restDir: the joint's rest translation in its parent's frame, normalised (both skeletons run bones along +x);
  - chain axis, bendDir (middle joint) and pole in the root joint's frame, endDir in the end joint's frame: Peter's
    vectors carried into Trevor's joint frames as anim/retarget.py poses Trevor on Peter's rest pose (frame q[j] tr0[j]);
  - tolerance, flags, cone-limit flags and bone end weights are Peter's.
Fields the solver does not read are zero. Before writing, Peter's restDir, axis and bendDir are rebuilt from his rest
skeleton the same way and compared with the section (the construction check).
Output data/anim/ik/trevor.tsik: "TSIK0001", u32 section size, the section (joint list = player_two bone indices),
u16 bone tag per joint.
"""
import os
import struct
import sys

import numpy as np

sys.path.insert(0, os.path.dirname(__file__))
sys.path.insert(0, os.path.join(os.path.dirname(__file__), "..", "assets"))
import retarget
from msm2lib.core import extract_by_name, read_dat1_sections

MODEL = r"characters\hero\hero_spiderman\hero_spiderman_body.model"
SECTION = 0x9a434b29
OUT = os.path.join(retarget.REPO, "data/anim/ik/trevor.tsik")
CHAIN, JOINT, BONE = 0x6c, 0x2c, 0x10


def peter_section():
    a = extract_by_name(MODEL)
    dat1 = a[a.find(struct.pack("<I", 0x44415431)):]
    _, secs = read_dat1_sections(dat1)
    off, size = secs[SECTION]
    return bytearray(dat1[off:off + size])


def vec(buf, off):
    return np.array(struct.unpack_from("<3f", buf, off), dtype=np.float64)


def unit(v):
    return v / np.linalg.norm(v)


def main():
    sec = peter_section()
    size, ch, jo, bo, jl = struct.unpack_from("<5I", sec, 0)
    chains, joints = sec[0x14], sec[0x15]
    plist = struct.unpack_from(f"<{joints}H", sec, jl)
    rt = retarget.Retargeter()
    src, tgt = rt.src, rt.tgt
    by_msm2 = {r["msm2"]: tgt.idx[r["gta"]] for r in rt.map}
    # Peter's rest frames (MSM2 space) and the same in GTA ped space; Trevor's frames posed on Peter's rest.
    pr, pp = (a[0] for a in retarget.fk(src.parent, retarget.mats(src.q0[None]), src.t0[None]))
    pr_gta = retarget.M @ pr @ retarget.M.T
    trevor_frame = {j: rt.q[j] @ rt.tr0[j] for j in range(len(tgt.names))}

    def carry(v, peter_joint, trevor_joint):
        world = pr_gta[peter_joint] @ (retarget.M @ v)
        return trevor_frame[trevor_joint].T @ world

    out = bytearray(len(sec))
    out[:0x20] = sec[:0x20]
    tlist = []
    worst = 0.0
    for c in range(chains):
        cb = ch + c * CHAIN
        j0, b0 = struct.unpack_from("<HH", sec, cb + 8)
        n, nb = sec[cb + 0xe], sec[cb + 0xf]
        pj = [plist[j0 + i] for i in range(n)]
        tj = [by_msm2[src.names[p]] for p in pj]
        for a, b in zip(tj, tj[1:]):
            assert tgt.parent[b] == a, (tgt.names[a], tgt.names[b])

        # construction check on Peter
        rest_pos = [pr[pj[0]].T @ (pp[p] - pp[pj[0]]) for p in pj]
        axis_p = unit(rest_pos[-1])
        mid = rest_pos[1] - (rest_pos[1] @ axis_p) * axis_p
        checks = [(vec(sec, cb + 0x54), axis_p), (vec(sec, jo + (j0 + 1) * JOINT + 0x1c), unit(mid))]
        for i in range(1, n):
            checks.append((vec(sec, jo + (j0 + i) * JOINT + 0x10), unit(src.t0[pj[i]])))
        for have, rebuilt in checks:
            worst = max(worst, float(np.abs(have - rebuilt).max()))

        out[cb:cb + 0x10] = sec[cb:cb + 0x10]
        struct.pack_into("<3f", out, cb + 0x44, *carry(vec(sec, cb + 0x44), pj[-1], tj[-1]))
        struct.pack_into("<3f", out, cb + 0x54, *carry(vec(sec, cb + 0x54), pj[0], tj[0]))
        struct.pack_into("<3f", out, cb + 0x60, *carry(vec(sec, cb + 0x60), pj[0], tj[0]))
        for i in range(n):
            o = jo + (j0 + i) * JOINT
            if i > 0:
                struct.pack_into("<3f", out, o + 0x10, *unit(tgt.t0[tj[i]]))
            bend = vec(sec, o + 0x1c)
            if bend.any():
                struct.pack_into("<3f", out, o + 0x1c, *carry(bend, pj[0], tj[0]))
            out[o + 0x28:o + 0x2c] = sec[o + 0x28:o + 0x2c]
        for i in range(nb):
            o = bo + (b0 + i) * BONE
            out[o:o + 0xc] = sec[o:o + 0xc]
        tlist += tj
    assert worst < 2e-3, f"construction check: {worst}"
    struct.pack_into(f"<{joints}H", out, jl, *tlist)
    tags = [tgt.tags[j] for j in tlist]
    os.makedirs(os.path.dirname(OUT), exist_ok=True)
    with open(OUT, "wb") as f:
        f.write(b"TSIK0001" + struct.pack("<I", len(out)) + bytes(out) + struct.pack(f"<{joints}H", *tags))
    print(f"construction check on Peter: max {worst:.2e}")
    for c in range(chains):
        cb = ch + c * CHAIN
        j0 = struct.unpack_from("<H", out, cb + 8)[0]
        names = [tgt.names[j] for j in tlist[j0:j0 + out[cb + 0xe]]]
        print(f"{struct.unpack_from('<I', out, cb + 4)[0]:08x} {' '.join(names)} axis {vec(out, cb + 0x54).round(3)} "
              f"bend {vec(out, jo + (j0 + 1) * JOINT + 0x1c).round(3)} pole {vec(out, cb + 0x60).round(3)} "
              f"end {vec(out, cb + 0x44).round(3)}")
    print(f"-> {OUT}")


if __name__ == "__main__":
    main()
