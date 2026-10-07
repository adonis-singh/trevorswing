"""Checks for anim/retarget.py and anim/ycdxml.py. Run: data/venv/bin/python -m pytest -q anim/test_retarget.py"""
import os
import subprocess
import tempfile

import numpy as np
import pytest

import retarget
import ycdxml

KEY = ("web_swing_rh_a", "swing/web_swing_rh_a_spiderman")


@pytest.fixture(scope="module")
def rt():
    return retarget.Retargeter()


def angle_deg(a, b):
    c = (a * b).sum(-1) / np.linalg.norm(a, axis=-1) / np.linalg.norm(b, axis=-1)
    return np.degrees(np.arccos(np.clip(c, -1, 1)))


def test_basis_is_rotation():
    assert np.allclose(retarget.M @ retarget.M.T, np.eye(3))
    assert np.isclose(np.linalg.det(retarget.M), 1.0)


def test_ycd_roundtrip(rt):
    data, _, _ = rt.clip(KEY[1], False)
    with tempfile.TemporaryDirectory() as d:
        xml, ycd, back = (os.path.join(d, n) for n in ("a.xml", "a.ycd", "b.xml"))
        ycdxml.write(xml, [("t", data)])
        subprocess.run(retarget.YCDTOOL + ["import", xml, ycd], check=True, capture_output=True)
        subprocess.run(retarget.YCDTOOL + ["xml", ycd, back], check=True, capture_output=True)
        a = ycdxml.lookup(ycdxml.read(back), "t_anim")
    assert a["frames"] == len(data["pos"][0])
    for bone, q in data["rot"].items():
        assert np.abs(np.abs((a["tracks"][(bone, 1)] * q).sum(1)) - 1).max() < 1e-6
    for bone, p in data["pos"].items():
        assert np.abs(a["tracks"][(bone, 0)] - p).max() < 1e-5
    # the helper bones (retarget.HELPERS) hold their rest locals
    tg = rt.tgt
    for name in retarget.HELPERS:
        j = tg.idx[name]
        assert np.abs(a["tracks"][(tg.tags[j], 0)] - tg.t0[j]).max() < 1e-6
        assert np.abs(np.abs((a["tracks"][(tg.tags[j], 1)] * tg.q0[j]).sum(1)) - 1).max() < 1e-6
    assert np.abs(a["tracks"][(0, 0)] - data["pos"][0]).max() < 1e-5


def test_directions_follow_source(rt):
    data, sp, _ = rt.clip(KEY[1], False)
    tracks = {(b, 1): q for b, q in data["rot"].items()} | {(0, 0): data["pos"][0]}
    err = rt.direction_errors(rt.pose(tracks, len(sp)), sp)
    assert max(err.values()) < 0.01, err


def test_hand_contact_keeps_the_grip(rt):
    data, sp, _ = rt.clip("swing/web_swing_fastfall_kick_2rh_a_spiderman", False)
    tp = rt.pose({(b, 1): q for b, q in data["rot"].items()} | {(0, 0): data["pos"][0]}, len(sp))
    t, s = rt.tgt.idx, rt.src.idx
    gap = tp[:, t["SKEL_L_Hand"]] - tp[:, t["SKEL_R_Hand"]]
    want = rt.scale * (sp[:, s["LF_wrist"]] - sp[:, s["RT_wrist"]])
    assert np.linalg.norm(gap - want, axis=1).max() < 0.01  # straight arms stop a few mm short
    err = rt.direction_errors(tp, sp)
    assert max(v for k, v in err.items() if "Arm" not in k and "Forearm" not in k) < 0.01, err


def test_mirror_swaps_sides(rt):
    rh, _, _ = rt.clip(KEY[1], False)
    lh, _, _ = rt.clip(KEY[1], True)
    f = len(rh["pos"][0])
    prh = rt.pose({(b, 1): q for b, q in rh["rot"].items()} | {(0, 0): rh["pos"][0]}, f)
    plh = rt.pose({(b, 1): q for b, q in lh["rot"].items()} | {(0, 0): lh["pos"][0]}, f)
    t = rt.tgt.idx
    flip = np.array([-1.0, 1, 1])
    for r, l in (("SKEL_R_Forearm", "SKEL_L_Forearm"), ("SKEL_R_Calf", "SKEL_L_Calf")):
        dr = prh[:, t[r.replace("Forearm", "Hand").replace("Calf", "Foot")]] - prh[:, t[r]]
        dl = plh[:, t[l.replace("Forearm", "Hand").replace("Calf", "Foot")]] - plh[:, t[l]]
        assert angle_deg(dr * flip, dl).max() < 0.01


def test_rest_maps_to_aligned_rest(rt):
    sk = rt.src
    npz = {"rot": sk.q0[None], "trans": sk.t0[None], "joint_names": np.array(sk.names),
           "root_rot": np.array([[0, 0, 0, 1.0]]), "root_trans": np.zeros((1, 3)), "fps": np.array(30.0)}
    data, sp, _ = rt.clip_arrays(npz, False)
    tp = rt.pose({(b, 1): q for b, q in data["rot"].items()} | {(0, 0): data["pos"][0]}, 1)
    assert np.abs(tp[0, rt.tgt.idx["SKEL_ROOT"]] - rt.tp0[rt.tgt.idx["SKEL_ROOT"]]).max() < 1e-9
    err = rt.direction_errors(tp, sp)
    assert max(err.values()) < 0.01
