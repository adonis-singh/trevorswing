"""Bake the web shooter's fire animations (Dual_Fire_Right / Dual_Fire_Left, additive layer 4 / 3 classes of the hero
graph) as full-pose overlay clips for the plugin's AnimDriver (gta/plugin/src/msm2host/fire_overlay.cpp).

Usage: python3 anim/bake_fire.py [data dir]     default data dir: data (the shared one)

GTA cannot play an additive delta over its own pose, but a scripted animation's priority can lay a clip over the ones
below on the bones of a mask (BONEMASK_ARMONLY_R / _L): the overlay is the base the hero shows in layer 0 with the
fire animation added, in MSM2's own composition (anim/bake_swing.py: q = nlerp(qb, qa * qb, 1), t = tb + ta), retargeted
like any class. The base is baked in:
  Dual_Aim_Full  (the aim hold of HeroStateStationaryFire / AirFire): per clip-variant pair (the fire class's and
                 the base's picks under one tag set), Aim_Horizontal x Aim_Vertical grid, and START_PHASES base phases
  Stand_ToAimMode (the hold's entry from idle, 25 frames): per Aim_Horizontal grid value and START_FRAMES start frame
The base advances through the clip as the fire animation plays: overlay frame f is the fire animation at phase f / 12
over the base START seconds in, START + (the time the graph's rate curve takes to reach that phase): the rate is 1 up to
the shot (FIRE_TIME) and then (1 - phase) / POST_FIRE per second (docs/re/web-shooter.md "Round twenty-one"), so
t(p) = FIRE_TIME + POST_FIRE ln((1 - p0) / (1 - p)); the clip's last frame is taken CAP_TIME in.

Writes data/anim/ycd/trevorswing@fire.ycd (clips f<r|l>_<base d|t>_<fire variant>_<base variant>_x<Aim_Horizontal bp>_l<Aim_Vertical bp,
0 for the entry>_b<start index>) and data/anim/graph/peter_fire_clips.tsv: per hand class and base class one row, tab separated:
hand class hash, base class hash, base letter (d, t), dictionary, frames, Aim_Horizontal variable hash, its grid, Aim_Vertical variable hash (0: none), its grid ("-"),
start phases of the base (comma separated), fire variants (";"-separated <suffix>:<group key>=<clip key>,...), base variants ("-" without
groups), the baked pairs (comma separated <fire suffix>/<base suffix>). Then re-imports clips.tsc like anim/bake_classes.py.
"""
import collections
import itertools
import math
import os
import sys
import time

import numpy as np

sys.path.insert(0, os.path.dirname(__file__))
import bake_classes as bc  # noqa: E402
import retarget  # noqa: E402
from animset_nodes import Blobs  # noqa: E402
from bake_swing import Graph, Pose, nlerp, qmul  # noqa: E402
from graph_data import animsets  # noqa: E402

DICT = "trevorswing@fire"
HANDS = (("Dual_Fire_Right", "R"), ("Dual_Fire_Left", "L"))
FAMILIES = ("aggro_idle", "aggro_inair", "aggro_walk", "aggro_jog")  # the fire clips' families a ground or air hero resolves
FIRE_FRAMES = 13  # the Dual_Fire clips' frames (30 fps)
FIRE_TIME, POST_FIRE, CAP_TIME = 0.0333, 0.3, 1.5  # DefaultFireAnimTime, PostFireDuration (web shooter config), the last frame's time
START_PHASES = (0.0, 0.25, 0.5, 0.75)  # Dual_Aim_Full's loop (157 frames) at the overlay's start
START_FRAMES = tuple(range(0, 25, 2))  # Stand_ToAimMode's frames at the overlay's start


def fire_time(frame):
    """Seconds into the fire animation when the graph's rate curve has it at frame / (FIRE_FRAMES - 1)."""
    p, p0 = frame / (FIRE_FRAMES - 1), FIRE_TIME / (0.4)
    if p <= p0:
        return p * 0.4
    return CAP_TIME if p >= 1.0 else min(CAP_TIME, FIRE_TIME + POST_FIRE * math.log((1 - p0) / (1 - p)))


def groups_of(g, group_of):
    return dict(group_of(g.nodes[k]["clip"].removeprefix("class ")) for k in sorted(bc.reachable(g))
                if g.nodes[k]["type"] == 1 and g.nodes[k]["clip"].startswith("class "))


def tag_dims(*group_sets):
    dims = {}
    for groups in group_sets:
        for _, entries in groups.values():
            for et, _ in entries:
                for t, v in et.items():
                    if v != bc.KANY:
                        dims.setdefault(t, set()).add(v)
    dims[bc.OTHER_TAG] = set()
    return dims


def picks_under(groups, tags):
    out = {}
    for k in sorted(groups):
        clips = bc.group_entry(groups[k], tags)[1]
        assert len(clips) == 1, (k, clips)  # every entry of the fire and aim groups holds one variant
        out[k] = clips[0]
    return out


def pairs_of(fire_groups, base_groups, label):
    """[(fire picks, base picks)] the tag sets resolve to, deduplicated, of the fire families in FAMILIES (the family of a pick set:
    the most common clip name prefix before _fire_)."""
    dims = tag_dims(fire_groups, base_groups)
    out, seen = [], set()
    for values in itertools.product(*(sorted(v) + [None, bc.KANY] for v in dims.values())):
        tags = {t: v for t, v in zip(dims, values) if v is not None}
        f, b = picks_under(fire_groups, tags), picks_under(base_groups, tags) if base_groups else {}
        key = (bc.variant_suffix(f), bc.variant_suffix(b) if b else "0")
        if key in seen:
            continue
        seen.add(key)
        family = collections.Counter(label(c).removeprefix("clip ").split("_fire_")[0] for c in f.values()).most_common(1)[0][0]
        if family.startswith(FAMILIES):
            out.append((f, b))
    return out


def composite(base, fire):
    """MSM2's additive composition of a fire pose onto the base pose (bake_swing.Graph.eval, mode additive, weight 1)."""
    assert fire.additive and not base.additive
    return Pose(nlerp(base.q, qmul(fire.q, base.q), 1.0), base.t + fire.t, False)


def main():
    data = sys.argv[1] if len(sys.argv) > 1 else os.path.join(bc.REPO, "data")
    began = time.time()
    retarget.OUT = os.path.join(data, "anim")
    rt = retarget.Retargeter("peter")
    stack = [Blobs(a) for a in animsets("peter")]
    inv = {v: k for bl in reversed(stack) for k, v in bl.set.names.items()}
    animset = lambda name: next(bl for bl in stack if name in bl.by_name)  # noqa: E731
    tsag = bc.tsag_read(os.path.join(data, "anim/graph/peter.tsag"))
    groups, source = tsag[1], tsag[3]

    def label(clip):
        key, index = source[clip]
        return stack[index].label(key)

    def group_of(name):
        return inv[name], groups[inv[name]]

    sources, rows = [], []
    for base_name, tag in (("Dual_Aim_Full", "d"), ("Stand_ToAimMode", "t")):
        bl = animset(base_name)
        bg = Graph(bl, base_name, rt.src)
        base_groups = groups_of(bg, group_of)
        base_x, base_y = bc.x_var(bg), bc.y_var(bg)
        for hand_name, hand in HANDS:
            fbl = animset(hand_name)
            assert fbl.blob(hand_name)[0][12] in (3, 4)
            fg = Graph(fbl, hand_name, rt.src)
            fire_x = bc.x_var(fg)
            assert fire_x == "Aim_Horizontal" and bc.y_var(fg) is None
            xs = bc.grid_of(fg, fire_x)
            ys = bc.grid_of(bg, base_y) if base_y else (None,)
            starts = START_PHASES if tag == "d" else tuple(f / 24 for f in START_FRAMES)
            pairs = pairs_of(groups_of(fg, group_of), base_groups, label)
            print(f"{hand_name} over {base_name}: {len(pairs)} variant pairs x {len(xs)} x {len(ys)} x {len(starts)} starts")
            for fpicks, bpicks in pairs:
                fgraph = bc.ClassGraph(fbl, hand_name, rt.src, fpicks, label, inv)
                bgraph = bc.ClassGraph(bl, base_name, rt.src, bpicks, label, inv) if bpicks else bg
                fs, bs = bc.variant_suffix(fpicks), bc.variant_suffix(bpicks) if bpicks else "0"
                duration = (len(bgraph.duration_clip(bgraph.root, bc.variables(bgraph, {}, base_name) | {"time": 0.0})[2]["rot"]) - 1) / 30.0
                for x in xs:
                    fire_var = bc.variables(fgraph, {fire_x: x}, hand_name)
                    for y in ys:
                        grid = ({base_x: x} if base_x else {}) | ({base_y: y} if base_y else {})
                        base_var = bc.variables(bgraph, grid, base_name)
                        for si, start in enumerate(starts):
                            q = np.empty((FIRE_FRAMES, len(rt.src.names), 4))
                            t = np.empty((FIRE_FRAMES, len(rt.src.names), 3))
                            for f in range(FIRE_FRAMES):
                                at = start + fire_time(f) / duration
                                at = at % 1.0 if tag == "d" else min(1.0, at)
                                pose = composite(bgraph.eval(bgraph.root, base_var | {"time": at}),
                                                 fgraph.eval(fgraph.root, fire_var | {"time": f / (FIRE_FRAMES - 1)}))
                                q[f], t[f] = pose.q, pose.t
                            _, _, fsrc = fgraph.duration_clip(fgraph.root, fire_var | {"time": 0.0})
                            baked = {"rot": q, "trans": t, "joint_names": np.array(fgraph.sk.names), "fps": 30.0,
                                     "root_rot": fsrc["root_rot"], "root_trans": fsrc["root_trans"]}
                            name = f"f{hand.lower()}_{tag}_{fs}_{bs}_x{bc.bp(x)}_l{bc.bp(y) if y is not None else '0'}_b{si}"
                            sources.append((name, baked, f"{hand_name} over {base_name} {grid} start {start:.3f}", False))
            rows.append((fbl.blob(hand_name)[0][0], bl.blob(base_name)[0][0], tag, xs, ys, starts, pairs, fire_x, base_y))
    print(f"{len(sources)} clips in {time.time() - began:.0f} s; retargeting")
    retarget.build(rt, DICT, sources)
    with open(os.path.join(data, "anim/graph/peter_fire_clips.tsv"), "w") as out:
        for hand_hash, base_hash, tag, xs, ys, starts, pairs, fire_x, base_y in rows:
            fv = ";".join(sorted({bc.variant_suffix(f) + ":" + ",".join(f"{g:08x}={c:08x}" for g, c in sorted(f.items()))
                                  for f, _ in pairs}))
            bv = ";".join(sorted({bc.variant_suffix(b) + ":" + ",".join(f"{g:08x}={c:08x}" for g, c in sorted(b.items()))
                                  for _, b in pairs if b})) or "-"
            pr = ",".join(sorted({bc.variant_suffix(f) + "/" + (bc.variant_suffix(b) if b else "0") for f, b in pairs}))
            out.write(f"{hand_hash:08x}\t{base_hash:08x}\t{tag}\t{DICT}\t{FIRE_FRAMES}\t{inv[fire_x]:08x}\t"
                      f"{','.join(f'{x:.9g}' for x in xs)}\t{inv[base_y] if base_y else 0:08x}\t"
                      f"{','.join(f'{y:.9g}' for y in ys) if base_y else '-'}\t{','.join(f'{s:.9g}' for s in starts)}\t{fv}\t{bv}\t{pr}\n")
    bc.import_clips(data)
    print(f"bake_fire: {len(sources)} clips, {time.time() - began:.0f} s wall clock")


if __name__ == "__main__":
    main()
